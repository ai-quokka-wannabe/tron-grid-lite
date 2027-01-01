/*
    Copyright (C) 2026 The AiQuokkaWannabe Authors <https://github.com/ai-quokka-wannabe/tron-grid-lite>

    This program is free software: you can redistribute it and/or modify it under the terms of
    the GNU General Public License as published by the Free Software Foundation, either version
    3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
    without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
    See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along with this program.
    If not, see <https://www.gnu.org/licenses/>.
*/

#include "acoustic_tracer.hpp"
#include "spirv.hpp"
#include "device.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

namespace
{

    /*!
        Mirrors AcousticPushConstants in acoustics.slang exactly.

        The two `Vec4`s come first so that both sit at a 16-byte offset, which is what the std430
        rules a push constant block follows require of a `float4`.
    */
    struct AcousticPushConstants {
        MathLib::Vec4 hum_spectrum{};
        MathLib::Vec4 air_absorption_db_per_km{};
        uint32_t direction_count{0u};
        uint32_t max_order{0u};
        uint32_t instance_count{0u};
        uint32_t material_count{0u};
        float range_metres{0.0f};
        float reflection_attenuation{0.0f};
    };

    static_assert(sizeof(AcousticPushConstants) == 56u, "Push constants must match the Slang struct layout exactly.");
    static_assert(offsetof(AcousticPushConstants, air_absorption_db_per_km) == 16u, "air_absorption must sit at offset 16.");
    static_assert(offsetof(AcousticPushConstants, direction_count) == 32u, "direction_count must sit at offset 32.");
    static_assert(offsetof(AcousticPushConstants, range_metres) == 48u, "range_metres must sit at offset 48.");
    static_assert(offsetof(AcousticPushConstants, reflection_attenuation) == 52u, "reflection_attenuation must sit at offset 52.");

    // The shader hard-codes these because a groupshared array needs a compile-time size. If the host
    // ever disagrees, the histogram is read at the wrong stride and every band but the first is
    // nonsense — which is exactly the kind of failure that looks like an acoustics problem.
    static_assert(Acoustics::BAND_COUNT == 4u, "acoustics.slang declares BAND_COUNT as 4.");
    static_assert(Acoustics::BIN_COUNT == 64u, "acoustics.slang declares BIN_COUNT as 64.");

    /*
        The rest of the shared constants, asserted for the same reason and against the same literals
        acoustics.slang carries. None of these would fail loudly if they drifted: a different bin
        width or speed of sound simply puts every arrival in the wrong place, and a different surface
        epsilon changes which surfaces a reflected ray re-hits. The host and the device would each
        be self-consistent and disagree with each other, which is exactly the shape of the direction
        set bug --verify-acoustics caught.
    */
    static_assert(Acoustics::BIN_SECONDS == 0.001f, "acoustics.slang declares BIN_SECONDS as 0.001.");
    static_assert(Acoustics::SPEED_OF_SOUND == 343.0f, "acoustics.slang declares SPEED_OF_SOUND as 343.0.");
    static_assert(Acoustics::SURFACE_EPSILON == 1e-3f, "acoustics.slang declares SURFACE_EPSILON as 1e-3.");

    /*
        The one that matters most.

        Every acoustic ray's heading comes from this number, so of all the constants duplicated across
        this boundary it is the one whose drift the verification is most sensitive to. The two sides
        agreeing to the last bit is worth a factor of three hundred in the host-device disagreement,
        which is what lets the acceptance threshold sit at a tenth of a per cent.
    */
    static_assert(Acoustics::GOLDEN_TURN_FRACTION == 0.38196601125010515f, "acoustics.slang declares GOLDEN_TURN_FRACTION as 0.38196601125010515.");

    //! Creates a storage buffer and binds it into an arena, returning its mapped address if any.
    [[nodiscard]] void* createArenaBuffer(const Device& device, MemoryArena& arena, vk::DeviceSize bytes, vk::raii::Buffer& buffer)
    {
        buffer = vk::raii::Buffer{
            device.get(), vk::BufferCreateInfo{.size = bytes, .usage = vk::BufferUsageFlagBits::eStorageBuffer, .sharingMode = vk::SharingMode::eExclusive}};
        return arena.bind(buffer);
    }

