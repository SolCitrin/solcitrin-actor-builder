#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

// 1.0.2: a file name as UTF-8 text. path::string() converts to the PC's Windows code page and THROWS when that page has
// no such character: on English Windows a RaceMenu preset with a Chinese name, or "Lydia ★.jslot", ended the game
// before the main menu. This never throws for any name: a half surrogate pair (NTFS allows it) becomes U+FFFD.
namespace NPCB
{
    inline std::string PathText(const std::filesystem::path& path)
    {
        const std::wstring& wide = path.native();
        std::string out;
        out.reserve(wide.size());
        for (std::size_t i = 0; i < wide.size(); ++i) {
            std::uint32_t c = static_cast<std::uint16_t>(wide[i]);
            if (c >= 0xD800 && c <= 0xDFFF) {
                const std::uint32_t low = i + 1 < wide.size() ? static_cast<std::uint16_t>(wide[i + 1]) : 0u;
                if (c <= 0xDBFF && low >= 0xDC00 && low <= 0xDFFF) {
                    c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                    ++i;
                } else {
                    c = 0xFFFD;
                }
            }
            if (c < 0x80) {
                out += static_cast<char>(c);
            } else if (c < 0x800) {
                out += static_cast<char>(0xC0 | (c >> 6));
                out += static_cast<char>(0x80 | (c & 0x3F));
            } else if (c < 0x10000) {
                out += static_cast<char>(0xE0 | (c >> 12));
                out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (c & 0x3F));
            } else {
                out += static_cast<char>(0xF0 | (c >> 18));
                out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
                out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (c & 0x3F));
            }
        }
        return out;
    }
    // The other way round (1.1.0-test30): path(std::string) reads the text in the PC's code page. Only for valid UTF-8.
    inline std::filesystem::path PathFrom(const std::string& text)
    {
        return std::filesystem::path(std::u8string(text.begin(), text.end()));
    }
}
