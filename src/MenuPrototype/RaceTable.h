#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// 0.7.95 (vampires, docs/PLAN-VAMPIRISM-BUILD.md section 1): the ONE list of Actor Builder's races. The ten playable races
// and their ten Skyrim.esm vampire races; every place that used to keep its own race list reads this one. Lookups go by
// Skyrim.esm FormID, never by the IsBeastRace keyword (the vampire races carry it). Pure C++: native tests cover it.
namespace NPCB::RaceTable
{
    struct Row
    {
        std::string_view key;        // menu key of the normal race ("DarkElf")
        std::string_view vampireKey; // menu key of its vampire race ("DarkElfVampire")
        std::string_view label;      // in-game name ("Dark Elf"); the vampire race's label adds " vampire"
        std::uint32_t normal;        // Skyrim.esm FormID of the normal race
        std::uint32_t vampire;       // Skyrim.esm FormID of the vampire race
        bool beast;                  // Argonian / Khajiit head meshes (both races of the pair)
    };

    // Menu order: alphabetical by key, as the race window lists them; each vampire race goes right after its race.
    inline constexpr std::array<Row, 10> rows{{
        {"Argonian", "ArgonianVampire", "Argonian", 0x013740, 0x08883A, true},
        {"Breton", "BretonVampire", "Breton", 0x013741, 0x08883C, false},
        {"DarkElf", "DarkElfVampire", "Dark Elf", 0x013742, 0x08883D, false},
        {"HighElf", "HighElfVampire", "High Elf", 0x013743, 0x088840, false},
        {"Imperial", "ImperialVampire", "Imperial", 0x013744, 0x088844, false},
        {"Khajiit", "KhajiitVampire", "Khajiit", 0x013745, 0x088845, true},
        {"Nord", "NordVampire", "Nord", 0x013746, 0x088794, false},
        {"Orc", "OrcVampire", "Orc", 0x013747, 0x0A82B9, false},
        {"Redguard", "RedguardVampire", "Redguard", 0x013748, 0x088846, false},
        {"WoodElf", "WoodElfVampire", "Wood Elf", 0x013749, 0x088884, false},
    }};

    inline constexpr std::size_t kCount = rows.size() * 2; // 20 menu races

    // The row a Skyrim.esm race FormID belongs to (normal or vampire), or nullptr.
    inline constexpr const Row* RowOf(std::uint32_t id) noexcept
    {
        for (const auto& row : rows) { if (row.normal == id || row.vampire == id) { return &row; } }
        return nullptr;
    }
    // The row a menu key names (exact spelling, as the menu sends it), or nullptr; vampire = which race of the pair.
    inline constexpr const Row* RowOfKey(std::string_view key, bool& vampire) noexcept
    {
        for (const auto& row : rows) {
            if (row.key == key) { vampire = false; return &row; }
            if (row.vampireKey == key) { vampire = true; return &row; }
        }
        return nullptr;
    }

    inline constexpr bool IsMenuRace(std::uint32_t id) noexcept { return RowOf(id) != nullptr; }
    inline constexpr bool IsVampire(std::uint32_t id) noexcept { const auto* r = RowOf(id); return r && r->vampire == id; }
    inline constexpr bool IsBeast(std::uint32_t id) noexcept { const auto* r = RowOf(id); return r && r->beast; }
    // The normal race of a menu race (a normal race gives itself), or 0.
    inline constexpr std::uint32_t NormalOf(std::uint32_t id) noexcept { const auto* r = RowOf(id); return r ? r->normal : 0; }
    // The vampire race of a menu race (a vampire race gives itself), or 0.
    inline constexpr std::uint32_t VampireOf(std::uint32_t id) noexcept { const auto* r = RowOf(id); return r ? r->vampire : 0; }

    // Menu key of a race FormID ("" = not a menu race).
    inline std::string KeyOf(std::uint32_t id)
    {
        const auto* r = RowOf(id);
        return r ? std::string(r->vampire == id ? r->vampireKey : r->key) : std::string();
    }
    // Skyrim.esm FormID of a menu key, or 0.
    inline constexpr std::uint32_t RaceOf(std::string_view key) noexcept
    {
        bool vampire = false;
        const auto* r = RowOfKey(key, vampire);
        return r ? (vampire ? r->vampire : r->normal) : 0;
    }
    inline constexpr bool ValidKey(std::string_view key) noexcept { return RaceOf(key) != 0; }
    // 0.7.101: a human, elf or orc vampire race, where "Remove the vampire face" applies (not Khajiit / Argonian vampire).
    inline constexpr bool FaceOptional(std::uint32_t id) noexcept { return IsVampire(id) && !IsBeast(id); }
    inline constexpr bool FaceOptionalKey(std::string_view key) noexcept { return FaceOptional(RaceOf(key)); }

    // "Dark Elf vampire": the normal race's name (as the record spells it, or the table's) + " vampire" (lower case).
    inline std::string Label(std::uint32_t id, std::string_view gameName = {})
    {
        const auto* r = RowOf(id);
        if (!r) { return std::string(gameName); }
        const std::string name(gameName.empty() ? r->label : gameName);
        return r->vampire == id ? name + " vampire" : name;
    }

