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
#include <fstream>
#include <istream>
#include <string>
#include <utility>
#include <vector>

/*!
    Reading a compiled shader from disk. The reader checks the length and magic word.
    The build validates the instructions.

    **Nothing here mentions Vulkan**, and that is what the file is for. Loading a shader is file I/O
    and four validity questions; the answers are the same whether a device exists or not. Sitting
    behind a Vulkan header would mean a test of those four answers needed the Vulkan SDK to compile,
    which is how error paths end up untested — and error paths are the code that only runs when
    something has already gone wrong, which is exactly when it had better be right.
*/
namespace SpirvLib
{

    //! First word of every SPIR-V module, little-endian.
    inline constexpr uint32_t SPIRV_MAGIC{0x07230203u};

    //! All the words or a refusal naming the file. A refusal never carries partial words.
    struct ReadResult {
        std::vector<uint32_t> m_words;
        std::string m_error;
    };

    //! Reads the measured number of bytes from the start of a module.
    [[nodiscard]] inline ReadResult readWords(std::istream& input, const std::streamsize size_bytes, const std::string& path)
    {
        if ((size_bytes <= 0) || ((size_bytes % 4) != 0)) {
            return {{}, "SPIR-V module has an invalid size: " + path};
        }

        std::vector<uint32_t> words(static_cast<size_t>(size_bytes) / 4u);
        input.read(reinterpret_cast<char*>(words.data()), size_bytes);
        // A short read leaves a zero-filled tail. The driver would take those zeros for instructions.
        if (input.gcount() != size_bytes) {
            return {{}, "Truncated SPIR-V module: " + path};
        }
        if (words.front() != SPIRV_MAGIC) {
            return {{}, "Not a SPIR-V module: " + path};
        }
        return {std::move(words), {}};
    }

    //! Reports ordinary file errors to the caller. A pipeline constructor decides whether it can continue.
    [[nodiscard]] inline ReadResult read(const std::string& path)
    {
        std::ifstream file{path, std::ios::binary | std::ios::ate};
        if (!file.is_open()) {
            return {{}, "Failed to open SPIR-V module: " + path};
        }
        const std::streamsize size_bytes{file.tellg()};
        file.seekg(0);
        return readWords(file, size_bytes, path);
    }

} // namespace SpirvLib
