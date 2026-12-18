#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "RaceTable.h"

// 0.7.84 (S1, user 2026-11-23: "better design"): Actor Builder's own load-time look restore, in the DLL.
// The game keeps an Actor's race in the save but rebuilds its head from NPCBuilder.esp, so after a load (and
// after the NPC's 3D loads again) Actor Builder puts its saved RaceMenu look back. Until 0.7.83 that went DLL -> Papyrus
// bridge -> controller (about a dozen slow script checks, a busy wait behind Deploy) -> CharGen.LoadCharacter twice.
// Now the DLL reads the controller's saved assignments once per load (one bridge call), makes every decision here,
// and sends one CharGen.LoadCharacter call per NPC (a second one only if the face is still missing afterwards).
// The assignments stay in the controller's Papyrus arrays (no save change); the controller tells the DLL whenever it
// changes one (NPCBAppearance.NoteLookAssignment). Pure logic: native tests cover it.
namespace NPCB::LookRestore
{
    enum class Outcome {
        NotReady,       // Actor Builder not set up in this save / assignments not read yet
        NoAssignment,   // Actor Builder gave this NPC no look of its own
        Deferred,       // not loaded, dead or disabled: tried again when its 3D loads
        Applying,       // Actor Builder is changing this NPC's look right now (race change, Reset, Load NPC)
        RaceDiffers,    // another tool changed the race: respected
        KeptByOther,    // another tool changed the look after Actor Builder's (0.7.81): left alone
        OtherLook,      // 0.7.92 (S2, W1): a legacy look, but the NPC shows neither the plugin's new face nor no face
        FacePresent,    // later checks in the same session: a face is there, nothing overwritten
        SnapshotMissing,// the saved RaceMenu file is gone, or RaceMenu runs in external-heads mode
        Apply           // send CharGen.LoadCharacter
    };

    struct Inputs
    {
        bool ready = false;
        bool hasAssignment = false;
        bool loaded3D = false;
        bool deadOrDisabled = false;
        bool applying = false;
        bool raceMatches = false;
        bool lookFits = true;    // 1.1.0-test16: LookFits() below (a child's head only on a child race, and the other way round)
        bool keptByOther = false;
        bool hasFace = false;
        bool force = false;      // the first restore of this NPC after a load: a head existing does not prove the look
        bool presetExists = false;
        bool externalHeads = false;
        bool legacyLook = false;      // 0.7.92 (S2): the assignment is one of the 20 legacy looks (NPCB_Legacy_NN)
        bool showsPluginFace = false; // 0.7.92 (S2): the NPC shows NPCBuilder.esp's own (new) starting face right now
        bool tintMissing = false;     // 1.0.1-test10 (item 116): the built face has no tint texture (renders black)
        bool ownLook = false;         // 1.1.0-test30 (item 154): the NPC still has the look Actor Builder gave it this session
    };

    inline Outcome Decide(const Inputs& in) noexcept
    {
        if (!in.ready) { return Outcome::NotReady; }
        if (!in.hasAssignment) { return Outcome::NoAssignment; }
        if (!in.loaded3D || in.deadOrDisabled) { return Outcome::Deferred; }
        if (in.applying) { return Outcome::Applying; }
        if (!in.raceMatches || !in.lookFits) { return Outcome::RaceDiffers; }
        if (in.keptByOther) { return Outcome::KeptByOther; }
        // 0.7.92 (S2, user choice W1): in a save made before the Actors had their own starting faces, the adopted old
        // face is put back only while the NPC shows the plugin's new face (or no face). Any other face is another tool's
        // look (NPA, RaceMenu, a console command): saves older than 0.7.81 have no "changed by another tool" mark, and
        // re-applying would repeat the 0.7.80 NPA bug.
        // 1.0.1-test10 (item 116, user test9 A2, black faces on F9 and M1): once a base NPC is changed (a class, a race,
        // a look) the save keeps its head parts and sliders, so after a load it shows Actor Builder's own legacy look
        // again, but without its tint texture: a black face that W1 took for another tool's look. A face without a tint
        // is never a usable look (every tool's look carries one), so the legacy look is put back.
        if (in.legacyLook && in.force && in.hasFace && !in.showsPluginFace && !in.tintMissing) { return Outcome::OtherLook; }
        // 1.1.0-test30 (item 154, user test29: F9 and M1 black after "coc whiterun", fine before): the game builds a head
        // again when its cell loads, for a changed Actor without the tint texture. The check above (item 116) only covered
        // the first restore after a load. Actor Builder's own look is put back then too; another tool's look never is.
        if (in.hasFace && !in.force && !(in.tintMissing && in.ownLook)) { return Outcome::FacePresent; }
        if (!in.presetExists || in.externalHeads) { return Outcome::SnapshotMissing; }
        return Outcome::Apply;
    }

