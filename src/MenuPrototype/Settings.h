#pragma once
#include "PrismaProtocol.h"
#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <algorithm>

// 0.7.56 Options page (user 2026-11-14: "I hate re-setting settings on each new character"): GLOBAL settings, one
// small file Data/SKSE/Plugins/NPCB/Settings.json (under MO2 it lands in Overwrite, like the presets). Pure standard
// C++ so the native tests cover it; the file itself is read and written by BugReport.cpp.
// The file is a flat JSON object written by Actor Builder. Unknown keys are ignored and a damaged file gives the
// defaults, so a hand edit can never stop the game from loading.
namespace NPCB::Settings
{
    struct Values
    {
        bool detailedLog = false;   // "[NPCB TIMING]" lines in NPCBMenu.log (menu opening speed checks)
        bool requiemPerks = true;   // 0.7.60: Actors get Requiem Auto NPC Patcher's perks (when its files are installed)
        int hotkey = 0;             // 0.7.63: DirectInput scan code that opens the menu (0 = none)
        int hotkeyModifiers = 0;    // Hotkey.h bits: 1 Ctrl, 2 Shift, 4 Alt
        bool allClasses = false;    // 0.7.68: the class window also lists every other class in the load order
        bool allStyles = false;     // 0.7.68: same for combat styles
        bool allVoices = false;     // 0.7.68: same for adult voices used by humanoid NPCs (unique voices included)
        std::string lastCrashSeen;  // newest Crash Logger file already checked for the one-time notice
        std::string prevKey = "Q";  // 0.7.78: keys inside the menu (NPC page) for the previous / next NPC
        std::string nextKey = "E";
        std::vector<std::string> hiddenSpells; // 0.7.79: spells left out of Teach spells (SpellKey), every save
        // 0.7.125 Stage L (docs/PLAN-MENU-TOUCHUP.md decision 13, gap A5): the five settings the menu page used to keep in
        // its own browser storage, now here so every save and character shares them (style guide 5.6).
        int textSize = 0;                       // 70-200 (percent, 10% steps); 0 = never set (the page uses 100)
        std::string classFilter;                // the class window's filters, the page's own short text ("" = never set)
        std::string spellFilter;                // the spell lists' sort and filters, the page's own short text
        std::vector<std::string> spellPlugins;  // plugins hidden from the spell lists (lower case file names)
        std::vector<std::string> perkPlugins;   // plugins hidden from the Perks & effects list
        bool showCk = false;                    // decision 16: "Show CK values" on the combat style window
        bool pageImported = false;              // the page's old browser-storage values were offered once
    };

    // 0.7.125: a plugin file name as the page keys it (lower case; what the page hides from a list). At most 200 UTF-8
    // bytes (0.7.126: the page measures bytes too, and refuses 0x7F like this).
    inline constexpr std::size_t kMaxHiddenPlugins = 500;
    // 0.7.126 (review 0.7.125 row 2): the key of the "(no plugin)" row (spells and effects made in game have no file).
    // '<' and '>' cannot be in a Windows file name, so no real plugin can have this key. menu.js NO_PLUGIN is the same.
    inline constexpr std::string_view kNoPluginKey = "<no plugin>";
    inline bool ValidPluginKey(std::string_view key)
    {
        if (key.empty() || key.size() > 200) { return false; }
        for (const char ch : key) {
            const auto c = static_cast<unsigned char>(ch);
            if (c < 32 || c == 0x7F || c == '"' || c == '\\' || c == '|' || (c >= 'A' && c <= 'Z')) { return false; }
        }
        return true;
    }

