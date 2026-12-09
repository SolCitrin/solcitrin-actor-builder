#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

// 0.7.57 name casing (full LoreRim 2026-11-11: "Delphine" came back "delphine", races "IMPERIAL"): text that passes
// through Papyrus takes the spelling of the game's shared, case-insensitive string table. The DLL knows the right
// spellings (race names read in C++, preset names from their files, the NPCs' live names read in C++) and puts them
// back into result text before it is shown or logged. Pure standard C++ so the native tests cover it.
namespace NPCB::Casing
{
    namespace Detail
    {
        inline bool Letter(unsigned char c) { return std::isalnum(c) || c >= 128 || c == '\''; }
        inline bool SameNoCase(std::string_view a, std::string_view b)
        {
            return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
                return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
            });
        }
    }

    // Every whole-word, case-insensitive occurrence of a known name gets that name's spelling. Longer names win
    // (a preset "Delphine 2026-11-10 19.29" before the NPC name "Delphine"); among equally long names the earlier
    // one in `names` wins, so callers list the NPCs' live names first (the true state stays the true state).
    inline std::string Fix(std::string_view text, std::vector<std::string> names)
    {
        names.erase(std::remove_if(names.begin(), names.end(), [](const std::string& n) { return n.size() < 2 || n.size() > 128; }), names.end());
        std::stable_sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return a.size() > b.size(); });
        std::string out;
        out.reserve(text.size());
        for (std::size_t i = 0; i < text.size();) {
            const bool start = i == 0 || !Detail::Letter(static_cast<unsigned char>(text[i - 1]));
            bool replaced = false;
            if (start) {
                for (const auto& name : names) {
                    if (i + name.size() > text.size()) { continue; }
                    const auto end = i + name.size();
                    if ((end < text.size() && Detail::Letter(static_cast<unsigned char>(text[end])) && Detail::Letter(static_cast<unsigned char>(name.back()))) ||
                        !Detail::SameNoCase(text.substr(i, name.size()), name)) { continue; }
                    out += name;
                    i = end;
                    replaced = true;
                    break;
                }
            }
            if (!replaced) { out += text[i++]; }
        }
        return out;
    }

    // "Delphine" vs "delphine": the same name, different spelling.
    inline bool CaseOnlyDiffers(std::string_view wanted, std::string_view got)
    {
        return wanted != got && Detail::SameNoCase(wanted, got);
    }
}
