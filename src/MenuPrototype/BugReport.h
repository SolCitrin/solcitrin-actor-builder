#pragma once
#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

// 0.7.56 bug report (user design 2026-11-14, docs/HANDOFF-20261114-OPTIONS-REPORT.md): "Create bug report" on the
// Options page copies Actor Builder's own logs, only Actor Builder's Papyrus lines and the newest Crash Logger files
// into Documents/My Games/Skyrim Special Edition/SKSE/NPCB Reports/<date time>/ with a summary.txt. Pure standard
// C++ (the text rules) so the native tests cover them; the file side is BugReport.cpp.
// Only what helps find Actor Builder problems: no save files, no other mods' Papyrus lines, and the Windows user name
// in copied paths is replaced by <user>. 1.1.0-test35 (item 162): the character names in crash logs become <player>.
namespace NPCB::BugReport
{
    namespace Detail
    {
        inline bool ContainsNoCase(std::string_view text, std::string_view needle)
        {
            if (needle.empty() || needle.size() > text.size()) { return needle.empty(); }
            return std::search(text.begin(), text.end(), needle.begin(), needle.end(), [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
            }) != text.end();
        }

        inline std::vector<std::string_view> Lines(std::string_view text)
        {
            std::vector<std::string_view> lines;
            std::size_t start = 0;
            while (start < text.size()) {
                auto end = text.find('\n', start);
                if (end == std::string_view::npos) { end = text.size(); }
                auto line = text.substr(start, end - start);
                if (!line.empty() && line.back() == '\r') { line.remove_suffix(1); }
                lines.push_back(line);
                start = end + 1;
            }
            return lines;
        }

        // Crash Logger section headers start at column 0 in capitals and end with ':' ("REGISTERS:",
        // "CALL STACK ([P]robable / [S]tack scan):", "POSSIBLE RELEVANT OBJECTS:"); the section's lines are indented.
        inline bool Header(std::string_view line)
        {
            return !line.empty() && line.back() == ':' && std::isupper(static_cast<unsigned char>(line.front())) &&
                line.find('\t') == std::string_view::npos;
        }
    }

    // Actor Builder's code and scripts. Its plugin files are only "objects" (an NPC or a form of ours in the crash).
    inline constexpr std::string_view codeMarks[] = {"NPCBMenu.dll", "NPCBPoolController", "NPCBMenuBridge", "NPCBAppearance", "NPCBBackstage"};
    inline constexpr std::string_view objectMarks[] = {"NPCBuilder.esp", "NPCBBackstageCell.esp", "NPCBPoolController", "NPCBMenuBridge", "NPCBAppearance", "NPCBBackstage"};

    // The lines of the section whose header starts with `name` (e.g. "CALL STACK", "POSSIBLE RELEVANT OBJECTS"),
    // without the header; empty when the file has no such section.
    inline std::vector<std::string> Section(std::string_view crash, std::string_view name)
    {
        std::vector<std::string> lines;
        bool inside = false;
        for (const auto line : Detail::Lines(crash)) {
            if (line.empty()) { continue; }
            const bool indented = line.front() == '\t' || line.front() == ' ';
            if (inside) {
                if (!indented) { break; } // the next section (or any unindented line) ends this one
                lines.emplace_back(line);
            } else if (!indented && line.rfind(name, 0) == 0 && Detail::Header(line)) {
                inside = true;
            }
        }
        return lines;
    }

    // The section lines that name Actor Builder (at most 12, trimmed to 300 characters each for the summary).
    inline std::vector<std::string> Matches(const std::vector<std::string>& lines, bool objects)
    {
        std::vector<std::string> found;
        for (const auto& line : lines) {
            bool hit = false;
            if (objects) { for (auto mark : objectMarks) { hit = hit || Detail::ContainsNoCase(line, mark); } }
            else { for (auto mark : codeMarks) { hit = hit || Detail::ContainsNoCase(line, mark); } }
            if (hit && found.size() < 12) {
                auto trimmed = line;
                const auto first = trimmed.find_first_not_of(" \t");
                trimmed = first == std::string::npos ? std::string{} : trimmed.substr(first);
                if (trimmed.size() > 300) { trimmed = trimmed.substr(0, 300) + "..."; }
                found.push_back(trimmed);
            }
        }
        return found;
    }

