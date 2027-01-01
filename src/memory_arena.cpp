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

#include "memory_arena.hpp"
#include "device.hpp"
#include "vulkan_helpers.hpp"
#include <algorithm>
#include <cstddef>
#include <utility>

MemoryArena::MemoryArena(const Device& device, vk::MemoryPropertyFlags properties, vk::DeviceSize block_bytes) :
    m_device(&device),
    m_properties(properties),
    m_block_bytes(block_bytes)
{
    m_buffer_image_granularity = device.physicalDevice().getProperties().limits.bufferImageGranularity;
}

MemoryArena::Placement MemoryArena::place(const vk::MemoryRequirements& requirements, bool linear)
{
    const auto allocate = [&] {
        // A resource larger than the preferred block size gets a block sized to fit.
        const vk::DeviceSize capacity{std::max(m_block_bytes, requirements.size)};
        VulkanHelpers::Allocation allocation{*m_device, requirements, m_properties, capacity};
        Block block{};
        block.m_type_index = allocation.m_type_index;
        block.m_memory = std::move(allocation.m_memory);
        block.m_capacity = capacity;

        // A VkDeviceMemory may be mapped only once, even when several buffers share it.
        // Freeing the block unmaps it after the last resource has gone.
        if ((m_properties & vk::MemoryPropertyFlagBits::eHostVisible) == vk::MemoryPropertyFlagBits::eHostVisible) {
            block.m_mapped = block.m_memory.mapMemory(0u, capacity);
        }
        return block;
    };

    const auto [block, offset] = VulkanHelpers::placeMemory(m_blocks, requirements.memoryTypeBits, requirements.size, requirements.alignment, linear,
        m_buffer_image_granularity, allocate);
    void* const mapped{(block.m_mapped != nullptr) ? (static_cast<std::byte*>(block.m_mapped) + offset) : nullptr};
    return Placement{.memory = *block.m_memory, .offset = offset, .mapped = mapped};
}

void MemoryArena::bind(const vk::raii::Image& image)
{
    // Every image in this renderer is optimally tiled, so none of them is linear. Passing the answer
    // rather than querying it keeps the granularity rule readable at the one place it matters.
    const Placement placement{place(image.getMemoryRequirements(), false)};
    image.bindMemory(placement.memory, placement.offset);
}

void* MemoryArena::bind(const vk::raii::Buffer& buffer)
{
    // Buffers are always linear, by definition rather than by choice.
    const Placement placement{place(buffer.getMemoryRequirements(), true)};
    buffer.bindMemory(placement.memory, placement.offset);
    return placement.mapped;
}

void MemoryArena::reset()
{
    m_blocks.clear();
}
