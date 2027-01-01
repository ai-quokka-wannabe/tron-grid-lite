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

#include "../memory_type.hpp"
#include <testing/testing.hpp>
#include <array>
#include <cstdint>
#include <vector>

TEST_CASE(the_resource_and_the_requested_properties_must_both_allow_the_memory_type)
{
    constexpr std::array<uint32_t, 4> FLAGS{3u, 1u, 7u, 3u};
    const auto properties = [&](const uint32_t index) {
        return FLAGS[index];
    };
    TEST_CHECK(VulkanHelpers::findMemoryType(4u, 0b1111u, 3u, properties) == 0u);
    TEST_CHECK(VulkanHelpers::findMemoryType(4u, 0b1110u, 3u, properties) == 2u);
    TEST_CHECK(!VulkanHelpers::findMemoryType(4u, 0b0010u, 3u, properties).has_value());
    TEST_CHECK(!VulkanHelpers::findMemoryType(4u, 0u, 0u, properties).has_value());
    TEST_CHECK(!VulkanHelpers::findMemoryType(2u, 0b1100u, 3u, properties).has_value());
}

TEST_CASE(a_block_can_only_be_reused_if_the_resource_allows_its_type)
{
    TEST_CHECK(VulkanHelpers::allowsMemoryType(0x80000000u, 31u));
    TEST_CHECK(!VulkanHelpers::allowsMemoryType(0x80000000u, 0u));
    TEST_CHECK(VulkanHelpers::allowsMemoryType(0x80000001u, 0u));
    TEST_CHECK(!VulkanHelpers::allowsMemoryType(0x80000001u, 1u));
    TEST_CHECK(!VulkanHelpers::allowsMemoryType(UINT32_MAX, 32u));
}

TEST_CASE(the_last_type_in_a_full_mask_can_be_selected)
{
    const auto properties = [](uint32_t) {
        return 3u;
    };
    TEST_CHECK(VulkanHelpers::findMemoryType(32u, 0x80000000u, 3u, properties) == 31u);
}

TEST_CASE(an_allowed_block_with_room_is_reused_before_choosing_a_fresh_type)
{
    std::vector<VulkanHelpers::BlockSpace> blocks;
    const auto place = [&](uint32_t type_bits, uint64_t bytes, bool linear) {
        const auto allocate = [&] {
            const auto properties = [](uint32_t index) {
                return (index == 1u) ? 1u : 3u;
            };
            const uint32_t type{VulkanHelpers::findMemoryType(3u, type_bits, 3u, properties).value()};
            return VulkanHelpers::BlockSpace{.m_type_index = type, .m_capacity = 48u};
        };
        return VulkanHelpers::placeMemory(blocks, type_bits, bytes, 8u, linear, 32u, allocate).second;
    };

    TEST_CHECK_EQUAL(place(0b100u, 5u, true), 0u);
    TEST_CHECK_EQUAL(blocks.size(), 1u);
    TEST_CHECK_EQUAL(blocks.front().m_type_index, 2u);

    // Both 0 and 2 qualify. Only a new allocation would choose 0.
    TEST_CHECK_EQUAL(place(0b101u, 3u, true), 8u);
    TEST_CHECK_EQUAL(blocks.size(), 1u);
    TEST_CHECK_EQUAL(blocks.front().m_used, 11u);
    TEST_CHECK_EQUAL(place(0b001u, 2u, true), 0u);
    TEST_CHECK_EQUAL(blocks.size(), 2u);
    TEST_CHECK_EQUAL(blocks.back().m_type_index, 0u);

    // The change from buffer to image starts a new page and fills the first block exactly.
    TEST_CHECK_EQUAL(place(0b100u, 16u, false), 32u);
    TEST_CHECK_EQUAL(blocks.size(), 2u);
    TEST_CHECK_EQUAL(place(0b100u, 1u, false), 0u);
    TEST_CHECK_EQUAL(blocks.size(), 3u);
}

int main()
{
    return static_cast<int>(TestingLib::runAll());
}
