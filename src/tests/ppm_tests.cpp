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

#include "../ppm.hpp"
#include "temporary_path.hpp"
#include <testing/testing.hpp>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <streambuf>
#include <string>

namespace
{

    //! Room for the one-pixel header and only two of the three colour bytes.
    class ShortFrame : public std::streambuf {
    public:
        ShortFrame()
        {
            setp(m_bytes, m_bytes + sizeof(m_bytes));
        }

    private:
        char m_bytes[13]{};
    };

} // namespace

TEST_CASE(a_frame_keeps_both_rows_in_order_and_leaves_out_alpha)
{
    constexpr uint8_t PIXELS[]{1, 2, 3, 99, 4, 5, 6, 98, 7, 8, 9, 97, 10, 11, 12, 96};
    std::ostringstream stream;
    TEST_CHECK(PpmLib::writeFrame(stream, PIXELS, 2u, 2u));
    const std::string expected{"P6\n2 2\n255\n\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c"};
    TEST_CHECK_EQUAL(stream.str(), expected);
}

TEST_CASE(a_frame_missing_its_last_byte_reports_failure)
{
    constexpr uint8_t PIXEL[]{1, 2, 3, 4};
    ShortFrame buffer;
    std::ostream stream{&buffer};
    TEST_CHECK(!PpmLib::writeFrame(stream, PIXEL, 1u, 1u));
    TEST_CHECK(stream.fail());
}

TEST_CASE(a_directory_cannot_be_opened_as_a_frame)
{
    constexpr uint8_t PIXEL[]{1, 2, 3, 4};
    TEST_CHECK(PpmLib::write(std::filesystem::temp_directory_path(), PIXEL, 1u, 1u) == PpmLib::WriteResult::OpenFailed);
}

TEST_CASE(a_blocked_frame_returns_the_mapping_once_before_reporting_failure)
{
    struct Readback {
        mutable uint32_t m_maps{0u};
        mutable uint32_t m_unmaps{0u};

        [[nodiscard]] const void* mapMemory(const uint64_t offset, const uint64_t bytes) const
        {
            static constexpr uint8_t PIXEL[]{1, 2, 3, 4};
            TEST_CHECK_EQUAL(offset, 0u);
            TEST_CHECK_EQUAL(bytes, sizeof(PIXEL));
            ++m_maps;
            return PIXEL;
        }

        void unmapMemory() const noexcept
        {
            ++m_unmaps;
        }
    };

    const TestingLib::TemporaryPath blocked{"frame_00000.ppm"};
    TEST_CHECK(std::filesystem::create_directory(blocked.path()));
    const Readback readback{};
    const PpmLib::WriteResult result{PpmLib::writeMapped(blocked.path(), readback, 4u, 1u, 1u)};
    TEST_CHECK_EQUAL(readback.m_maps, 1u);
    TEST_CHECK_EQUAL(readback.m_unmaps, 1u);
    TEST_CHECK(result == PpmLib::WriteResult::OpenFailed);
}

#if defined(__linux__)
TEST_CASE(a_buffered_frame_reports_a_failure_on_close)
{
    const std::filesystem::path full{"/dev/full"};
    if (std::filesystem::is_character_file(full)) {
        // The whole frame fits in the stream buffer. The device refuses the final flush.
        constexpr uint8_t PIXEL[]{1, 2, 3, 4};
        TEST_CHECK(PpmLib::write(full, PIXEL, 1u, 1u) == PpmLib::WriteResult::WriteFailed);
    }
}
#endif

int main()
{
    return static_cast<int>(TestingLib::runAll());
}