    // 1.0.1-test7 child Actors (route C): Actor Builder's four child races in NPCBuilder.esp (local FormIDs). Menu key =
    // people + "Child" ("NordChild"); the controller turns it into its child path (ChangeMenuSlotChildRace).
    inline constexpr std::array<std::pair<std::string_view, std::uint32_t>, 4> childRaces{{
        {"Nord", 0x1510}, {"Imperial", 0x1511}, {"Redguard", 0x1512}, {"Breton", 0x1513}}};
    // "NordChild" -> "Nord"; anything else -> "".
    inline constexpr std::string_view ChildPeople(std::string_view key) noexcept
    {
        for (const auto& [people, id] : childRaces) {
            if (key.size() == people.size() + 5 && key.substr(0, people.size()) == people && key.substr(people.size()) == "Child") { return people; }
        }
        return {};
    }
    // 1.1.0-test19 (item 134): how every text names one of Actor Builder's child races: "Nord Child" (the record itself is
    // named like the vanilla child race, just "Nord").
    inline std::string ChildLabel(std::string_view people) { return std::string(people) + " Child"; }
    inline constexpr bool ValidChildKey(std::string_view key) noexcept { return !ChildPeople(key).empty(); }

    // The 20 menu keys in menu order (each vampire right after its race).
    inline std::vector<std::string> Keys()
    {
        std::vector<std::string> keys;
        for (const auto& row : rows) { keys.emplace_back(row.key); keys.emplace_back(row.vampireKey); }
        return keys;
    }

    // ---- Vampiric Drain (user 2026-11-26: the NPC version that grows with level). Vanilla vampire NPCs carry the drain of
    // their template: EncVampire00..06 / DLC1EncVampire07 are levels 1, 6, 12, 20, 28, 38, 48, 60 with crVampireDrain00..07
    // (read from the vanilla test setup's records 2026-11-26). So an Actor gets the highest tier whose template level
    // its own level reaches. ----
    inline constexpr std::array<int, 8> kDrainLevels{1, 6, 12, 20, 28, 38, 48, 60};
    inline constexpr int DrainTier(int level) noexcept
    {
        int tier = 0;
        for (int i = 0; i < static_cast<int>(kDrainLevels.size()); ++i) { if (level >= kDrainLevels[static_cast<std::size_t>(i)]) { tier = i; } }
        return tier;
    }

    // ---- Vampire extras: what to add and remove (VampireExtras.cpp does it on the main thread). `owned` is every record
    // Actor Builder may put on an Actor as an extra (the fixed abilities, all eight drain tiers, Sun Affects NPC
    // Vampires' _SunDamageNPC, and its old _SunDamage that is only ever removed); `wanted` the ones this NPC should have now (empty on a normal race). ----
    struct Extra
    {
        std::uint32_t id = 0; // runtime FormID (0 = the record is not in this game)
        bool has = false;     // the NPC has it now (added to the reference)
    };
    struct ExtrasPlan
    {
        std::vector<std::uint32_t> add, remove;
        int skipped = 0; // wanted, but the game has no such record
    };
    inline ExtrasPlan PlanExtras(const std::vector<Extra>& owned, const std::vector<std::size_t>& wanted)
    {
        ExtrasPlan plan;
        for (std::size_t i = 0; i < owned.size(); ++i) {
            bool want = false;
            for (const auto w : wanted) { want = want || w == i; }
            const auto& e = owned[i];
            if (want && !e.id) { ++plan.skipped; continue; }
            if (want && !e.has) { plan.add.push_back(e.id); }
            if (!want && e.has && e.id) { plan.remove.push_back(e.id); }
        }
        return plan;
    }

    // 0.7.96: how much of a sun ability penalty the game left behind on one actor value (VampireExtras.cpp
    // CleanSunLeftover). actual = the value's permanent + temporary modifiers now; expected = what the actor's active
    // value effects add up to; reach = the most the sun abilities can take from it. The amount to give back: only a
    // shortfall of more than half a point, and never more than the sun could have taken; else 0.
    inline constexpr float SunLeftoverFix(float actual, float expected, float reach) noexcept
    {
        const float leftover = actual - expected;
        if (leftover >= -0.5F || leftover < -reach - 0.5F) { return 0.0F; }
        return -leftover;
    }

    // ---- Race overlay head parts (docs/PLAN-VAMPIRISM-BUILD.md section 3; user 2026-11-26: the normal head always, only
    // the eyes and the vampire mouth from the race's overlay). Head part types as the game numbers them (PNAM). ----
    inline constexpr int kMisc = 0, kFace = 1, kEyes = 2;
    struct Part
    {
        std::uint32_t id = 0;
        int type = -1;
    };
    struct Swap
    {
        Part from; // the NPC's own part (id 0: it had none of that type)
        Part to;   // the race overlay's part
    };
    // The swaps that give an NPC its race's overlay eyes and mouth: none when the race has no overlay list (a normal race).
    // The mouth (the race list's Misc part) is swapped only when the NPC has exactly one Misc part of its own (the head
    // part type is shared by other parts, so anything else is left alone). Already the same part: no swap.
    inline std::vector<Swap> OverlaySwaps(bool overlayRace, const std::vector<Part>& raceList, const std::vector<Part>& own)
    {
        std::vector<Swap> swaps;
        if (!overlayRace) { return swaps; }
        const auto ownOf = [&](int type, int& count) {
            Part found;
            count = 0;
            for (const auto& p : own) { if (p.type == type) { ++count; if (!found.id) { found = p; } } }
            return found;
        };
        for (const int type : {kEyes, kMisc}) {
            Part target;
            for (const auto& p : raceList) { if (p.type == type && p.id) { target = p; break; } }
            if (!target.id) { continue; }
            int count = 0;
            const auto mine = ownOf(type, count);
            if (type == kMisc && count != 1) { continue; }
            if (mine.id == target.id) { continue; }
            swaps.push_back({mine, target});
        }
        return swaps;
    }
}