    // The same answers the controller's RestoreMenuSlotAppearance gave, so old and new logs read alike.
    inline const char* Message(Outcome outcome) noexcept
    {
        switch (outcome) {
        case Outcome::NotReady: return "No NPCB appearance snapshots in this save.";
        case Outcome::NoAssignment: return "No appearance assignment for slot.";
        case Outcome::Deferred: return "Appearance restoration deferred until actor loads.";
        case Outcome::Applying: return "Actor Builder is changing this look right now; nothing restored.";
        case Outcome::RaceDiffers: return "Race differs from assignment. External changes respected.";
        case Outcome::KeptByOther: return "Look changed by another tool after Actor Builder's. Actor Builder keeps that look.";
        case Outcome::OtherLook: return "Not Actor Builder's new starting face: another tool's look is kept.";
        case Outcome::FacePresent: return "Face already present. No appearance overwritten.";
        case Outcome::SnapshotMissing: return "Restoration snapshot unavailable. No actor reset.";
        case Outcome::Apply: return "Appearance restoration applied.";
        }
        return "";
    }

    // Outcomes that settle this NPC's load-time restore (no forced re-apply until the next load).
    inline bool Settles(Outcome outcome) noexcept
    {
        // 0.7.86: NotReady no longer settles: "not set up" must never stop later restores in the same session.
        return outcome == Outcome::NoAssignment || outcome == Outcome::RaceDiffers || outcome == Outcome::KeptByOther ||
            outcome == Outcome::OtherLook;
    }

    // 0.7.86 (bug in 0.7.84, user's save 2026-11-23): Papyrus keeps ONE spelling per word for the whole game (its string
    // table is case-insensitive), so the controller's "ready" came back as "Ready" and preset keys as e.g.
    // "NPCB_Start_HighElfmale". Every text the controller sends is compared without case.
    inline bool SameText(const std::string& a, const char* b) noexcept
    {
        std::size_t i = 0;
        for (; i < a.size() && b[i]; ++i) {
            auto x = a[i], y = b[i];
            if (x >= 'A' && x <= 'Z') { x = static_cast<char>(x - 'A' + 'a'); }
            if (y >= 'A' && y <= 'Z') { y = static_cast<char>(y - 'A' + 'a'); }
            if (x != y) { return false; }
        }
        return i == a.size() && !b[i];
    }

    // Load-time guard: when the answer says "not set up" but still lists Actor Builder looks, the DLL does not trust it
    // and lets the controller's own Papyrus restore decide (it reads the arrays itself). "No snapshots" is then never
    // concluded from an unclear answer.
    inline bool AskControllerInstead(const Inputs& in) noexcept { return !in.ready && in.hasAssignment; }

    // ---- The race starters shipped with Actor Builder (read-only presets NPCB_Start_...): 0.7.9 one per playable race and
    // sex (20), 1.1.0-test16 one per child race and sex (8). Papyrus may hand a key back in another letter case, so each
    // lookup compares without case and gives the canonical spelling ("" = not one of them). ----
    inline std::string AdultStarter(const std::string& key)
    {
        for (const auto& row : RaceTable::rows) {
            for (const char* sex : {"Male", "Female"}) {
                const auto known = "NPCB_Start_" + std::string(row.key) + sex;
                if (SameText(key, known.c_str())) { return known; }
            }
        }
        return {};
    }
    inline std::string ChildStarter(const std::string& key)
    {
        for (const auto& child : RaceTable::childRaces) {
            for (const char* sex : {"Male", "Female"}) {
                const auto known = "NPCB_Start_" + std::string(child.first) + "Child" + sex;
                if (SameText(key, known.c_str())) { return known; }
            }
        }
        return {};
    }
    inline std::string Starter(const std::string& key)
    {
        const auto adult = AdultStarter(key);
        return adult.empty() ? ChildStarter(key) : adult;
    }