    struct CrashCheck
    {
        bool hasCallStack = false;            // the file has a call stack section (a Crash Logger file)
        std::vector<std::string> inStack;     // call stack lines naming NPCBMenu.dll or an NPCB script
        std::vector<std::string> inObjects;   // "possible relevant objects" naming an NPCB form or script
        bool Involved() const { return !inStack.empty() || !inObjects.empty(); }
    };

    // Only the call stack (and the relevant objects) count: NPCBMenu.dll is in the module list of every crash.
    inline CrashCheck Check(std::string_view crash)
    {
        CrashCheck c;
        const auto stack = Section(crash, "CALL STACK");
        c.hasCallStack = !stack.empty();
        c.inStack = Matches(stack, false);
        c.inObjects = Matches(Section(crash, "POSSIBLE RELEVANT OBJECTS"), true);
        return c;
    }

    // Papyrus.N.log: only Actor Builder's entries. An entry is a "[date - time] ..." line plus its indented stack lines
    // (a script error names the script only in the stack lines below it).
    inline std::string PapyrusLines(std::string_view log, std::size_t& kept)
    {
        std::string out;
        kept = 0;
        std::vector<std::string_view> entry;
        const auto flush = [&] {
            bool ours = false;
            for (const auto line : entry) {
                ours = ours || line.find("[NPCBuilder") != std::string_view::npos;
                for (auto mark : codeMarks) { ours = ours || Detail::ContainsNoCase(line, mark); }
            }
            if (ours) {
                for (const auto line : entry) { out.append(line); out += "\r\n"; }
                ++kept;
            }
            entry.clear();
        };
        for (const auto line : Detail::Lines(log)) {
            if (!line.empty() && line.front() == '[') { flush(); }
            entry.push_back(line);
        }
        flush();
        return out;
    }

    // "C:\Users\<name>\..." and "C:/Users/<name>/..." -> "<user>" (case-insensitive). Nothing when the name is empty.
    inline std::string ScrubUser(std::string text, std::string_view user)
    {
        if (user.empty() || user.size() > 128) { return text; }
        for (std::string_view users : {std::string_view("\\Users\\"), std::string_view("/Users/")}) {
            std::size_t at = 0;
            while (true) {
                auto it = std::search(text.begin() + static_cast<std::ptrdiff_t>(at), text.end(), users.begin(), users.end(), [](char a, char b) {
                    return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
                });
                if (it == text.end()) { break; }
                const auto name = static_cast<std::size_t>(it - text.begin()) + users.size();
                const auto after = name + user.size();
                const bool same = after <= text.size() && Detail::ContainsNoCase(std::string_view(text).substr(name, user.size()), user) &&
                    (after == text.size() || text[after] == '\\' || text[after] == '/' || text[after] == '"' || text[after] == ' ' || text[after] == '\r' || text[after] == '\n');
                if (same) { text.replace(name, user.size(), "<user>"); at = name + 6; }
                else { at = name; }
            }
        }
        return text;
    }

    // 1.1.0-test35 (item 162): the player character names a crash log gives away. Two forms (the second found by Save Safety
    // Indicator's hub in real logs, half of them have only that one):
    // - one line: (FormID 0x14 -> PlayerCharacter* 0x...) "Name" [0x00000014] ("Some.esp"), or any "Name" [0x00000007 / 14];
    // - an object block: a line 'Name: "..."' and below it 'FormID: 0x00000007' (the player's NPC record) or 0x00000014.
    inline std::vector<std::string> PlayerNames(std::string_view crash)
    {
        std::vector<std::string> names;
        const auto take = [&](std::string_view name) {
            if (!name.empty() && name.size() <= 128 && std::find(names.begin(), names.end(), name) == names.end()) { names.emplace_back(name); }
        };
        constexpr std::string_view mark = "PlayerCharacter*";
        std::string_view blockName;
        for (const auto line : Detail::Lines(crash)) {
            for (const std::string_view id : {std::string_view("\" [0x00000014]"), std::string_view("\" [0x00000007]")}) {
                const auto end = line.find(id);
                const auto open = line.find('"');
                if (end != std::string_view::npos && open < end) { take(line.substr(open + 1, end - open - 1)); }
            }
            if (const auto at = line.find(mark); at != std::string_view::npos) {
                const auto open = line.find('"', at + mark.size());
                if (open != std::string_view::npos) {
                    auto end = line.find("\" [", open + 1); // a name may hold a quote itself
                    if (end == std::string_view::npos) { end = line.find('"', open + 1); }
                    if (end != std::string_view::npos) { take(line.substr(open + 1, end - open - 1)); }
                }
            }
            const auto first = line.find_first_not_of(" \t");
            const auto text = first == std::string_view::npos ? std::string_view{} : line.substr(first);
            if (text.starts_with("Name: \"") && text.rfind('"') > 6) { blockName = text.substr(7, text.rfind('"') - 7); }
            else if (text.starts_with("FormID: ")) {
                if (text.starts_with("FormID: 0x00000007") || text.starts_with("FormID: 0x00000014")) { take(blockName); }
                blockName = {};
            } else if (text.starts_with("File: ") || text.starts_with("[")) { blockName = {}; } // another object begins
        }
        return names;
    }