    //! Block size for the two host-visible buffers. Both are tiny; one block holds any sane ear count.
    constexpr vk::DeviceSize HOST_BLOCK_BYTES{1u * 1024u * 1024u};

    //! Block size for the device-local source-strength table, which is a handful of floats.
    constexpr vk::DeviceSize DEVICE_BLOCK_BYTES{1u * 1024u * 1024u};

} // namespace

AcousticTracer::AcousticTracer(const Device& device, const World& world, const std::vector<float>& source_strengths, const std::vector<MathLib::Vec3>& ears,
    const Acoustics::GatherConfig& config, const std::string& shader_path, LoggingLib::Logger& logger) :
    m_device(&device),
    m_world(&world),
    m_logger(&logger),
    m_config(config),
    m_material_count(static_cast<uint32_t>(source_strengths.size())),
    m_device_arena(device, vk::MemoryPropertyFlagBits::eDeviceLocal, DEVICE_BLOCK_BYTES),
    m_host_arena(device, vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent, HOST_BLOCK_BYTES)
{
    if (source_strengths.empty()) {
        throw std::runtime_error{"The acoustic pass needs at least one source strength."};
    }

    if (ears.empty()) {
        throw std::runtime_error{"The acoustic pass needs at least one ear."};
    }
    const vk::PhysicalDeviceLimits limits{device.physicalDevice().getProperties().limits};
    if ((ears.size() > limits.maxComputeWorkGroupCount[0]) || (ears.size() > (limits.maxStorageBufferRange / (HISTOGRAM_ENTRIES * sizeof(uint32_t))))) {
        throw std::runtime_error{"Too many ears for the device's acoustic dispatch or histogram."};
    }
    m_ear_count = static_cast<uint32_t>(ears.size());

    if (!Acoustics::validDeviceLevels(config, source_strengths)) {
        throw std::runtime_error{"Acoustic levels and air absorption must be finite and non-negative, and reflection must return at most one."};
    }

    // Each ray can deposit once on the direct segment and once more per reflection.
    // Spreading and air only attenuate, so the loudest source and band bound every segment.
    const float loudest_source{std::ranges::max(source_strengths)};
    const float loudest_band{std::ranges::max(config.hum_spectrum)};
    if (!Acoustics::deviceBudgetFits(config.direction_count, config.max_order, loudest_source, loudest_band)) {
        throw std::runtime_error{"Acoustic ray budget can overflow a shader counter or the fixed-point histogram: " + std::to_string(config.direction_count)
            + " directions, up to " + std::to_string(config.max_order) + " reflections and strength " + std::to_string(loudest_source * loudest_band) + "."};
    }

    m_source_strengths = VulkanHelpers::uploadStorageBuffer(device, m_device_arena, source_strengths.data(), source_strengths.size() * sizeof(float));

    const vk::DeviceSize ear_bytes{static_cast<vk::DeviceSize>(m_ear_count) * sizeof(MathLib::Vec4)};
    const vk::DeviceSize histogram_bytes{static_cast<vk::DeviceSize>(m_ear_count) * HISTOGRAM_ENTRIES * sizeof(uint32_t)};

    // Both land in the same host-visible block, which the arena maps once: one allocation and one
    // mapping for the pair, and each buffer's address is an interior pointer into it.
    void* const ears_mapped{createArenaBuffer(device, m_host_arena, ear_bytes, m_ears)};
    m_histogram_mapped = createArenaBuffer(device, m_host_arena, histogram_bytes, m_histogram);

    // One float4 per ear, including the shader's padding. The same list sizes both buffers.
    for (size_t ear{0u}; ear < ears.size(); ++ear) {
        const MathLib::Vec4 padded{MathLib::Vec4::fromVec3(ears[ear], 0.0f)};
        std::memcpy(static_cast<std::byte*>(ears_mapped) + (ear * sizeof(padded)), &padded, sizeof(padded));
    }
    std::memset(m_histogram_mapped, 0, static_cast<size_t>(histogram_bytes));

    m_logger->logInfo("Acoustic pass allocated: " + std::to_string(m_ear_count) + " ears, " + std::to_string(Acoustics::BAND_COUNT) + " bands by "
        + std::to_string(Acoustics::BIN_COUNT) + " bins, " + std::to_string(histogram_bytes) + " bytes of histogram.");

    std::array<vk::DescriptorSetLayoutBinding, 6> bindings{};
    for (uint32_t index{0u}; index < bindings.size(); ++index) {
        bindings[index] = vk::DescriptorSetLayoutBinding{
            .binding = index, .descriptorType = vk::DescriptorType::eStorageBuffer, .descriptorCount = 1u, .stageFlags = vk::ShaderStageFlagBits::eCompute};
    }

    m_set_layout = vk::raii::DescriptorSetLayout{
        m_device->get(), vk::DescriptorSetLayoutCreateInfo{.bindingCount = static_cast<uint32_t>(bindings.size()), .pBindings = bindings.data()}};

    const vk::DescriptorPoolSize pool_size{.type = vk::DescriptorType::eStorageBuffer, .descriptorCount = static_cast<uint32_t>(bindings.size())};

    // eFreeDescriptorSet is required rather than optional: vk::raii::DescriptorSets frees its sets
    // when destroyed, and vkFreeDescriptorSets against a pool created without this flag is a
    // validation error at shutdown.
    m_descriptor_pool = vk::raii::DescriptorPool{m_device->get(),
        vk::DescriptorPoolCreateInfo{.flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet, .maxSets = 1u, .poolSizeCount = 1u, .pPoolSizes = &pool_size}};

    m_descriptor_sets = vk::raii::DescriptorSets{
        m_device->get(), vk::DescriptorSetAllocateInfo{.descriptorPool = *m_descriptor_pool, .descriptorSetCount = 1u, .pSetLayouts = &*m_set_layout}};

    // One set, written once: unlike the renderer's output images, none of these buffers is
    // per-frame, so there is nothing here that a resize or a frame index could invalidate.
    const std::array<vk::DescriptorBufferInfo, 6> buffer_infos{vk::DescriptorBufferInfo{.buffer = m_world->nodes(), .offset = 0u, .range = vk::WholeSize},
        vk::DescriptorBufferInfo{.buffer = m_world->triangles(), .offset = 0u, .range = vk::WholeSize},
        vk::DescriptorBufferInfo{.buffer = *m_source_strengths.buffer, .offset = 0u, .range = vk::WholeSize},
        vk::DescriptorBufferInfo{.buffer = *m_ears, .offset = 0u, .range = vk::WholeSize},
        vk::DescriptorBufferInfo{.buffer = *m_histogram, .offset = 0u, .range = vk::WholeSize},
        vk::DescriptorBufferInfo{.buffer = m_world->instances(), .offset = 0u, .range = vk::WholeSize}};

    std::array<vk::WriteDescriptorSet, 6> writes{};
    for (uint32_t index{0u}; index < writes.size(); ++index) {
        writes[index] = vk::WriteDescriptorSet{.dstSet = *m_descriptor_sets[0],
            .dstBinding = index,
            .dstArrayElement = 0u,
            .descriptorCount = 1u,
            .descriptorType = vk::DescriptorType::eStorageBuffer,
            .pBufferInfo = &buffer_infos[index]};
    }
    m_device->get().updateDescriptorSets(writes, {});

    const vk::PushConstantRange push_range{.stageFlags = vk::ShaderStageFlagBits::eCompute, .offset = 0u, .size = sizeof(AcousticPushConstants)};
    m_pipeline_layout = vk::raii::PipelineLayout{m_device->get(),
        vk::PipelineLayoutCreateInfo{.setLayoutCount = 1u, .pSetLayouts = &*m_set_layout, .pushConstantRangeCount = 1u, .pPushConstantRanges = &push_range}};

    const auto [code, error]{SpirvLib::read(shader_path)};
    if (!error.empty()) {
        throw std::runtime_error{error};
    }
    const vk::raii::ShaderModule module{m_device->get(), vk::ShaderModuleCreateInfo{.codeSize = code.size() * sizeof(uint32_t), .pCode = code.data()}};

    m_pipeline = vk::raii::Pipeline{m_device->get(), nullptr,
        vk::ComputePipelineCreateInfo{.stage = vk::PipelineShaderStageCreateInfo{.stage = vk::ShaderStageFlagBits::eCompute, .module = *module, .pName = "acousticMain"},
            .layout = *m_pipeline_layout}};
}

