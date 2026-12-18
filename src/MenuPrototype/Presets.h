#pragma once
#include "ActorLabel.h"
#include "PrismaProtocol.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// 0.7.41 NPC presets (user design 2026-11-09, docs/PLAN-080-NPC-PRESETS.md): a whole NPC setup saved as files under
// Data/SKSE/Plugins/NPCB/Presets/<id>/ (preset.txt + face.jslot + face.dds), shared by every save and character.
// This header is pure standard C++ (names, folder ids, the text format, the menu JSON) so the native tests cover it;
// the game side is Presets.cpp.
namespace NPCB::Presets
{
    struct SpellRef
    {
        std::string plugin;
        std::uint32_t local = 0;
        std::string name;
    };

    struct Preset
    {
        std::string id;      // folder name (not stored in the file)
        std::string name;    // "Save as" name the player typed
        std::string npcName; // in-game name at save time
        std::string sex;     // "Male" / "Female"
        std::string race;    // menu race key: Nord, DarkElf, Argonian, ...
        std::string voice, cls, style; // menu keys ("Original" = the plugin's)
        std::string face;    // "file" (face.jslot + face.dds in the folder), "starter" (the race's starter face) or
                             // 0.7.43 "none" (Copy NPC: no face; Load keeps the face when the race matches, else starter)
        std::string saved;   // "2026-11-09 19:30"
        // 0.7.43: where it came from: "NPCB|<slot 0-19>" (Save NPC) or "Captured|<plugin>|<local id hex>|<name>"
        // (Copy NPC; plugin empty for a spawned NPC). Empty in 0.7.41-0.7.42 presets.
        std::string source;
        int protection = 1;  // 1 essential, 2 protected, 3 mortal
        int aggression = 1, confidence = 3, morality = 0, assistance = 2;
        bool follower = false, marriage = false;
        int rank = 0;
        std::vector<SpellRef> spells;
        // 0.7.101: Remove the vampire face, "game" / "removed"; written only for a human, elf or orc vampire race. Missing
        // (older presets) = the game's vampire face.
        std::string vampireFace;
    };

    // The "Save as" name: 1-64 bytes, no control characters, not blank (same rule as NPC names).
    inline bool ValidName(const std::string& name)
    {
        if (name.empty() || name.size() > 64) { return false; }
        bool visible = false;
        for (unsigned char c : name) {
            if (c < 32 || c == 127) { return false; }
            visible = visible || c != ' ';
        }
        return visible;
    }

    // Folder id for a name: letters, digits, space, '-', '_' and '.' kept, anything else (incl. non-ASCII) '_';
    // no leading/trailing spaces or dots; Windows device names get a leading '_'. Two names with the same id are
    // the same preset (Save asks before replacing it).
    inline std::string IdFor(const std::string& name)
    {
        std::string id;
        for (unsigned char c : name) {
            id += (std::isalnum(c) && c < 128) || c == ' ' || c == '-' || c == '_' || c == '.' ? static_cast<char>(c) : '_';
        }
        while (!id.empty() && (id.front() == ' ' || id.front() == '.')) { id.erase(id.begin()); }
        while (!id.empty() && (id.back() == ' ' || id.back() == '.')) { id.pop_back(); }
        if (id.empty()) { id = "preset"; }
        std::string upper = id.substr(0, id.find('.'));
        std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        for (const char* reserved : {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
                 "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"}) {
            if (upper == reserved) { id = "_" + id; break; }
        }
        return id;
    }

    inline bool ValidUtf8(const std::string& text)
    {
        for (std::size_t i = 0; i < text.size();) {
            const auto c = static_cast<unsigned char>(text[i]);
            const std::size_t more = c < 0x80 ? 0 : c >= 0xC2 && c <= 0xDF ? 1 : c >= 0xE0 && c <= 0xEF ? 2 : c >= 0xF0 && c <= 0xF4 ? 3 : 9;
            if (more == 9 || text.size() - i <= more) { return false; }
            for (std::size_t k = 1; k <= more; ++k) {
                if ((static_cast<unsigned char>(text[i + k]) & 0xC0) != 0x80) { return false; }
            }
            const auto next = more ? static_cast<unsigned char>(text[i + 1]) : 0;
            if ((c == 0xE0 && next < 0xA0) || (c == 0xED && next > 0x9F) || (c == 0xF0 && next < 0x90) || (c == 0xF4 && next > 0x8F)) { return false; }
            i += more + 1;
        }
        return true;
    }

