#pragma once
#include <string_view>

// 0.7.125 Stage L (docs/PLAN-MENU-TOUCHUP.md decision 12, style guide 9.5): Actor Builder's menu follows the colour preset
// the player picked in Quest Search and Notification Overlay (QSNO, same author). QSNO saves it as iTheme=<id> in the
// [Settings page] section of Documents/My Games/Skyrim Special Edition/SKSE/QuestSearchOverlay_Settings.ini; 0.7.126: when
// that file names none, [Look] iTheme of QSNO's main INI counts (Pick). BugReport.cpp reads both files each time the menu
// asks for its options and the page turns the id into colours (its copy of QSNO's view/boxes.js PRESETS + derive()).
// Pure standard C++ (no game types) so the native tests cover it.
namespace NPCB::QsoTheme
{
    namespace Detail
    {
        inline std::string_view Trim(std::string_view s)
        {
            while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) { s.remove_prefix(1); }
            while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) { s.remove_suffix(1); }
            return s;
        }

        inline bool SameText(std::string_view a, std::string_view b)
        {
            if (a.size() != b.size()) { return false; }
            for (std::size_t i = 0; i < a.size(); ++i) {
                char x = a[i], y = b[i];
                if (x >= 'A' && x <= 'Z') { x = static_cast<char>(x - 'A' + 'a'); }
                if (y >= 'A' && y <= 'Z') { y = static_cast<char>(y - 'A' + 'a'); }
                if (x != y) { return false; }
            }
            return true;
        }
    }

    // The iTheme value of the given section ([Settings page] in the player's file, [Look] in QSNO's main INI), or -1 when
    // there is none or it is not a plain number 0-999.
    // Section and key names ignore case (as Windows INI reading does); the first iTheme line of the section counts;
    // ';' or '#' starts a comment; a UTF-8 BOM and CRLF line ends are fine.
    inline int Parse(std::string_view text, std::string_view section = "Settings page")
    {
        if (text.size() > 256 * 1024) { return -1; }
        if (text.starts_with("\xEF\xBB\xBF")) { text.remove_prefix(3); }
        bool inSection = false;
        while (!text.empty()) {
            const auto end = text.find('\n');
            auto line = Detail::Trim(text.substr(0, end));
            text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
            if (line.empty() || line.front() == ';' || line.front() == '#') { continue; }
            if (line.front() == '[') {
                const auto close = line.find(']');
                inSection = close != std::string_view::npos && Detail::SameText(Detail::Trim(line.substr(1, close - 1)), section);
                continue;
            }
            if (!inSection) { continue; }
            const auto eq = line.find('=');
            if (eq == std::string_view::npos || !Detail::SameText(Detail::Trim(line.substr(0, eq)), "iTheme")) { continue; }
            auto value = line.substr(eq + 1);
            const auto comment = value.find_first_of(";#");
            value = Detail::Trim(value.substr(0, comment));
            if (value.empty() || value.size() > 3) { return -1; }
            int id = 0;
            for (const char c : value) {
                if (c < '0' || c > '9') { return -1; }
                id = id * 10 + (c - '0');
            }
            return id;
        }
        return -1;
    }

    // 0.7.126 (review 0.7.125 row 5): QSNO reads its main INI (Data/SKSE/Plugins/QuestSearchOverlay.ini, [Look] iTheme)
    // first and then the player's file (My Games/.../SKSE/QuestSearchOverlay_Settings.ini, [Settings page] iTheme), so
    // the player's in-game choice wins. Same order here. nullptr = that file is not there.
    enum class Source { None, Player, Ini };
    struct Choice
    {
        int id = -1;                    // -1: no preset named anywhere (QSNO then uses 0, Thalmor)
        Source source = Source::None;
    };
    inline Choice Pick(const std::string_view* player, const std::string_view* ini)
    {
        if (player) {
            if (const int id = Parse(*player, "Settings page"); id >= 0) { return {id, Source::Player}; }
        }
        if (ini) {
            if (const int id = Parse(*ini, "Look"); id >= 0) { return {id, Source::Ini}; }
        }
        return {};
    }
    inline const char* SourceName(Source s) { return s == Source::Player ? "player" : s == Source::Ini ? "ini" : ""; }
}