    // Every exact "Name" in quotes -> "<player>". Only whole quoted texts, so a short name never damages another word.
    inline std::string ScrubPlayer(std::string text, const std::vector<std::string>& names)
    {
        for (const auto& name : names) {
            if (name.empty()) { continue; }
            const auto quoted = '"' + name + '"';
            constexpr std::string_view instead = "\"<player>\"";
            for (auto at = text.find(quoted); at != std::string::npos; at = text.find(quoted, at + instead.size())) {
                text.replace(at, quoted.size(), instead);
            }
        }
        return text;
    }

    // The first line containing `mark` (e.g. "PrismaUI " in PrismaUI.log, "SKSE64 runtime" in skse64.log).
    inline std::string FirstLineWith(std::string_view text, std::string_view mark)
    {
        for (const auto line : Detail::Lines(text.substr(0, std::min<std::size_t>(text.size(), 64 * 1024)))) {
            if (line.find(mark) != std::string_view::npos) { return std::string(line.substr(0, 300)); }
        }
        return {};
    }

    // Crash Logger names its files "crash-YYYY-MM-DD-HH-MM-SS.log", so the newest sorts last.
    inline bool CrashFileName(std::string_view name)
    {
        return name.size() >= 10 && name.size() <= 64 && name.rfind("crash-", 0) == 0 && name.ends_with(".log");
    }

    // 0.7.58 summary.txt in words. Follower code "F1M0R3T0W0" (follower eligible, marriage eligible, relationship rank
    // -4..4, following now, married) -> "can recruit, Ally"; behaviour "P1A1C3M0S2" -> "Essential, Aggressive, Brave,
    // Any crime, Helps friends and allies" ("P0" = never changed). Unknown text is returned as it is.
    // 0.7.78 (full LoreRim 2026-11-19: "p1A1C3M0S2"): text from Papyrus can come back in another case (the game's
    // shared, case-insensitive string table), so the codes are read without regard to case.
    inline std::string Upper(std::string_view text)
    {
        std::string out(text);
        for (auto& c : out) { if (c >= 'a' && c <= 'z') { c = static_cast<char>(c - 'a' + 'A'); } }
        return out;
    }

    inline std::string FollowerText(std::string_view raw)
    {
        const auto upper = Upper(raw);
        const std::string_view code = upper;
        if (code.size() < 8 || code[0] != 'F' || code[2] != 'M' || code[4] != 'R') { return std::string(raw); }
        static constexpr const char* ranks[] = {"Archnemesis", "Enemy", "Foe", "Rival", "Acquaintance", "Friend", "Confidant", "Ally", "Lover"};
        const auto t = code.find('T', 5), w = code.find('W', 5);
        int rank = 0;
        try { rank = std::stoi(std::string(code.substr(5, (t == std::string_view::npos ? code.size() : t) - 5))); } catch (...) { return std::string(raw); }
        if (rank < -4 || rank > 4) { return std::string(raw); }
        std::string text = code[1] == '1' ? "can recruit" : "not recruitable";
        if (code[3] == '1') { text += ", can marry"; }
        text += std::string(", ") + ranks[rank + 4];
        if (t != std::string_view::npos && t + 1 < code.size() && code[t + 1] == '1') { text += ", following you"; }
        if (w != std::string_view::npos && w + 1 < code.size() && code[w + 1] == '1') { text += ", your spouse"; }
        return text;
    }