    // ---- 1.1.0-test16, the rule for child Actors (user 2026-12-11): a child wears its race's child starter, its own adult
    // look stays stored untouched, and nothing that is worn while it is a child ever becomes that stored look. ----
    // May this look be put on an Actor on this kind of race?
    inline bool LookFits(bool childRace, const std::string& key) { return childRace == !ChildStarter(key).empty(); }

    // 0.7.92 (S2): the 20 local legacy looks, NPCB_Legacy_01 .. NPCB_Legacy_20 (slot 0..19): each Actor's face before
    // Actor Builder gave them their own starting faces, generated on the user's PC (mod "NPCB Local - Legacy Looks").
    inline std::string LegacyKey(int slot)
    {
        if (slot < 0 || slot >= 20) { return {}; }
        const int n = slot + 1;
        return std::string("NPCB_Legacy_") + static_cast<char>('0' + n / 10) + static_cast<char>('0' + n % 10);
    }
    // The slot a legacy key names (any letter case, as Papyrus may hand it back), or -1.
    inline int LegacySlot(const std::string& key) noexcept
    {
        for (int slot = 0; slot < 20; ++slot) { if (SameText(key, LegacyKey(slot).c_str())) { return slot; } }
        return -1;
    }

    // 0.7.92 (S2): the body skin tone a legacy look carries (its tintInfo's first "color", 0xAARRGGBB as RaceMenu writes
    // it). In saves made before S2 that is the old plugin's skin tone, which Actor Builder keeps for every look that has
    // none of its own (race changes with "Keep face", Reset with a captured face).
    inline bool LegacySkinTone(const std::string& jslot, std::uint32_t& argb) noexcept
    {
        argb = 0;
        const auto tint = jslot.find("\"tintInfo\"");
        if (tint == std::string::npos) { return false; }
        const auto color = jslot.find("\"color\"", tint);
        const auto close = jslot.find(']', tint);
        if (color == std::string::npos || (close != std::string::npos && close < color)) { return false; }
        auto i = jslot.find_first_not_of(" \t\r\n:", color + 7);
        if (i == std::string::npos || jslot[i] < '0' || jslot[i] > '9') { return false; }
        std::uint64_t value = 0;
        for (; i < jslot.size() && jslot[i] >= '0' && jslot[i] <= '9'; ++i) {
            value = value * 10 + static_cast<std::uint64_t>(jslot[i] - '0');
            if (value > 0xFFFFFFFFULL) { return false; }
        }
        argb = static_cast<std::uint32_t>(value);
        return true;
    }

    // What the controller's GetMenuLookAssignments returns: 42 strings. [0] "ready" or "", [1] "external" or "",
    // [2..21] the 20 preset keys ("" = none), [22..41] the 20 assigned races as Papyrus GetFormID() numbers
    // (signed decimal; a race from a plugin at load index 0x80+ comes back negative) or "".
    // 0.7.92 (controller 0.3.55): a 43rd string, "legacy" (this save started before S2 and its old faces were adopted) or
    // "missing" (it started before S2, but the legacy looks were missing, so the NPCs show their new faces) or "".
    struct Table
    {
        bool valid = false;
        bool ready = false;
        bool external = false;
        bool legacy = false;
        bool legacyMissing = false;
        std::array<std::string, 20> presets{};
        std::array<std::uint32_t, 20> races{};
        bool Has(int slot) const noexcept
        {
            return slot >= 0 && slot < 20 && !presets[static_cast<std::size_t>(slot)].empty() && races[static_cast<std::size_t>(slot)] != 0;
        }
        // The controller tells the DLL that one NPC's look assignment changed (NoteLookAssignment).
        // 1.1.0-test36 (item 166, AI test K7 on test35): "ready" is read once per load, so in the session in which Actor
        // Builder is set up it stayed false and no black face was repaired until the next load. The controller only
        // finishes giving a look once it is set up, so a finished look proves it.
        void Note(int slot, const std::string& key, std::uint32_t race, bool busy)
        {
            if (slot < 0 || slot >= 20) { return; }
            const auto i = static_cast<std::size_t>(slot);
            presets[i] = race ? key : std::string();
            races[i] = key.empty() ? 0 : race;
            if (!busy && Has(slot)) { ready = true; }
        }
    };

