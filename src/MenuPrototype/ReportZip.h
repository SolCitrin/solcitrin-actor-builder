#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// 0.7.121 (user 2026-12-04: "The easier we can make it for users to get their reports to us, the better"): Create bug
// report also packs the report folder into ONE .zip next to it, so a player drags a single file into a GitHub issue or
// uploads it once. Stored zip (no compression): no library, any Windows / 7-Zip / GitHub opens it. Pure standard C++ so
// the native tests cover it; BugReport.cpp writes the file.
namespace NPCB::ReportZip
{
    // Shared by the menu, the SKSE Menu Framework page and summary.txt. Text inside the download never names a mod site
    // (user rule 2026-12-04): "the site you downloaded Actor Builder from".
    inline constexpr const char* issueUrl = "https://github.com/SolCitrin/solcitrin-actor-builder/issues/new";
    inline constexpr const char* whereToSend =
        "Where to send it: drag the .zip into a new issue on Actor Builder's GitHub page (Report on GitHub opens it), or post "
        "on the bug / issue tab of the site you downloaded Actor Builder from with a link to the .zip (Google Drive, Dropbox).";

    // 0.7.123 (user, test 0822: "A lot of players are paranoid about alt-tabbing out of their game"): said ABOVE the buttons
    // that open a window outside the game. Same text in index.html #opt-window-warning.
    inline constexpr const char* windowWarning =
        "Heads up: Create bug report, Report on GitHub and the Open folder buttons open a window outside the game (Windows Explorer or your web browser), and Windows may switch you to it. To get back, click the game or press Alt+Tab.";

    inline std::uint32_t Crc32(std::string_view data)
    {
        static const auto table = [] {
            std::array<std::uint32_t, 256> t{};
            for (std::uint32_t i = 0; i < 256; ++i) {
                auto c = i;
                for (int k = 0; k < 8; ++k) { c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; }
                t[i] = c;
            }
            return t;
        }();
        std::uint32_t crc = 0xFFFFFFFFu;
        for (const auto ch : data) { crc = table[(crc ^ static_cast<unsigned char>(ch)) & 0xFF] ^ (crc >> 8); }
        return crc ^ 0xFFFFFFFFu;
    }

    // MS-DOS time and date as zip stores them (local time; 2-second steps; years from 1980).
    inline std::pair<std::uint16_t, std::uint16_t> DosTime(int year, int month, int day, int hour, int minute, int second)
    {
        if (year < 1980) { year = 1980; }
        const auto time = static_cast<std::uint16_t>((hour << 11) | (minute << 5) | (second / 2));
        const auto date = static_cast<std::uint16_t>(((year - 1980) << 9) | (month << 5) | day);
        return {time, date};
    }

    struct Entry
    {
        std::string name; // UTF-8, '/' separators
        std::string data;
    };

    // The whole archive in memory (a report is a few MB at most). Empty string when an entry is too large for a
    // plain zip (4 GB), which a report never reaches.
    inline std::string Build(const std::vector<Entry>& entries, std::uint16_t dosTime, std::uint16_t dosDate)
    {
        std::string out, central;
        const auto u16 = [](std::string& s, std::uint16_t v) { s.push_back(static_cast<char>(v & 0xFF)); s.push_back(static_cast<char>(v >> 8)); };
        const auto u32 = [&](std::string& s, std::uint32_t v) { u16(s, static_cast<std::uint16_t>(v & 0xFFFF)); u16(s, static_cast<std::uint16_t>(v >> 16)); };
        constexpr std::uint16_t version = 20, utf8Names = 0x0800, stored = 0;
        for (const auto& e : entries) {
            if (e.data.size() >= 0xFFFFFFFFull || e.name.size() > 0xFFFF || out.size() >= 0xFFFFFFFFull) { return {}; }
            const auto crc = Crc32(e.data);
            const auto size = static_cast<std::uint32_t>(e.data.size());
            const auto offset = static_cast<std::uint32_t>(out.size());
            u32(out, 0x04034B50u); u16(out, version); u16(out, utf8Names); u16(out, stored); u16(out, dosTime); u16(out, dosDate);
            u32(out, crc); u32(out, size); u32(out, size); u16(out, static_cast<std::uint16_t>(e.name.size())); u16(out, 0);
            out += e.name;
            out += e.data;
            u32(central, 0x02014B50u); u16(central, version); u16(central, version); u16(central, utf8Names); u16(central, stored);
            u16(central, dosTime); u16(central, dosDate); u32(central, crc); u32(central, size); u32(central, size);
            u16(central, static_cast<std::uint16_t>(e.name.size())); u16(central, 0); u16(central, 0); u16(central, 0); u16(central, 0);
            u32(central, 0); u32(central, offset);
            central += e.name;
        }
        if (entries.size() > 0xFFFF || out.size() + central.size() >= 0xFFFFFFFFull) { return {}; }
        const auto centralOffset = static_cast<std::uint32_t>(out.size());
        out += central;
        u32(out, 0x06054B50u); u16(out, 0); u16(out, 0);
        u16(out, static_cast<std::uint16_t>(entries.size())); u16(out, static_cast<std::uint16_t>(entries.size()));
        u32(out, static_cast<std::uint32_t>(central.size())); u32(out, centralOffset); u16(out, 0);
        return out;
    }
}
