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

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <system_error>

namespace TestingLib
{

    //! Owns one fixture path in a fresh directory, even when two runs choose the same name.
    class TemporaryPath {
    public:
        explicit TemporaryPath(const std::filesystem::path& name)
        {
            if (name.empty() || name.has_parent_path() || (name == ".") || (name == "..")) {
                throw std::invalid_argument{"A test fixture needs a single file name."};
            }
            const std::filesystem::path base{std::filesystem::temp_directory_path()};
            const std::string prefix{"tgl_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + "_"};
            for (std::uint64_t attempt{0u};; ++attempt) {
                m_directory = base / (prefix + std::to_string(attempt));
                m_path = m_directory / name;
                // Only the run that creates the directory can use it. A collision simply retries.
                if (std::filesystem::create_directory(m_directory)) {
                    return;
                }
            }
        }

        ~TemporaryPath()
        {
            std::error_code ignored;
            std::filesystem::remove(m_path, ignored);
            std::filesystem::remove(m_directory, ignored);
        }

        TemporaryPath(const TemporaryPath&) = delete;
        TemporaryPath& operator=(const TemporaryPath&) = delete;
        TemporaryPath(TemporaryPath&&) = delete;
        TemporaryPath& operator=(TemporaryPath&&) = delete;

        [[nodiscard]] const std::filesystem::path& path() const noexcept
        {
            return m_path;
        }

    private:
        std::filesystem::path m_directory;
        std::filesystem::path m_path;
    };

} // namespace TestingLib
