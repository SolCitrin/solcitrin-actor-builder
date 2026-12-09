#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include "ExtraKey.h"

// 0.7.15: combat classes the menu may assign, and the auto-calc stat formula applied to
// the NPC reference (docs/PLAN-079-LEVEL-CLASS.md). A base-form class change recalculates
// nothing in game (DevBench test 2026-11-07), so NPCB computes the values itself.
// Weights are copied from Skyrim.esm CLAS DATA (tools/test_class_catalog.py checks them).
// Skill order = CLAS DATA order: OneHanded, TwoHanded, Archery, Block, Smithing, HeavyArmor,
// LightArmor, Pickpocket, Lockpicking, Sneak, Alchemy, Speech, Alteration, Conjuration,
// Destruction, Illusion, Restoration, Enchanting. Attributes: health, magicka, stamina.
// Keep in sync with CLASSES in src/PrismaMenu/menu.js.
namespace NPCB::Classes
{
    struct Entry
    {
        std::string_view key;
        std::string_view editorID;
        std::uint32_t formID; // Skyrim.esm
        std::array<std::uint8_t, 18> skills;
        std::array<std::uint8_t, 3> attributes;
    };

    inline constexpr std::array<Entry, 19> catalog{{
        {"Barbarian", "CombatBarbarian", 0x01CE16, {1, 3, 2, 2, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {4, 0, 2}},
        {"Warrior", "CombatWarrior1H", 0x013176, {3, 1, 2, 2, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {4, 0, 2}},
        {"Warrior2H", "CombatWarrior2H", 0x01CE15, {1, 3, 2, 2, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {4, 0, 2}},
        {"Ranger", "CombatRanger", 0x013181, {2, 0, 3, 2, 0, 0, 3, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 3}},
        {"Scout", "CombatScout", 0x01317D, {0, 0, 3, 0, 0, 0, 2, 0, 0, 3, 0, 0, 1, 0, 0, 0, 2, 0}, {2, 2, 2}},
        {"Rogue", "CombatRogue", 0x013180, {3, 0, 1, 2, 0, 0, 2, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 3}},
        {"Thief", "CombatThief", 0x01317E, {2, 0, 2, 1, 0, 0, 3, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0}, {2, 0, 4}},
        {"Assassin", "CombatAssassin", 0x01317F, {3, 0, 2, 0, 0, 0, 2, 0, 0, 3, 0, 0, 1, 0, 0, 0, 0, 0}, {2, 1, 3}},
        {"Monk", "CombatMonk", 0x013182, {2, 0, 2, 0, 0, 0, 1, 0, 0, 2, 0, 0, 2, 0, 0, 0, 2, 0}, {2, 2, 2}},
        {"Nightingale", "CombatNightingale", 0x0FB0DA, {3, 0, 3, 0, 0, 0, 1, 0, 0, 2, 0, 0, 0, 0, 2, 0, 0, 0}, {4, 0, 2}},
        {"Spellsword", "CombatSpellsword", 0x013177, {3, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 2, 0}, {2, 2, 2}},
        {"Witchblade", "CombatWitchblade", 0x013178, {3, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 2, 1, 0}, {3, 3, 0}},
        {"Nightblade", "CombatNightblade", 0x01317C, {2, 0, 0, 0, 0, 0, 1, 0, 0, 3, 0, 0, 2, 0, 3, 0, 0, 0}, {2, 2, 2}},
        {"Sorcerer", "CombatSorcerer", 0x013179, {2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 3, 3, 1, 0}, {2, 3, 1}},
        {"Mystic", "CombatMystic", 0x01317B, {0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 3, 2, 0, 3, 1, 0}, {2, 3, 1}},
        {"DestructionMage", "CombatMageDestruction", 0x01E7D0, {0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 0, 2, 1, 3, 0, 3, 0}, {2, 4, 0}},
        {"ElementalMage", "CombatMageElemental", 0x01317A, {0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 2, 2, 3, 0, 3, 0}, {2, 4, 0}},
        {"Conjurer", "CombatMageConjurer", 0x01CE14, {0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 2, 3, 2, 0, 3, 0}, {2, 4, 0}},
        {"Necromancer", "CombatMageNecro", 0x0C969F, {2, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 2, 3, 0, 0, 3, 0}, {2, 4, 0}},
    }};

    // "Original" = the class NPCBuilder.esp gave this NPC (recorded at data load).
    inline constexpr std::string_view original = "Original";

    inline const Entry* Find(std::string_view key)
    {
        for (const auto& entry : catalog) {
            if (entry.key == key) { return &entry; }
        }
        return nullptr;
    }
    // 0.7.68: or a load-order record key (ExtraKey.h); the DLL checks the record exists when it resolves the key.
    inline bool Valid(std::string_view key) { return key == original || Find(key) != nullptr || ExtraKey::Valid(key); }

    // Thanks to Alex Beals for his write-up explaining how Skyrim calculates NPC skills and stats from their class (no code of his was used). Rewritten for 1.0.0 from the write-up's prose and Skyrim.esm data.
    // Spreads perLevel * levels points over the entries by weight (mirror: tools/test_class_catalog.py distribute):
    // 1. Bulk share: each entry gets floor(points / total weight) * its weight.
    // 2. Excess: everything above the cap is pooled. While floor(pool / (entryCount - entries at the cap)) > 0,
    //    one pass over the uncapped weighted entries (CLAS order) gives each up to that many points.
    // 3. Remainder (bulk leftover + pool leftover): rounds over the entries, highest weight first, ties in reverse
    //    index order (the write-up's ERIDCASASLPLHSBATO); one point per entry per round, at most its weight in
    //    total, capped entries skipped. Points that cannot be placed are lost.
    // Not in the write-up; found from Skyrim.esm data: the capped count is redone before every pass, a gift stops
    // at the cap, a pass that places nothing ends step 2, and attributes use the same reverse tie order.
    template <std::size_t N>
    inline void Distribute(std::array<int, N>& values, const std::array<int, N>& weights, int levels, int perLevel,
        int cap, int entryCount)
    {
        int total = 0;
        for (const int w : weights) { total += w; }
        const int points = perLevel * levels;
        if (total <= 0 || points <= 0) { return; }

        const int share = points / total;
        for (std::size_t i = 0; i < N; ++i) { values[i] += share * weights[i]; }
        int left = points - share * total;

        int pool = 0;
        for (auto& v : values) {
            if (v > cap) { pool += v - cap; v = cap; }
        }
        for (;;) {
            int capped = 0;
            for (const int v : values) { capped += v >= cap ? 1 : 0; }
            const int each = entryCount > capped ? pool / (entryCount - capped) : 0;
            if (each <= 0) { break; }
            const int before = pool;
            for (std::size_t i = 0; i < N; ++i) {
                if (weights[i] != 0 && values[i] < cap) {
                    const int give = (std::min)({each, cap - values[i], pool});
                    values[i] += give;
                    pool -= give;
                }
            }
            if (pool == before) { break; }
        }
        left += pool;

        std::array<std::size_t, N> order{};
        for (std::size_t i = 0; i < N; ++i) { order[i] = N - 1 - i; }
        std::stable_sort(order.begin(), order.end(),
            [&weights](std::size_t a, std::size_t b) { return weights[a] > weights[b]; });
        std::array<int, N> given{};
        while (left > 0) {
            bool moved = false;
            for (const std::size_t i : order) {
                if (left > 0 && given[i] < weights[i] && values[i] < cap) {
                    ++values[i];
                    ++given[i];
                    --left;
                    moved = true;
                }
            }
            if (!moved) { break; }
        }
    }

    // 0.7.18: the game settings the routine depends on. Defaults are vanilla Skyrim; the DLL reads the
    // loaded values (GMSTs), because full LoreRim changes them: iAVDSkillStart 10 (Big Tweaks.esp),
    // iAVDhmsLevelUp 5 (Requiem.esp), fNPCHealthLevelBonus 2.0 (Big Tweaks.esp); iAVDSkillsLevelUp stays 8.
    struct Settings
    {
        int skillStart = 15;        // iAVDSkillStart
        int skillsPerLevel = 8;     // iAVDSkillsLevelUp
        int attributesPerLevel = 10; // iAVDhmsLevelUp
        float healthPerLevel = 5.f; // fNPCHealthLevelBonus
    };

    // skill     = skillStart + race bonus, then skillsPerLevel points per level above 1 by class skill weights (cap 100)
    // attribute = race start + ACBS offset, then attributesPerLevel points per level by H/M/S weights;
    //             + healthPerLevel health per level; floor 0
    // Result: 18 skills, then health, magicka, stamina.
    inline std::array<float, 21> Compute(int level, const std::array<std::uint8_t, 18>& skillWeights,
        const std::array<std::uint8_t, 3>& attributeWeights, const std::array<int, 18>& raceBonus,
        const std::array<float, 3>& raceStart, const std::array<int, 3>& offsets, const Settings& settings = {})
    {
        std::array<float, 21> out{};
        const int levels = (std::max)(0, level - 1);
        std::array<int, 18> skills{};
        std::array<int, 18> sw{};
        for (std::size_t i = 0; i < 18; ++i) { skills[i] = settings.skillStart + raceBonus[i]; sw[i] = skillWeights[i]; }
        Distribute(skills, sw, levels, settings.skillsPerLevel, 100, 18);
        for (std::size_t i = 0; i < 18; ++i) { out[i] = static_cast<float>(skills[i]); }
        std::array<int, 3> attributes{};
        std::array<int, 3> aw{};
        for (std::size_t i = 0; i < 3; ++i) {
            attributes[i] = static_cast<int>(raceStart[i]) + offsets[i];
            aw[i] = attributeWeights[i];
        }
        Distribute(attributes, aw, levels, settings.attributesPerLevel, 1 << 30, 3);
        attributes[0] += static_cast<int>(std::floor(settings.healthPerLevel * levels + 1e-4));
        for (std::size_t i = 0; i < 3; ++i) { out[18 + i] = static_cast<float>((std::max)(0, attributes[i])); }
        return out;
    }
}
