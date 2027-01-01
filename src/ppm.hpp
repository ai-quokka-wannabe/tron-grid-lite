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

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <vector>

namespace PpmLib
{

    enum class WriteResult {
        Written,
        OpenFailed,
        WriteFailed,
    };

    //! Writes a binary PPM header and row-major RGB pixels, dropping the readback's alpha channel.
    [[nodiscard]] inline bool writeFrame(std::ostream& file, const uint8_t* rgba, uint32_t width, uint32_t height)
    {
        file << "P6\n" << width << " " << height << "\n255\n";

        if (!file) {
            return false;
        }
        std::vector<uint8_t> row(static_cast<size_t>(width) * 3u);
        for (uint32_t y{0u}; y < height; ++y) {
            const uint8_t* source{rgba + (static_cast<size_t>(y) * width * 4u)};
            for (uint32_t x{0u}; x < width; ++x) {
                row[(static_cast<size_t>(x) * 3u) + 0u] = source[(static_cast<size_t>(x) * 4u) + 0u];
                row[(static_cast<size_t>(x) * 3u) + 1u] = source[(static_cast<size_t>(x) * 4u) + 1u];
                row[(static_cast<size_t>(x) * 3u) + 2u] = source[(static_cast<size_t>(x) * 4u) + 2u];
            }
            if (!file.write(reinterpret_cast<const char*>(row.data()), static_cast<std::streamsize>(row.size()))) {
                return false;
            }
        }
        return true;
    }

    //! Reports an open failure separately from an incomplete frame, including a failed final flush.
    [[nodiscard]] inline WriteResult write(const std::filesystem::path& path, const uint8_t* rgba, uint32_t width, uint32_t height)
    {
        std::ofstream file{path, std::ios::binary};
        if (!file.is_open()) {
            return WriteResult::OpenFailed;
        }
        const bool complete{writeFrame(file, rgba, width, height)};
        // The destructor cannot report a disk filling while the last row is still buffered.
        file.close();
        return (complete && file) ? WriteResult::Written : WriteResult::WriteFailed;
    }

    //! Returns the mapping before the recorder handles a refusal, even if a write throws.
    template <typename Readback>
    [[nodiscard]] WriteResult writeMapped(const std::filesystem::path& path, const Readback& memory, uint64_t bytes, uint32_t width, uint32_t height)
    {
        struct Mapping {
            const Readback& m_memory;

            ~Mapping()
            {
                m_memory.unmapMemory();
            }
        };

        const void* const mapped{memory.mapMemory(0u, bytes)};
        const Mapping mapping{memory};
        return write(path, static_cast<const uint8_t*>(mapped), width, height);
    }

} // namespace PpmLib
