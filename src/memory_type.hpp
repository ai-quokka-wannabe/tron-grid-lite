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

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

/*!
    Select the first compatible memory type. The caller supplies the device's property masks
    in index order. Keeping the query independent of a device lets the tests give it a machine
    that has no suitable memory at all.
*/
namespace VulkanHelpers
{

    //! Whether this resource can use a block of the given type.
    [[nodiscard]] constexpr bool allowsMemoryType(uint32_t type_bits, uint32_t index) noexcept
    {
        return (index < 32u) && ((type_bits & (1u << index)) != 0u);
    }

    //! The first permitted type with every requested property, or no index if none qualifies.
    template <typename Properties>
    [[nodiscard]] constexpr std::optional<uint32_t> findMemoryType(uint32_t count, uint32_t type_bits, uint32_t required, Properties properties)
    {
        for (uint32_t index{0u}; (index < count) && (index < 32u); ++index) {
            if (allowsMemoryType(type_bits, index) && ((properties(index) & required) == required)) {
                return index;
            }
        }

        return std::nullopt;
    }

    //! The part of an arena block needed to place a resource without touching the device.
    struct BlockSpace {
        uint32_t m_type_index{0u}; //!< Memory type selected when the block was made.
        uint64_t m_capacity{0u}; //!< Total bytes in the block.
        uint64_t m_used{0u}; //!< Bytes handed out so far.
        bool m_holds_linear{false}; //!< Whether the last resource placed was linear.
    };

    /*!
        Return the block and byte offset for a resource. Every existing block already satisfies
        the arena's properties. Only a fresh block needs to search the device's memory types.
        The allocator supplies a block with room for at least `bytes` and an allowed type.
    */
    template <typename Block, typename Allocate>
    [[nodiscard]] std::pair<Block&, uint64_t> placeMemory(std::vector<Block>& blocks, uint32_t type_bits, uint64_t bytes, uint64_t alignment, bool linear,
        uint64_t granularity, Allocate allocate)
    {
        for (Block& block : blocks) {
            if (!allowsMemoryType(type_bits, block.m_type_index)) {
                continue;
            }

            // A buffer and an optimally tiled image may not share a bufferImageGranularity page.
            // Both alignments are powers of two, so the larger one satisfies both on a change.
            const uint64_t boundary{(block.m_holds_linear == linear) ? alignment : std::max(alignment, granularity)};
            const uint64_t offset{(block.m_used + (boundary - 1u)) & ~(boundary - 1u)};
            if ((offset < block.m_used) || (offset > block.m_capacity) || (bytes > (block.m_capacity - offset))) {
                continue;
            }
            block.m_used = offset + bytes;
            block.m_holds_linear = linear;
            return {block, offset};
        }

        Block& fresh{blocks.emplace_back(allocate())};
        fresh.m_used = bytes;
        fresh.m_holds_linear = linear;
        return {fresh, 0u};
    }

} // namespace VulkanHelpers