    inline bool ParseFormID(const std::string& text, std::uint32_t& value) noexcept
    {
        value = 0;
        if (text.empty()) { return true; }
        std::size_t i = 0;
        bool negative = false;
        if (text[0] == '-') { negative = true; i = 1; }
        if (i >= text.size() || text.size() - i > 10) { return false; }
        std::uint64_t number = 0;
        for (; i < text.size(); ++i) {
            if (text[i] < '0' || text[i] > '9') { return false; }
            number = number * 10 + static_cast<std::uint64_t>(text[i] - '0');
        }
        if (negative) {
            if (number > 0x80000000ULL) { return false; }
            value = static_cast<std::uint32_t>(0x100000000ULL - number);
            if (number == 0) { value = 0; }
        } else {
            if (number > 0xFFFFFFFFULL) { return false; }
            value = static_cast<std::uint32_t>(number);
        }
        return true;
    }

    inline Table Parse(const std::vector<std::string>& fields)
    {
        Table table;
        if (fields.size() != 42 && fields.size() != 43) { return table; } // 0.7.92: 42 from controllers before 0.3.55
        table.ready = SameText(fields[0], "ready");       // 0.7.86: "Ready" in the user's save
        table.external = SameText(fields[1], "external");
        for (std::size_t i = 0; i < 20; ++i) {
            table.presets[i] = fields[2 + i];
            if (!ParseFormID(fields[22 + i], table.races[i])) { return Table{}; }
        }
        if (fields.size() == 43) {
            table.legacy = SameText(fields[42], "legacy");
            table.legacyMissing = SameText(fields[42], "missing");
        }
        table.valid = true;
        return table;
    }

    // Beast races (own head meshes) never get the human skin-tone fix before the apply. 0.7.95: the beast vampire races
    // too (Khajiit 0x088845, Argonian 0x08883A), from the shared race table.
    inline bool IsBeastRaceID(std::uint32_t skyrimLocalID) noexcept { return RaceTable::IsBeast(skyrimLocalID); }

