/*
    Copyright (C) 2026 The AiQuokkaWannabe Authors https://github.com/ai-quokka-wannabe/tron-grid-lite

    This program is free software: you can redistribute it and/or modify it under the terms of
    the GNU General Public License as published by the Free Software Foundation, either version
    3 of the License, or (at your option) any later version.

    This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
    without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
    See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along with this program.
    If not, see https://www.gnu.org/licenses/.
*/

#include <lnk/lnk_client.h>
#include <cstdint>

// Each variant agrees on the size of the table and disagrees on one of the checks that follow.
extern "C" const LnkClientVTable* lnkGetClientVTable(std::uint32_t)
{
    static constexpr LnkClientVTable TABLE{[]() {
        LnkClientVTable table{};
        table.vtable_bytes = sizeof(LnkClientVTable);
        table.abi_version = LNK_CLIENT_ABI_VERSION;
#if defined(TGL_WRONG_ABI)
        ++table.abi_version;
#endif
        table.protocol_version = []() -> std::uint32_t {
#if defined(TGL_WRONG_PROTOCOL)
            return LNK_PROTOCOL_VERSION + 1u;
#else
            return LNK_PROTOCOL_VERSION;
#endif
        };
        table.protocol_fingerprint = [](std::uint8_t* bytes) {
            constexpr char HEX[]{TGL_LINK_FINGERPRINT};
            const auto nibble = [](const char digit) {
                return (digit <= '9') ? (digit - '0') : (digit - 'a' + 10);
            };
            for (std::uint32_t index{0u}; index < 32u; ++index) {
                bytes[index] = static_cast<std::uint8_t>((nibble(HEX[index * 2u]) << 4u) | nibble(HEX[(index * 2u) + 1u]));
            }
#if defined(TGL_WRONG_FINGERPRINT)
            bytes[0] ^= 1u;
#endif
        };
        return table;
    }()};
    return &TABLE;
}