    // A folder id the menu sent back: one plain folder name, never a path. 1.1.0-test30 (item 153): not only what IdFor
    // makes. A player may rename a folder or copy one in ("M\u00FCller", "Penny (2)"): the list shows it, so it must load too.
    inline bool ValidId(const std::string& id)
    {
        if (id.empty() || id.size() > 255 || id.front() == '.' || id.back() == ' ' || id.back() == '.' || !ValidUtf8(id)) { return false; }
        return std::none_of(id.begin(), id.end(), [](unsigned char c) {
            return c < 32 || c == 127 || std::string_view("\\/:*?\"<>|").find(static_cast<char>(c)) != std::string_view::npos;
        });
    }

    inline bool SameId(const std::string& a, const std::string& b)
    {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
            return std::tolower(x) == std::tolower(y);
        });
    }

    namespace Detail
    {
        inline std::string Line(const std::string& key, const std::string& value) { return key + "=" + value + "\n"; }
        inline bool ToInt(const std::string& text, int& out, int low, int high)
        {
            if (text.empty() || text.size() > 4) { return false; }
            int value = 0, start = text[0] == '-' ? 1 : 0;
            if (start == 1 && text.size() == 1) { return false; }
            for (std::size_t i = start; i < text.size(); ++i) {
                if (text[i] < '0' || text[i] > '9') { return false; }
                value = value * 10 + (text[i] - '0');
            }
            value = start ? -value : value;
            if (value < low || value > high) { return false; }
            out = value;
            return true;
        }
        inline bool Clean(const std::string& value) // one line, no control characters
        {
            return std::none_of(value.begin(), value.end(), [](unsigned char c) { return c < 32 || c == 127; });
        }
    }

    // preset.txt: "key=value" lines, UTF-8; spells as "spell=<plugin>|<local id hex>|<name>".
    inline std::string Serialize(const Preset& p)
    {
        using Detail::Line;
        std::string text = Line("npcb-preset", "1") + Line("name", p.name) + Line("npcName", p.npcName) + Line("sex", p.sex) +
            Line("race", p.race) + Line("voice", p.voice) + Line("class", p.cls) + Line("style", p.style) + Line("face", p.face) +
            Line("saved", p.saved) + Line("protection", std::to_string(p.protection)) +
            Line("personality", std::to_string(p.aggression) + "," + std::to_string(p.confidence) + "," + std::to_string(p.morality) + "," + std::to_string(p.assistance)) +
            Line("follower", p.follower ? "1" : "0") + Line("marriage", p.marriage ? "1" : "0") + Line("rank", std::to_string(p.rank));
        if (!p.source.empty()) { text += Line("source", p.source); }
        if (!p.vampireFace.empty()) { text += Line("vampireFace", p.vampireFace); }
        for (const auto& s : p.spells) {
            char hex[16]{};
            std::snprintf(hex, sizeof hex, "%06X", s.local);
            text += Line("spell", s.plugin + "|" + hex + "|" + s.name);
        }
        return text;
    }

    inline std::optional<Preset> Parse(const std::string& text)
    {
        Preset p;
        bool version = false, sex = false, race = false, face = false;
        std::size_t start = 0;
        while (start < text.size()) {
            auto end = text.find('\n', start);
            if (end == std::string::npos) { end = text.size(); }
            std::string line = text.substr(start, end - start);
            start = end + 1;
            if (!line.empty() && line.back() == '\r') { line.pop_back(); }
            const auto eq = line.find('=');
            if (line.empty() || eq == std::string::npos) { continue; }
            const auto key = line.substr(0, eq), value = line.substr(eq + 1);
            if (!Detail::Clean(value)) { return std::nullopt; }
            if (key == "npcb-preset") { version = value == "1"; }
            else if (key == "name") { p.name = value; }
            else if (key == "npcName") { p.npcName = value; }
            else if (key == "sex") { sex = value == "Male" || value == "Female"; p.sex = value; }
            else if (key == "race") { race = !value.empty(); p.race = value; }
            else if (key == "voice") { p.voice = value; }
            else if (key == "class") { p.cls = value; }
            else if (key == "style") { p.style = value; }
            else if (key == "face") { face = value == "file" || value == "starter" || value == "none"; p.face = value; }
            else if (key == "source") { p.source = value; }
            else if (key == "vampireFace") { p.vampireFace = value == "removed" ? "removed" : "game"; }
            else if (key == "saved") { p.saved = value; }
            else if (key == "protection") { if (!Detail::ToInt(value, p.protection, 1, 3)) { return std::nullopt; } }
            else if (key == "personality") {
                int v[4]{};
                std::size_t from = 0;
                const int high[4]{3, 4, 3, 2};
                for (int i = 0; i < 4; ++i) {
                    const auto comma = value.find(',', from);
                    const auto part = value.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                    if (!Detail::ToInt(part, v[i], 0, high[i]) || (i < 3) == (comma == std::string::npos)) { return std::nullopt; }
                    from = comma + 1;
                }
                p.aggression = v[0]; p.confidence = v[1]; p.morality = v[2]; p.assistance = v[3];
            }
            else if (key == "follower") { p.follower = value == "1"; }
            else if (key == "marriage") { p.marriage = value == "1"; }
            else if (key == "rank") { if (!Detail::ToInt(value, p.rank, -4, 4)) { return std::nullopt; } }
            else if (key == "spell") {
                const auto a = value.find('|'), b = a == std::string::npos ? a : value.find('|', a + 1);
                if (a == std::string::npos || b == std::string::npos || a == 0) { continue; }
                SpellRef s{value.substr(0, a), 0, value.substr(b + 1)};
                try { s.local = static_cast<std::uint32_t>(std::stoul(value.substr(a + 1, b - a - 1), nullptr, 16)); } catch (...) { continue; }
                if (s.local == 0 || s.local > 0xFFFFFF) { continue; }
                p.spells.push_back(std::move(s));
            }
        }
        if (!version || !sex || !race || !face || !ValidName(p.name)) { return std::nullopt; }
        return p;
    }

    // 0.7.43 Load page "Source" column: "Actor 6", "Captured: Delphine, Skyrim.esm", "Captured: Bandit (spawned)",
    // or "Saved NPC" for presets saved before the source was recorded.
    inline std::string SourceLabel(const std::string& source)
    {
        std::vector<std::string> part;
        std::size_t from = 0;
        while (part.size() < 3) {
            const auto bar = source.find('|', from);
            if (bar == std::string::npos) { break; }
            part.push_back(source.substr(from, bar - from));
            from = bar + 1;
        }
        part.push_back(source.substr(from));
        if (part.size() == 2 && part[0] == "NPCB") {
            int slot = -1;
            if (Detail::ToInt(part[1], slot, 0, 19)) { return ActorLabel(slot); }
        }
        if (part.size() == 4 && part[0] == "Captured") {
            const auto& who = part[3].empty() ? std::string("NPC") : part[3];
            return "Captured: " + who + (part[1].empty() ? std::string(" (spawned)") : ", " + part[1]);
        }
        return "Saved NPC";
    }

    // Menu list: {"presets":[{"id":..,"name":..,"npcName":..,"sex":..,"race":..,"voice":..,"class":..,"style":..,
    // "saved":..,"spells":n,"face":..,"source":..},...]} sorted by name (case-insensitive).
    inline std::string ListJson(std::vector<Preset> presets)
    {
        std::sort(presets.begin(), presets.end(), [](const Preset& a, const Preset& b) {
            return std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(),
                [](unsigned char x, unsigned char y) { return std::tolower(x) < std::tolower(y); });
        });
        using Prisma::Protocol::Quote;
        std::string json = "{\"presets\":[";
        bool first = true;
        for (const auto& p : presets) {
            if (!first) { json += ','; }
            first = false;
            json += "{\"id\":" + Quote(p.id) + ",\"name\":" + Quote(p.name) + ",\"npcName\":" + Quote(p.npcName) +
                ",\"sex\":" + Quote(p.sex) + ",\"race\":" + Quote(p.race) + ",\"voice\":" + Quote(p.voice) +
                ",\"class\":" + Quote(p.cls) + ",\"style\":" + Quote(p.style) + ",\"saved\":" + Quote(p.saved) +
                ",\"face\":" + Quote(p.face) + ",\"source\":" + Quote(SourceLabel(p.source)) + ",\"spells\":" + std::to_string(p.spells.size()) + '}';
        }
        return json + "]}";
    }
}
