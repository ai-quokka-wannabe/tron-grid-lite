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

#include "../spirv.hpp"
#include "temporary_path.hpp"
#include <testing/testing.hpp>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

// The reader needs no Vulkan SDK. Check the precise refusal as well as the absence of partial words.

namespace
{

    //! Writes the small byte and word sequences used by the reader tests.
    class TemporaryFile {
    public:
        explicit TemporaryFile(const std::string& name) :
            m_file(name)
        {
        }

        //! Writes raw bytes, which is how a file of a deliberately wrong size gets made.
        void writeBytes(const std::vector<unsigned char>& bytes) const
        {
            std::ofstream out{m_file.path(), std::ios::binary};
            out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        }

        //! Writes whole words without attempting to assemble shader instructions.
        void writeWords(const std::vector<uint32_t>& words) const
        {
            std::ofstream out{m_file.path(), std::ios::binary};
            out.write(reinterpret_cast<const char*>(words.data()), static_cast<std::streamsize>(words.size() * sizeof(uint32_t)));
        }

        [[nodiscard]] std::string path() const
        {
            return m_file.path().string();
        }

    private:
        TestingLib::TemporaryPath m_file;
    };

    //! Pin the guard as well as the refusal. A failed open would also fail the size check.
    [[nodiscard]] bool refusedBecause(const std::string& path, const std::string& expected)
    {
        const SpirvLib::ReadResult result{SpirvLib::read(path)};
        return result.m_words.empty() && (result.m_error.find(expected) != std::string::npos) && result.m_error.ends_with(path);
    }

} // namespace

TEST_CASE(a_sequence_beginning_with_the_magic_word_reads_back_word_for_word)
{
    // The success case first, because a set of tests in which everything fails proves only that the
    // function is capable of failing.
    const TemporaryFile file{"words.spv"};
    const std::vector<uint32_t> written{SpirvLib::SPIRV_MAGIC, 0x00010600u, 0u, 42u};
    file.writeWords(written);

    const auto [read, error]{SpirvLib::read(file.path())};
    TEST_CHECK(error.empty());

    TEST_CHECK_EQUAL(read.size(), written.size());
    for (size_t index{0u}; index < written.size(); ++index) {
        TEST_CHECK_EQUAL(read[index], written[index]);
    }
}

TEST_CASE(two_fixtures_with_the_same_name_have_independent_lifetimes)
{
    const TemporaryFile first{"shared.spv"};
    first.writeWords({SpirvLib::SPIRV_MAGIC});
    {
        const TemporaryFile second{"shared.spv"};
        TEST_CHECK(first.path() != second.path());
        TEST_CHECK(refusedBecause(second.path(), "Failed to open"));
    }
    TEST_CHECK(SpirvLib::read(first.path()).m_error.empty());
}

TEST_CASE(a_missing_file_is_refused)
{
    const TemporaryFile file{"absent.spv"}; // Constructed and never written, so it does not exist.
    TEST_CHECK(refusedBecause(file.path(), "Failed to open"));
}

TEST_CASE(an_empty_file_is_refused)
{
    // Zero bytes is a whole number of words, so the size test has to reject it explicitly rather
    // than relying on the modulo. It matters because the magic-number check reads words.front(),
    // and on an empty vector that is a read past the end rather than a diagnosis.
    const TemporaryFile file{"empty.spv"};
    file.writeBytes({});

    TEST_CHECK(refusedBecause(file.path(), "invalid size"));
}

TEST_CASE(a_file_that_is_not_a_whole_number_of_words_is_refused)
{
    const TemporaryFile file{"ragged.spv"};
    file.writeBytes({0x03u, 0x02u, 0x23u, 0x07u, 0x00u}); // Correct magic, then one byte too many.

    TEST_CHECK(refusedBecause(file.path(), "invalid size"));
}

TEST_CASE(a_module_that_shrinks_after_measurement_returns_no_partial_words)
{
    // The stream has a valid first word but only half the measured bytes. No file race needed.
    const std::string bytes{reinterpret_cast<const char*>(&SpirvLib::SPIRV_MAGIC), sizeof(uint32_t)};
    std::istringstream input{bytes};
    const SpirvLib::ReadResult result{SpirvLib::readWords(input, 8, "short.spv")};
    TEST_CHECK(result.m_words.empty());
    TEST_CHECK_EQUAL(result.m_error, std::string{"Truncated SPIR-V module: short.spv"});
}

TEST_CASE(a_file_that_is_not_spirv_is_refused)
{
    /*
        The likeliest mistake in practice: a path that resolves to a real, readable file of the right
        shape that simply is not a shader. Without the magic-number check this reaches the driver's
        SPIR-V parser, which is a far worse place to find out.
    */
    const TemporaryFile file{"impostor.spv"};
    file.writeWords({0xDEADBEEFu, 0x00010600u, 0u, 0u});

    TEST_CHECK(refusedBecause(file.path(), "Not a SPIR-V module"));
}

TEST_CASE(a_directory_is_refused_rather_than_read)
{
    // A path that exists and is readable in every sense except the one that matters. Which guard
    // fires differs by platform — an open that fails outright, or one that succeeds and then
    // reports a size no file has — so this is the one case that asserts the refusal rather than
    // the reason.
    const std::string directory{std::filesystem::temp_directory_path().string()};

    const SpirvLib::ReadResult result{SpirvLib::read(directory)};
    TEST_CHECK(result.m_words.empty());
    TEST_CHECK(result.m_error.ends_with(directory));
}

TEST_CASE(the_reader_accepts_a_single_magic_word_as_its_minimum)
{
    // The reader accepts one whole word with the right magic. A complete module needs more.
    const TemporaryFile file{"one_word.spv"};
    file.writeWords({SpirvLib::SPIRV_MAGIC});

    const auto [read, error]{SpirvLib::read(file.path())};
    TEST_CHECK(error.empty());
    TEST_CHECK_EQUAL(read.size(), static_cast<size_t>(1));
    TEST_CHECK_EQUAL(read.front(), SpirvLib::SPIRV_MAGIC);
}

int main()
{
    return static_cast<int>(TestingLib::runAll());
}