void AcousticTracer::record(const vk::raii::CommandBuffer& command_buffer) const
{
    const Acoustics::GatherConfig& config{m_config};
    const AcousticPushConstants push{.hum_spectrum = MathLib::Vec4{config.hum_spectrum[0], config.hum_spectrum[1], config.hum_spectrum[2], config.hum_spectrum[3]},
        .air_absorption_db_per_km = MathLib::Vec4{config.air_absorption_db_per_km[0], config.air_absorption_db_per_km[1], config.air_absorption_db_per_km[2],
            config.air_absorption_db_per_km[3]},
        .direction_count = config.direction_count,
        .max_order = config.max_order,
        .instance_count = m_world->instanceCount(),
        .material_count = m_material_count,
        .range_metres = config.range_metres,
        .reflection_attenuation = config.reflection_attenuation};

    command_buffer.bindPipeline(vk::PipelineBindPoint::eCompute, *m_pipeline);
    command_buffer.bindDescriptorSets(vk::PipelineBindPoint::eCompute, *m_pipeline_layout, 0u, {*m_descriptor_sets[0]}, {});
    command_buffer.pushConstants<AcousticPushConstants>(*m_pipeline_layout, vk::ShaderStageFlagBits::eCompute, 0u, {push});

    /*
        One workgroup per ear, which is what makes the histogram a shared-memory reduction with no
        cross-workgroup contention at all.

        The dispatch counts ears. Each lane steps through the directions by WORKGROUP_SIZE.
        Keep the stride in Acoustics::deviceBudgetFits, WORKGROUP_SIZE and numthreads in
        acoustics.slang in step. The host checks that the last increment cannot wrap.
    */
    command_buffer.dispatch(m_ear_count, 1u, 1u);

    /*
        Make the histogram visible to the host.

        **A fence is not enough, and host-coherent memory is not enough either.** Waiting on a fence
        establishes that the work finished; it does not make the shader's writes *available* to the
        host memory domain, and coherence only removes the need to invalidate a mapped range, not the
        need for the dependency itself. Without this the host may read a stale histogram, and the
        specification permits it to — the fact that it happens to work on the driver in front of me
        is the least reliable evidence available.

        `recordCinematic` in `main.cpp` does exactly this for its image readback: the same dependency
        for the same reason, and the twin to check this one against.

        There is deliberately no matching barrier for the ear positions going the other way, and the
        asymmetry is real rather than an oversight: submitting to a queue defines a memory dependency
        with prior host writes to mapped memory, so the device sees them without being told. Nothing
        in the specification does the same favour in reverse.
    */
    const vk::MemoryBarrier2 histogram_visible{.srcStageMask = vk::PipelineStageFlagBits2::eComputeShader,
        .srcAccessMask = vk::AccessFlagBits2::eShaderStorageWrite,
        .dstStageMask = vk::PipelineStageFlagBits2::eHost,
        .dstAccessMask = vk::AccessFlagBits2::eHostRead};
    command_buffer.pipelineBarrier2(vk::DependencyInfo{.memoryBarrierCount = 1u, .pMemoryBarriers = &histogram_visible});
}

std::vector<Acoustics::ImpulseResponse> AcousticTracer::read() const
{
    std::vector<Acoustics::ImpulseResponse> responses(m_ear_count);
    const uint32_t* fixed{static_cast<const uint32_t*>(m_histogram_mapped)};
    for (Acoustics::ImpulseResponse& response : responses) {
        for (float& bin : response.bins) {
            bin = static_cast<float>(*fixed++) / Acoustics::FIXED_POINT_SCALE;
        }
    }
    return responses;
}