    inline std::string BehaviourText(std::string_view raw)
    {
        const auto upper = Upper(raw);
        const std::string_view code = upper;
        static constexpr const char* protection[] = {"Essential (default)", "Essential", "Protected", "Mortal"};
        static constexpr const char* aggression[] = {"Unaggressive", "Aggressive", "Very aggressive", "Frenzied"};
        static constexpr const char* confidence[] = {"Cowardly", "Cautious", "Average", "Brave", "Foolhardy"};
        static constexpr const char* morality[] = {"Any crime", "Violence against enemies", "Property crime only", "No crime"};
        static constexpr const char* assistance[] = {"Helps nobody", "Helps allies", "Helps friends and allies"};
        const auto digit = [&](std::size_t at, int high) { return at < code.size() && code[at] >= '0' && code[at] - '0' <= high ? code[at] - '0' : -1; };
        if (code.size() < 2 || code[0] != 'P' || digit(1, 3) < 0) { return std::string(raw); }
        std::string text = protection[digit(1, 3)];
        if (code.size() == 2) { return text; }
        if (code.size() != 10 || code[2] != 'A' || code[4] != 'C' || code[6] != 'M' || code[8] != 'S' ||
            digit(3, 3) < 0 || digit(5, 4) < 0 || digit(7, 3) < 0 || digit(9, 2) < 0) { return std::string(raw); }
        return text + ", " + aggression[digit(3, 3)] + ", " + confidence[digit(5, 4)] + ", " + morality[digit(7, 3)] + ", " + assistance[digit(9, 2)];
    }

    // 0.7.78 (full LoreRim batch 3: a crash right after ▶ Play sample read "Actor Builder in the call stack: no"): local
    // time stamps "YYYY-MM-DD-HH-MM-SS", the form Crash Logger uses in "crash-<stamp>.log" and Actor Builder writes into
    // LastSample.txt, as seconds (days from the civil calendar; no time zone needed, both are local). -1 if malformed.
    inline long long StampSeconds(std::string_view s)
    {
        if (s.size() < 19) { return -1; }
        const auto num = [&](std::size_t at, std::size_t n) {
            long long v = 0;
            for (std::size_t i = at; i < at + n; ++i) { if (s[i] < '0' || s[i] > '9') { return -1LL; } v = v * 10 + (s[i] - '0'); }
            return v;
        };
        for (const std::size_t at : {4u, 7u, 10u, 13u, 16u}) { if (s[at] != '-') { return -1; } }
        const auto y = num(0, 4), m = num(5, 2), d = num(8, 2), h = num(11, 2), mi = num(14, 2), se = num(17, 2);
        if (y < 1970 || m < 1 || m > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 || se < 0 || se > 60) { return -1; }
        const long long yy = y - (m <= 2 ? 1 : 0), era = yy / 400, yoe = yy - era * 400;
        const long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1, doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return ((era * 146097 + doe) * 24 + h) * 3600 + mi * 60 + se;
    }

    // The summary line for a crash file when a voice sample was played shortly before it ("" otherwise).
    // `lastSample` is LastSample.txt: "<stamp>|<voice>".
    inline std::string SampleBeforeCrash(std::string_view crashFile, std::string_view lastSample, long long window = 120)
    {
        if (!CrashFileName(crashFile) || crashFile.size() < 6 + 19) { return {}; }
        const auto crash = StampSeconds(crashFile.substr(6, 19)), played = StampSeconds(lastSample.substr(0, std::min<std::size_t>(lastSample.size(), 19)));
        if (crash < 0 || played < 0 || crash < played || crash - played > window) { return {}; }
        std::string voice;
        if (const auto bar = lastSample.find('|'); bar != std::string_view::npos) {
            for (const char c : lastSample.substr(bar + 1, 64)) { if (c == '\r' || c == '\n') { break; } if (static_cast<unsigned char>(c) >= 32) { voice += c; } }
        }
        return "A voice sample (Play sample" + (voice.empty() ? std::string() : ", voice " + voice) + ") was played " + std::to_string(crash - played) +
            " s before this crash.";
    }

    // SKSE's packed version (major << 24 | minor << 16 | build << 4) -> "2.2.6".
    inline std::string SkseVersionText(unsigned int packed)
    {
        if (!packed) { return {}; }
        return std::to_string(packed >> 24) + "." + std::to_string((packed >> 16) & 0xFF) + "." + std::to_string((packed >> 4) & 0xFFF);
    }

    inline std::string Notice(const CrashCheck& c, std::string_view file)
    {
        return std::string("A recent crash involved Actor Builder (") + (c.inStack.empty() ? "one of its NPCs or forms" : "its code") +
            " is named in " + std::string(file) + "). You can create a bug report in Settings (Help tab).";
    }
}