    // 0.7.125: the page's filter text: short, plain characters only (the page writes and reads it; the DLL only keeps it).
    inline bool ValidPageText(std::string_view text)
    {
        if (text.size() > 160) { return false; }
        for (const char c : text) {
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ',' || c == ':' || c == '_' || c == '-')) { return false; }
        }
        return true;
    }

    // 0.7.79 Hide spell (user 2026-11-19): a spell is kept as "<plugin, lower case>|<form ID inside the plugin, hex>"
    // ("skyrim.esm|012FCD", a light plugin's "ccbgssse002-exoticarrows.esl|801"), so it survives load-order changes.
    inline constexpr std::size_t kMaxHiddenSpells = 2000;
    inline bool ValidSpellKey(std::string_view key)
    {
        const auto bar = key.rfind('|');
        if (bar == std::string_view::npos || bar == 0 || bar > 200 || key.size() - bar - 1 == 0 || key.size() - bar - 1 > 6) { return false; }
        for (std::size_t i = 0; i < bar; ++i) {
            const auto c = static_cast<unsigned char>(key[i]);
            if (c < 32 || c == '"' || c == '\\' || c == '|' || (c >= 'A' && c <= 'Z')) { return false; }
        }
        for (std::size_t i = bar + 1; i < key.size(); ++i) {
            const char c = key[i];
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) { return false; }
        }
        return true;
    }

    // 0.7.78 previous / next NPC keys: a letter, a digit, PageUp or PageDown (the browser's KeyboardEvent.key names,
    // letters upper case). The menu itself reads the keys; the DLL only keeps them in Settings.json.
    inline bool ValidNavKey(std::string_view key)
    {
        if (key.size() == 1) { return (key[0] >= 'A' && key[0] <= 'Z') || (key[0] >= '0' && key[0] <= '9'); }
        return key == "PageUp" || key == "PageDown";
    }

    // Read by OpenTiming on any thread.
    inline std::atomic<bool> detailedLog{false};
    inline std::atomic<bool> requiemPerks{true}; // read on the main thread by RequiemPerks
    inline std::atomic<int> hotkey{0};            // read by the input sink (any thread)
    inline std::atomic<int> hotkeyModifiers{0};
    inline std::atomic<bool> hotkeyCapture{false}; // Options page waits for the next key
    // 0.7.79 (user 2026-11-22: removed the hotkey in Options, then had no key to open the menu): the SKSE Menu Framework
    // page waits for the next key. Read by Actor Builder's input hook, which sees each key before SKSE Menu Framework
    // keeps it from the game.
    inline std::atomic<bool> frameworkCapture{false};
    inline std::atomic<bool> allClasses{false};    // 0.7.68, read on the main thread (class / style windows, menu data)
    inline std::atomic<bool> allStyles{false};
    inline std::atomic<bool> allVoices{false};

    namespace Detail
    {
        inline std::size_t ValueStart(std::string_view text, std::string_view key)
        {
            const std::string quoted = "\"" + std::string(key) + "\"";
            auto at = text.find(quoted);
            if (at == std::string_view::npos) { return std::string_view::npos; }
            at = text.find_first_not_of(" \t\r\n", at + quoted.size());
            if (at == std::string_view::npos || text[at] != ':') { return std::string_view::npos; }
            return text.find_first_not_of(" \t\r\n", at + 1);
        }

        inline bool Bool(std::string_view text, std::string_view key, bool fallback)
        {
            const auto at = ValueStart(text, key);
            if (at == std::string_view::npos) { return fallback; }
            if (text.substr(at, 4) == "true") { return true; }
            if (text.substr(at, 5) == "false") { return false; }
            return fallback;
        }

        inline int Int(std::string_view text, std::string_view key, int fallback, int low, int high)
        {
            const auto at = ValueStart(text, key);
            if (at == std::string_view::npos) { return fallback; }
            int value = 0;
            std::size_t i = at;
            for (; i < text.size() && text[i] >= '0' && text[i] <= '9' && i - at < 6; ++i) { value = value * 10 + (text[i] - '0'); }
            return i == at || value < low || value > high ? fallback : value;
        }

        // A list of plain strings: "key": ["a", "b"] (invalid entries are left out).
        inline std::vector<std::string> Strings(std::string_view text, std::string_view key, bool (*valid)(std::string_view), std::size_t most)
        {
            std::vector<std::string> out;
            auto at = ValueStart(text, key);
            if (at == std::string_view::npos || text[at] != '[') { return out; }
            ++at;
            while (at < text.size() && out.size() < most) {
                at = text.find_first_not_of(" \t\r\n,", at);
                if (at == std::string_view::npos || text[at] == ']') { break; }
                if (text[at] != '"') { break; }
                std::string value;
                bool closed = false;
                for (++at; at < text.size(); ++at) {
                    if (text[at] == '"') { closed = true; ++at; break; }
                    if (text[at] == '\\' && at + 1 < text.size()) { ++at; }
                    value += text[at];
                    if (value.size() > 260) { break; }
                }
                if (!closed) { break; }
                if (valid(value) && std::find(out.begin(), out.end(), value) == out.end()) { out.push_back(std::move(value)); }
            }
            return out;
        }

        // A plain string value (the only escapes Actor Builder writes are \" and \\).
        inline std::string String(std::string_view text, std::string_view key)
        {
            auto at = ValueStart(text, key);
            if (at == std::string_view::npos || text[at] != '"') { return {}; }
            std::string value;
            for (++at; at < text.size() && text[at] != '"'; ++at) {
                if (text[at] == '\\' && at + 1 < text.size()) { ++at; }
                if (static_cast<unsigned char>(text[at]) < 32) { return {}; }
                value += text[at];
                if (value.size() > 260) { return {}; }
            }
            return at < text.size() ? value : std::string{};
        }
    }

    inline Values Parse(std::string_view text)
    {
        Values v;
        if (text.size() > 512 * 1024) { return v; } // 0.7.79: room for 2000 hidden spells
        v.detailedLog = Detail::Bool(text, "detailedLog", false);
        v.requiemPerks = Detail::Bool(text, "requiemPerks", true);
        v.hotkey = Detail::Int(text, "hotkey", 0, 0, 255);
        v.hotkeyModifiers = v.hotkey ? Detail::Int(text, "hotkeyModifiers", 0, 0, 7) : 0;
        v.lastCrashSeen = Detail::String(text, "lastCrashSeen");
        v.allClasses = Detail::Bool(text, "allClasses", false);
        v.allStyles = Detail::Bool(text, "allStyles", false);
        v.allVoices = Detail::Bool(text, "allVoices", false);
        const auto prev = Detail::String(text, "prevKey"), next = Detail::String(text, "nextKey");
        if (ValidNavKey(prev)) { v.prevKey = prev; }
        if (ValidNavKey(next)) { v.nextKey = next; }
        if (v.prevKey == v.nextKey) { v.prevKey = "Q"; v.nextKey = "E"; }
        v.hiddenSpells = Detail::Strings(text, "hiddenSpells", ValidSpellKey, kMaxHiddenSpells);
        const int size = Detail::Int(text, "textSize", 0, 70, 200);
        v.textSize = size % 10 == 0 ? size : 0;
        const auto classes = Detail::String(text, "classFilter"), spells = Detail::String(text, "spellFilter");
        if (ValidPageText(classes)) { v.classFilter = classes; }
        if (ValidPageText(spells)) { v.spellFilter = spells; }
        v.spellPlugins = Detail::Strings(text, "spellPlugins", ValidPluginKey, kMaxHiddenPlugins);
        v.perkPlugins = Detail::Strings(text, "perkPlugins", ValidPluginKey, kMaxHiddenPlugins);
        v.showCk = Detail::Bool(text, "showCk", false);
        v.pageImported = Detail::Bool(text, "pageImported", false);
        return v;
    }

    inline std::string ListJson(const std::vector<std::string>& list)
    {
        std::string json = "[";
        for (const auto& key : list) { json += (json.size() > 1 ? "," : "") + Prisma::Protocol::Quote(key); }
        return json + "]";
    }

    inline std::string HiddenSpellsJson(const Values& v) { return ListJson(v.hiddenSpells); }

    // 0.7.125 the page's own settings, as one JSON object inside the options data ("page").
    inline std::string PageJson(const Values& v)
    {
        using Prisma::Protocol::Quote;
        return "{\"textSize\":" + std::to_string(v.textSize) + ",\"classFilter\":" + Quote(v.classFilter) +
            ",\"spellFilter\":" + Quote(v.spellFilter) + ",\"spellPlugins\":" + ListJson(v.spellPlugins) +
            ",\"perkPlugins\":" + ListJson(v.perkPlugins) + ",\"showCk\":" + (v.showCk ? "true" : "false") +
            ",\"imported\":" + (v.pageImported ? "true" : "false") + "}";
    }

    // 0.7.125 menu command "setoption" for the page's own settings: "textSize=<70-200>", "classFilter=<text>",
    // "spellFilter=<text>", "hideSpellPlugin=<plugin>", "unhideSpellPlugin=<plugin or *>", "hidePerkPlugin=<plugin>",
    // "unhidePerkPlugin=<plugin or *>", "pageImported=1". False = not one of these. They are quiet: no result line
    // (the page shows the change itself), so changed says whether Settings.json needs writing.
    inline bool PageOption(Values& v, std::string_view text, bool& changed)
    {
        changed = false;
        const auto eq = text.find('=');
        if (eq == std::string_view::npos) { return false; }
        const auto key = text.substr(0, eq), value = text.substr(eq + 1);
        if (key == "textSize") {
            int size = 0;
            if (value.size() < 2 || value.size() > 3 || !Prisma::Protocol::Number(value, size) || size < 70 || size > 200 || size % 10) { return true; }
            changed = v.textSize != size;
            v.textSize = size;
            return true;
        }
        if (key == "classFilter" || key == "spellFilter") {
            if (!ValidPageText(value)) { return true; }
            auto& target = key == "classFilter" ? v.classFilter : v.spellFilter;
            changed = target != value;
            target = std::string(value);
            return true;
        }
        if (key == "pageImported") {
            changed = !v.pageImported;
            v.pageImported = true;
            return true;
        }
        const bool hide = key == "hideSpellPlugin" || key == "hidePerkPlugin", unhide = key == "unhideSpellPlugin" || key == "unhidePerkPlugin";
        if (!hide && !unhide) { return false; }
        auto& list = key.find("Spell") != std::string_view::npos ? v.spellPlugins : v.perkPlugins;
        if (unhide && value == "*") { changed = !list.empty(); list.clear(); return true; }
        if (!ValidPluginKey(value)) { return true; }
        const auto found = std::find(list.begin(), list.end(), value);
        if (hide && found == list.end() && list.size() < kMaxHiddenPlugins) { list.emplace_back(value); changed = true; }
        if (unhide && found != list.end()) { list.erase(found); changed = true; }
        return true;
    }

    // 0.7.79 menu command "setoption": "hideSpell=<key>", "unhideSpell=<key>", "unhideSpell=*" (all). False = not one
    // of these; otherwise changed says whether the list changed and message is the result line.
    inline bool HideSpellOption(Values& v, std::string_view text, bool& changed, std::string& message)
    {
        changed = false;
        const bool hide = text.starts_with("hideSpell="), unhide = text.starts_with("unhideSpell=");
        if (!hide && !unhide) { return false; }
        const auto key = text.substr(hide ? 10 : 12);
        auto& list = v.hiddenSpells;
        if (unhide && key == "*") {
            changed = !list.empty();
            message = changed ? "All " + std::to_string(list.size()) + " hidden spell" + (list.size() == 1 ? " is" : "s are") + " back in the spell lists." : "No hidden spells. Nothing changed.";
            list.clear();
            return true;
        }
        if (!ValidSpellKey(key)) { message = "That spell could not be read. Nothing changed."; return true; }
        const auto found = std::find(list.begin(), list.end(), key);
        if (hide) {
            if (found != list.end()) { message = "That spell is already hidden. Nothing changed."; return true; }
            if (list.size() >= kMaxHiddenSpells) { message = "Already " + std::to_string(kMaxHiddenSpells) + " hidden spells: unhide some first. Nothing changed."; return true; }
            list.emplace_back(key);
            changed = true;
            message = "Spell hidden from the spell lists (Hidden spells brings it back).";
            return true;
        }
        if (found == list.end()) { message = "That spell is not hidden. Nothing changed."; return true; }
        list.erase(found);
        changed = true;
        message = "Spell back in the spell lists.";
        return true;
    }

    inline std::string Serialize(const Values& v)
    {
        using Prisma::Protocol::Quote;
        return "{\n  \"version\": 1,\n  \"detailedLog\": " + std::string(v.detailedLog ? "true" : "false") +
            ",\n  \"requiemPerks\": " + std::string(v.requiemPerks ? "true" : "false") +
            ",\n  \"hotkey\": " + std::to_string(v.hotkey) + ",\n  \"hotkeyModifiers\": " + std::to_string(v.hotkeyModifiers) +
            ",\n  \"allClasses\": " + std::string(v.allClasses ? "true" : "false") + ",\n  \"allStyles\": " + std::string(v.allStyles ? "true" : "false") +
            ",\n  \"allVoices\": " + std::string(v.allVoices ? "true" : "false") +
            ",\n  \"prevKey\": " + Quote(v.prevKey) + ",\n  \"nextKey\": " + Quote(v.nextKey) +
            ",\n  \"hiddenSpells\": " + HiddenSpellsJson(v) +
            ",\n  \"textSize\": " + std::to_string(v.textSize) + ",\n  \"classFilter\": " + Quote(v.classFilter) +
            ",\n  \"spellFilter\": " + Quote(v.spellFilter) + ",\n  \"spellPlugins\": " + ListJson(v.spellPlugins) +
            ",\n  \"perkPlugins\": " + ListJson(v.perkPlugins) + ",\n  \"showCk\": " + std::string(v.showCk ? "true" : "false") +
            ",\n  \"pageImported\": " + std::string(v.pageImported ? "true" : "false") +
            ",\n  \"lastCrashSeen\": " + Quote(v.lastCrashSeen) + "\n}\n";
    }

    // Menu command "setoption": "<key>=<0|1>". Only known switches.
    inline bool ParseOption(std::string_view text, std::string& key, bool& on)
    {
        const auto eq = text.find('=');
        if (eq == std::string_view::npos || eq + 2 != text.size() || (text[eq + 1] != '0' && text[eq + 1] != '1')) { return false; }
        key = std::string(text.substr(0, eq));
        on = text[eq + 1] == '1';
        return key == "detailedLog" || key == "requiemPerks" || key == "allClasses" || key == "allStyles" || key == "allVoices" || key == "showCk";
    }

    // 0.7.78 menu command "setoption": "prevKey=<key>" / "nextKey=<key>" (ValidNavKey).
    // 0.7.126 (review 0.7.125 row 4): the open hotkey also closes the menu, so it must not be a key the page uses.
    // NavKeys: the previous / next key names (ValidNavKey) the page would read for this scan code when no Ctrl or Alt is
    // held (the page ignores Ctrl / Alt presses; Shift still steps). Num 9 / Num 3 also count as Page Up / Page Down
    // (Num Lock off). Codes are DirectInput scan codes (Hotkey.h).
    inline std::vector<std::string> NavKeysOf(std::uint32_t code, int modifiers)
    {
        std::vector<std::string> out;
        if (modifiers & (1 | 4)) { return out; } // Hotkey::kCtrl | Hotkey::kAlt
        static constexpr const char* row1 = "1234567890";
        static constexpr const char* qwerty = "QWERTYUIOP";
        static constexpr const char* asdf = "ASDFGHJKL";
        static constexpr const char* zxcv = "ZXCVBNM";
        if (code >= 0x02 && code <= 0x0B) { out.emplace_back(1, row1[code - 0x02]); }
        if (code >= 0x10 && code <= 0x19) { out.emplace_back(1, qwerty[code - 0x10]); }
        if (code >= 0x1E && code <= 0x26) { out.emplace_back(1, asdf[code - 0x1E]); }
        if (code >= 0x2C && code <= 0x32) { out.emplace_back(1, zxcv[code - 0x2C]); }
        switch (code) { // the number pad (Num Lock on: digits)
        case 0x47: out.emplace_back("7"); break; case 0x48: out.emplace_back("8"); break; case 0x49: out.emplace_back("9"); out.emplace_back("PageUp"); break;
        case 0x4B: out.emplace_back("4"); break; case 0x4C: out.emplace_back("5"); break; case 0x4D: out.emplace_back("6"); break;
        case 0x4F: out.emplace_back("1"); break; case 0x50: out.emplace_back("2"); break; case 0x51: out.emplace_back("3"); out.emplace_back("PageDown"); break;
        case 0x52: out.emplace_back("0"); break; case 0xC9: out.emplace_back("PageUp"); break; case 0xD1: out.emplace_back("PageDown"); break;
        default: break;
        }
        return out;
    }

    // Why this key cannot be the open hotkey ("" = it can). keyName is Hotkey::Text's name for it.
    inline std::string HotkeyConflict(std::uint32_t code, int modifiers, const std::string& keyName, const Values& v)
    {
        if (code == 0x01) { return "Esc goes back one step in Actor Builder's menu, so it cannot also be the hotkey. Hotkey unchanged."; }
        if (code == 0x1C || code == 0x9C) { return "Enter presses the selected button in Actor Builder's menu, so it cannot also be the hotkey. Hotkey unchanged."; }
        if (code == 0x39) { return "Space presses the selected button in Actor Builder's menu, so it cannot also be the hotkey. Hotkey unchanged."; }
        const auto keys = NavKeysOf(code, modifiers);
        for (const auto& key : keys) {
            if (key == v.prevKey || key == v.nextKey) {
                return keyName + " is the " + (key == v.prevKey ? "Previous" : "Next") + " Actor key inside the menu (Settings > Keys), so it cannot also be the hotkey. "
                    "Pick another key, hold Ctrl or Alt with it, or change that Actor key first. Hotkey unchanged.";
            }
        }
        return {};
    }

    inline bool ParseKeyOption(std::string_view text, std::string& key, std::string& value)
    {
        const auto eq = text.find('=');
        if (eq == std::string_view::npos) { return false; }
        key = std::string(text.substr(0, eq));
        value = std::string(text.substr(eq + 1));
        return (key == "prevKey" || key == "nextKey") && ValidNavKey(value);
    }
}