    // 0.7.97: every head part entry of a RaceMenu preset's "headParts" list, in order, as "Plugin.esp|0E7AEE" identifier
    // texts ("" for an entry without one). The entries' "type" field is NOT the head part type in presets RaceMenu saved
    // from an NPC (it is the position in the list: 0, 1, 2...; seen in Actor Builder's captures 2026-11-27), so callers
    // look each part up to learn its type.
    inline std::vector<std::string> PresetHeadPartIds(const std::string& jslot)
    {
        std::vector<std::string> found;
        const auto list = jslot.find("\"headParts\"");
        const auto open = list == std::string::npos ? std::string::npos : jslot.find('[', list);
        const auto close = open == std::string::npos ? std::string::npos : jslot.find(']', open);
        if (close == std::string::npos) { return found; }
        for (auto at = jslot.find('{', open); at != std::string::npos && at < close;) {
            const auto end = jslot.find('}', at);
            if (end == std::string::npos || end > close) { break; }
            const auto object = jslot.substr(at, end - at);
            const auto id = object.find("\"formIdentifier\"");
            std::string text;
            if (id != std::string::npos) {
                const auto q1 = object.find('"', object.find(':', id) + 1);
                const auto q2 = q1 == std::string::npos ? q1 : object.find('"', q1 + 1);
                if (q2 != std::string::npos) { text = object.substr(q1 + 1, q2 - q1 - 1); }
            }
            found.push_back(text);
            at = jslot.find('{', end);
        }
        return found;
    }
    // "Skyrim.esm|0E7AEE" -> plugin and local FormID; false when the text is not of that form.
    inline bool SplitFormIdentifier(const std::string& text, std::string& plugin, std::uint32_t& local)
    {
        const auto bar = text.find('|');
        if (bar == std::string::npos || bar == 0 || bar + 1 >= text.size() || text.size() - bar - 1 > 8) { return false; }
        std::uint32_t value = 0;
        for (std::size_t i = bar + 1; i < text.size(); ++i) {
            const char c = text[i];
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) { return false; }
            value = value * 16 + static_cast<std::uint32_t>(d);
        }
        plugin = text.substr(0, bar);
        local = value;
        return true;
    }

    // 1.1.0-test16: does a preset hold the game's child face, child mouth or child eyes? Children of every people share these
    // three records (Skyrim.esm MaleHeadChild, ChildMouth, ChildEyes); no adult look carries one.
    inline bool HoldsChildHead(const std::string& jslot)
    {
        for (const auto& id : PresetHeadPartIds(jslot)) {
            std::string plugin;
            std::uint32_t local = 0;
            if (SplitFormIdentifier(id, plugin, local) && SameText(plugin, "Skyrim.esm") &&
                (local == 0x051401 || local == 0x0511CA || local == 0x0511CB)) { return true; }
        }
        return false;
    }
    // May this face snapshot become an Actor's own stored look? Never while the Actor is on a child race, and never a child's
    // head (an adult whose own look could not be loaded back would otherwise get the child's head for good).
    inline bool MayKeepLook(bool childRace, const std::string& jslot) { return !childRace && !HoldsChildHead(jslot); }

    // 1.1.0-test19 (item 133): Actor Builder's own copies of the vanilla child hair and hairline records (NPCBuilder.esp
    // 001520-00152A). Other mods (RS Children Overhaul) change the vanilla ones to hair for their own child head. A child in
    // an older save still has the vanilla records on it: they are swapped for the copies. Skyrim.esm local FormID -> NPCBuilder.esp
    // local FormID, 0 = not one of them.
    inline constexpr std::uint32_t OwnChildHair(std::uint32_t skyrimLocalID) noexcept
    {
        constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 11> copies{{
            {0x01C22E, 0x1520}, {0x01C290, 0x1521}, {0x01C298, 0x1522}, {0x01C4CC, 0x1523}, {0x01C558, 0x1524}, {0x01C559, 0x1525},
            {0x01C231, 0x1526}, {0x01C252, 0x1527}, {0x01C3E2, 0x1528}, {0x01C52C, 0x1529}, {0x01C52D, 0x152A}}};
        for (const auto& [vanilla, own] : copies) { if (vanilla == skyrimLocalID) { return own; } }
        return 0;
    }

    // 0.7.97: rewrite head part entry number `index` (0-based, list order) to another part: decimal runtime FormID and
    // "Plugin|LOCAL" identifier. Unchanged text if there is no such entry.
    inline std::string WithHeadPartAt(const std::string& jslot, std::size_t index, std::uint32_t formID, const std::string& identifier)
    {
        std::string out = jslot;
        const auto list = out.find("\"headParts\"");
        const auto open = list == std::string::npos ? std::string::npos : out.find('[', list);
        if (open == std::string::npos) { return jslot; }
        std::size_t n = 0;
        for (auto at = out.find('{', open);; ++n) {
            const auto close = out.find(']', open);
            if (at == std::string::npos || close == std::string::npos || at > close) { break; }
            const auto end = out.find('}', at);
            if (end == std::string::npos || end > close) { break; }
            if (n != index) { at = out.find('{', end); continue; }
            std::string object = out.substr(at, end - at);
            const auto setValue = [&](const char* name, const std::string& value, bool quoted) {
                const auto key = object.find(name);
                if (key == std::string::npos) { return; }
                const auto colon = object.find(':', key);
                if (colon == std::string::npos) { return; }
                const auto from = object.find_first_not_of(" \t\r\n", colon + 1);
                if (from == std::string::npos) { return; }
                std::size_t to = from;
                if (object[from] == '"') { to = object.find('"', from + 1); if (to == std::string::npos) { return; } ++to; }
                else { while (to < object.size() && object[to] >= '0' && object[to] <= '9') { ++to; } }
                object.replace(from, to - from, quoted ? "\"" + value + "\"" : value);
            };
            setValue("\"formId\"", std::to_string(formID), false);
            setValue("\"formIdentifier\"", identifier, true);
            out.replace(at, end - at, object);
            break;
        }
        return out;
    }
    // 0.7.97, again in 0.7.101 (Remove the vampire face): the preset's own head texture set (the NPC's "Head texture",
    // FTST), as RaceMenu's SaveCharacterPreset stores it in "actor": {"headTexture": "Plugin|LOCAL"}. "" = none.
    // RaceMenu's LoadCharacter ignores the field (KB); Actor Builder only drops a race default from face snapshots.
    inline std::string HeadTextureOf(const std::string& jslot)
    {
        const auto actor = jslot.find("\"actor\"");
        const auto open = actor == std::string::npos ? std::string::npos : jslot.find('{', actor);
        const auto close = open == std::string::npos ? std::string::npos : jslot.find('}', open);
        const auto key = close == std::string::npos ? std::string::npos : jslot.find("\"headTexture\"", open);
        if (key == std::string::npos || key > close) { return {}; }
        const auto q1 = jslot.find('"', jslot.find(':', key) + 1);
        const auto q2 = q1 == std::string::npos ? q1 : jslot.find('"', q1 + 1);
        return q2 == std::string::npos || q2 > close ? std::string() : jslot.substr(q1 + 1, q2 - q1 - 1);
    }
    // Set ("" = remove) the preset's head texture set. Unchanged text without an "actor" object.
    inline std::string WithHeadTexture(const std::string& jslot, const std::string& identifier)
    {
        const auto actor = jslot.find("\"actor\"");
        const auto open = actor == std::string::npos ? std::string::npos : jslot.find('{', actor);
        const auto close = open == std::string::npos ? std::string::npos : jslot.find('}', open);
        if (close == std::string::npos) { return jslot; }
        std::string out = jslot;
        const auto key = out.find("\"headTexture\"", open);
        if (key != std::string::npos && key < close) {
            const auto q1 = out.find('"', out.find(':', key) + 1);
            const auto q2 = q1 == std::string::npos ? q1 : out.find('"', q1 + 1);
            if (q2 == std::string::npos || q2 > close) { return jslot; }
            if (!identifier.empty()) { return out.replace(q1 + 1, q2 - q1 - 1, identifier); }
            auto stop = q2 + 1;
            const auto comma = out.find_first_not_of(" \t\r\n", stop);
            if (comma != std::string::npos && out[comma] == ',') { stop = comma + 1; while (stop < out.size() && out[stop] == ' ') { ++stop; } }
            else {
                // the last member: take the comma before it away instead
                auto back = key;
                while (back > open + 1 && (out[back - 1] == ' ' || out[back - 1] == '\t' || out[back - 1] == '\r' || out[back - 1] == '\n')) { --back; }
                if (back > open + 1 && out[back - 1] == ',') { return out.erase(back - 1, stop - (back - 1)); }
            }
            auto from = key;
            return out.erase(from, stop - from);
        }
        if (identifier.empty()) { return jslot; }
        const bool empty = out.find_first_not_of(" \t\r\n", open + 1) == close;
        return out.insert(open + 1, "\"headTexture\": \"" + identifier + "\"" + (empty ? "" : ", "));
    }

    // 0.7.100 (FEATURE-ROADMAP "Keep current face loses hair colour", 0.7.99 test step 6): a preset's hair colour, as
    // RaceMenu stores it in "actor": {"hairColor": 0xRRGGBB as decimal}. false when there is none.
    inline bool HairColorOf(const std::string& jslot, std::uint32_t& rgb) noexcept
    {
        rgb = 0;
        const auto actor = jslot.find("\"actor\"");
        const auto open = actor == std::string::npos ? std::string::npos : jslot.find('{', actor);
        const auto close = open == std::string::npos ? std::string::npos : jslot.find('}', open);
        const auto key = close == std::string::npos ? std::string::npos : jslot.find("\"hairColor\"", open);
        if (key == std::string::npos || key > close) { return false; }
        auto i = jslot.find_first_not_of(" \t\r\n:", key + 11);
        if (i == std::string::npos || i > close || jslot[i] < '0' || jslot[i] > '9') { return false; }
        std::uint64_t value = 0;
        for (; i < close && jslot[i] >= '0' && jslot[i] <= '9'; ++i) {
            value = value * 10 + static_cast<std::uint64_t>(jslot[i] - '0');
            if (value > 0xFFFFFFFFULL) { return false; }
        }
        rgb = static_cast<std::uint32_t>(value);
        return true;
    }
    // The preset with that hair colour (only an existing "hairColor" is replaced; text without one is unchanged).
    inline std::string WithHairColor(const std::string& jslot, std::uint32_t rgb)
    {
        std::uint32_t old = 0;
        if (!HairColorOf(jslot, old)) { return jslot; }
        const auto key = jslot.find("\"hairColor\"", jslot.find("\"actor\""));
        const auto from = jslot.find_first_not_of(" \t\r\n:", key + 11);
        auto to = from;
        while (to < jslot.size() && jslot[to] >= '0' && jslot[to] <= '9') { ++to; }
        return jslot.substr(0, from) + std::to_string(rgb) + jslot.substr(to);
    }
    // 0.7.117 (test 0815, NPC 20 brown -> black): RaceMenu's SaveCharacterPreset leaves "hairColor" out when the NPC
    // record has no hair colour (an Actor that began as an Argonian). This sets it, adding it to "actor" when it is
    // missing; text without an "actor" object is unchanged.
    inline std::string WithHairColorAdded(const std::string& jslot, std::uint32_t rgb)
    {
        std::uint32_t old = 0;
        if (HairColorOf(jslot, old)) { return WithHairColor(jslot, rgb); }
        const auto actor = jslot.find("\"actor\"");
        const auto open = actor == std::string::npos ? std::string::npos : jslot.find('{', actor);
        const auto close = open == std::string::npos ? std::string::npos : jslot.find('}', open);
        if (close == std::string::npos) { return jslot; }
        const bool empty = jslot.find_first_not_of(" \t\r\n", open + 1) == close;
        std::string out = jslot;
        return out.insert(open + 1, "\"hairColor\": " + std::to_string(rgb) + (empty ? "" : ", "));
    }

    // The immutable preset key of "this look with these race parts": NPCB_A + 32 lower-case hex, the same for the same
    // look and parts in every session (so a load finds the file it made before).
    inline std::string DerivedKey(const std::string& sourceKey, const std::vector<std::uint32_t>& parts)
    {
        std::string text = sourceKey;
        for (char& c : text) { if (c >= 'A' && c <= 'Z') { c = static_cast<char>(c - 'A' + 'a'); } }
        for (const auto id : parts) { text += '|' + std::to_string(id); }
        const auto fnv = [&](std::uint64_t h) {
            for (const unsigned char c : text) { h = (h ^ c) * 1099511628211ULL; }
            return h;
        };
        const std::uint64_t a = fnv(14695981039346656037ULL), b = fnv(0x9E3779B97F4A7C15ULL);
        static constexpr char hex[] = "0123456789abcdef";
        std::string key = "NPCB_A";
        for (const auto h : {a, b}) { for (int shift = 60; shift >= 0; shift -= 4) { key += hex[(h >> shift) & 0xF]; } }
        return key;
    }

    // 0.7.95 keep-face skin fix (docs/PLAN-VAMPIRISM-BUILD.md section 4): RaceMenu's SaveCharacterPreset writes
    // "tintInfo": null for an NPC, so a face kept through a race change came back with the slot's original skin tone.
    // The capture now carries the NPC's current body tone, in the format RaceMenu writes it (0xAARRGGBB as decimal,
    // index 1, the SkinTone mask). A preset that already has a tintInfo array is returned unchanged; so is text without
    // a "tintInfo": null.
    inline std::string WithSkinTone(const std::string& jslot, std::uint32_t argb)
    {
        const auto at = jslot.find("\"tintInfo\"");
        if (at == std::string::npos) { return jslot; }
        const auto value = jslot.find_first_not_of(" \t\r\n:", at + 10);
        if (value == std::string::npos || jslot.compare(value, 4, "null") != 0) { return jslot; }
        if (value + 4 < jslot.size() && jslot.find_first_of(" \t\r\n,}", value + 4) != value + 4) { return jslot; } // "null" itself, not "nullish"
        const std::string tint = "[{\"color\": " + std::to_string(argb) +
            ", \"index\": 1, \"texture\": \"Actors\\\\Character\\\\Character Assets\\\\TintMasks\\\\SkinTone.dds\"}]";
        return jslot.substr(0, value) + tint + jslot.substr(value + 4);
    }
}
