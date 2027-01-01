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

#pragma once

#ifdef _WIN32
#include <Volk/volk.h>
#else
#include <volk/volk.h>
#endif
#include <vulkan/vulkan_raii.hpp>
#include "acoustics.hpp"
#include "memory_arena.hpp"
#include "vulkan_helpers.hpp"
#include "world.hpp"
#include <logging/logger.hpp>
#include <math/vector.hpp>
#include <cstdint>
#include <string>
#include <vector>

class Device; // forward declaration

/*!
    The acoustic pass: a compute shader that gathers sound at a set of ears.

    The acoustic twin of `Tracer`, and deliberately shaped like it — but the two share far less than
    they appear to, and the part they do share is the expensive part. Both bind the same `World`, and
    both traverse it through the same `grid_bvh` Slang module with the same slab test and the same
    Möller-Trumbore intersection. Everything downstream of the intersection differs: this pass has no
    image, no materials in the optical sense, and no notion of colour. What it produces is an impulse
    response per ear — energy against delay — accumulated into a fixed-point histogram.

    **One workgroup owns one ear.** Its histogram lives in shared memory as `uint`s, 4 bands by
    64 bins, which is 1 KiB against the 16 KiB Vulkan guarantees a workgroup. That removes
    cross-workgroup atomic contention entirely and, because integer addition is associative, makes
    the result bit-identical however the threads are scheduled. A float atomic would have made the
    answer depend on the order the hardware happened to finish in, which the replay guarantee in
    `docs/PROGRAM_INTERFACE.md` could not survive — so the absence of `VK_EXT_shader_atomic_float`
    turns out to be a feature rather than a constraint worked around.

    `src/acoustics.hpp` is the specification this mirrors, and `--verify-acoustics` compares the two
    on the real Grid. They are not expected to agree bit for bit — no two implementations of `cos`
    agree bit for bit — but they are expected to agree to well within a bin, and a disagreement
    larger than that is a bug in one of them.

    Both buffers live in host-visible memory. The constructor writes the ear positions once.
    The host reads the histograms after each completed dispatch. With two ears the buffers
    take just over two kilobytes together.
*/
class AcousticTracer {
public:
    /*!
        Builds the acoustic pipeline and its buffers.

        \param device Logical device.
        \param world The Grid's geometry. Must outlive this object; an empty one gathers silence.
        \param source_strengths How loudly each material sings, indexed by a triangle's material.
        \param ears World-space positions in metres, one per workgroup and histogram.
        \param config Spectrum, air absorption, ray budget and caps, checked before allocation.
        \param shader_path Path to the compiled `acoustics.spv`.
        \param logger Logger for the allocation summary.
    */
    AcousticTracer(const Device& device, const World& world, const std::vector<float>& source_strengths, const std::vector<MathLib::Vec3>& ears,
        const Acoustics::GatherConfig& config, const std::string& shader_path, LoggingLib::Logger& logger);

    // Non-copyable, non-movable: it owns Vulkan objects that recorded command buffers refer to.
    AcousticTracer(const AcousticTracer&) = delete;
    AcousticTracer& operator=(const AcousticTracer&) = delete;
    AcousticTracer(AcousticTracer&&) = delete;
    AcousticTracer& operator=(AcousticTracer&&) = delete;

    //! Records one workgroup per ear, with the budget checked at construction.
    void record(const vk::raii::CommandBuffer& command_buffer) const;

    //! Reads every ear in placement order. The caller must wait for the dispatch to complete.
    [[nodiscard]] std::vector<Acoustics::ImpulseResponse> read() const;

private:
    //! Entries in one ear's histogram.
    static constexpr uint32_t HISTOGRAM_ENTRIES{Acoustics::BAND_COUNT * Acoustics::BIN_COUNT};

    const Device* m_device{nullptr}; //!< Logical device (non-owning).
    const World* m_world{nullptr}; //!< The Grid's geometry (non-owning). Shared with the renderer.
    LoggingLib::Logger* m_logger{nullptr}; //!< Logger (non-owning).

    Acoustics::GatherConfig m_config{}; //!< The settings validated for this dispatch.
    uint32_t m_ear_count{0u}; //!< Number of positions and histograms.
    uint32_t m_material_count{0u}; //!< Length of the source-strength table, for the shader's bounds guard.

    //! Device-local block behind the source-strength table. Declared before it so it outlives it.
    MemoryArena m_device_arena;

    /*!
        Host-visible block behind the ear and histogram buffers.

        For two ears the fixed positions take 32 bytes and the histograms 2 KiB.
        They share a mapping when they fit in the same block.
    */
    MemoryArena m_host_arena;

    VulkanHelpers::DeviceBuffer m_source_strengths; //!< One float per material slot. Device-local; never changes.

    vk::raii::Buffer m_ears{nullptr}; //!< Ear positions, host-visible.

    vk::raii::Buffer m_histogram{nullptr}; //!< Fixed-point histograms, host-visible.
    void* m_histogram_mapped{nullptr}; //!< Mapped histogram buffer.

    vk::raii::DescriptorSetLayout m_set_layout{nullptr}; //!< Layout of the single descriptor set.
    vk::raii::DescriptorPool m_descriptor_pool{nullptr}; //!< Pool the set comes from.
    vk::raii::DescriptorSets m_descriptor_sets{nullptr}; //!< One set; the buffers never change.

    vk::raii::PipelineLayout m_pipeline_layout{nullptr}; //!< Layout carrying the push constants.
    vk::raii::Pipeline m_pipeline{nullptr}; //!< The compute pipeline itself.
};
