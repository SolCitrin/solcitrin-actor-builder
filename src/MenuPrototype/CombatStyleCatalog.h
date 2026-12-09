#pragma once
#include <array>
#include <cstdint>
#include <string_view>
#include "ExtraKey.h"

// 0.7.14: combat styles the menu may assign. Humanoid archetypes chosen from the
// 199 CSTY winners of the vanilla test setup and the 346 of full LoreRim, picked so each
// keeps its character in both load orders (docs/PLAN-078-COMBAT-STYLES.md).
// Group: 0 = core list, 1 = extras (user decision 2026-11-07: both).
// Keep in sync with COMBAT_STYLES in src/PrismaMenu/menu.js (tools/test_combat_style_catalog.py).
namespace NPCB::CombatStyles
{
    struct Entry
    {
        std::string_view key;
        std::string_view editorID;
        std::string_view plugin;
        std::uint32_t formID;
        int group;
    };

    inline constexpr std::array<Entry, 16> catalog{{
        {"Mage", "csWERangedConjurer", "Skyrim.esm", 0x10554E, 0},
        {"Battlemage", "csPenitusOculatusBattlemage", "Skyrim.esm", 0x04C2AA, 0},
        {"Spellsword", "csSpellsword", "Skyrim.esm", 0x107812, 0},
        {"Archer", "csHumanMissile", "Skyrim.esm", 0x03BE1D, 0},
        {"Warrior", "csHumanMeleeLvl4", "Skyrim.esm", 0x068847, 0},
        {"Champion", "csHumanBoss1H", "Skyrim.esm", 0x03DECE, 0},
        {"Tank", "csHumanTankLvl1", "Skyrim.esm", 0x03CF5A, 0},
        {"Berserker", "csHumanBerserkerLvl1", "Skyrim.esm", 0x03D2C8, 0},
        {"DualWielder", "csThalmorMeleeDual", "Skyrim.esm", 0x0F960C, 0},
        {"Rogue", "csMercerFreyMelee", "Skyrim.esm", 0x103938, 0},
        {"Brawler", "csWEBrawler", "Skyrim.esm", 0x10555D, 0},
        {"Veteran", "csHumanMeleeLvl7", "Skyrim.esm", 0x0E6C50, 1},
        {"Champion2H", "csHumanBoss2H", "Skyrim.esm", 0x03DECF, 1},
        {"Assassin", "csWEAssassinMelee", "Skyrim.esm", 0x1051F9, 1},
        {"VampireCaster", "csVampireMagic", "Skyrim.esm", 0x02DFB5, 1},
        {"Pacifist", "dunBluePalaceFearStyle", "Skyrim.esm", 0x09F84E, 1},
    }};

    // "Original" = the style NPCBuilder.esp gave this NPC (recorded at data load).
    inline constexpr std::string_view original = "Original";

    // Exact, case-sensitive: the menu sends catalog spellings only. Natives that
    // receive Papyrus strings compare case-insensitively themselves.
    inline const Entry* Find(std::string_view key)
    {
        for (const auto& entry : catalog) {
            if (entry.key == key) { return &entry; }
        }
        return nullptr;
    }
    // 0.7.68: or a load-order record key (ExtraKey.h); the DLL checks the record exists when it resolves the key.
    inline bool Valid(std::string_view key) { return key == original || Find(key) != nullptr || ExtraKey::Valid(key); }
}
