#pragma once
#include <array>
#include <cstdint>
#include <string_view>
#include "ExtraKey.h"

// 0.7.11: generic adult voice types the menu may assign (no unique or
// creature voices). Form IDs and the Female flag come from the installed
// Skyrim.esm / Dawnguard.esm / Dragonborn.esm (read-only inspection,
// docs/PLAN-076-VOICES.md). Group: 0 = vanilla follower list VoicesFollowerAll,
// 1 = follower lines from Missing Follower Dialogue Edit, 2 = none confirmed,
// 3 = the two child voices (1.1.0-test19, for adults and children; ChildVoices.h has the rules).
// Keep in sync with VOICES in src/PrismaMenu/menu.js (tools/test_voice_catalog.py).
namespace NPCB::Voices
{
    struct Entry
    {
        std::string_view key;
        std::string_view plugin;
        std::uint32_t formID;
        bool female;
        int group;
    };

    inline constexpr std::array<Entry, 49> catalog{{
        {"MaleArgonian", "Skyrim.esm", 0x013AEE, false, 0},
        {"MaleBrute", "Skyrim.esm", 0x013ADA, false, 0},
        {"MaleDarkElf", "Skyrim.esm", 0x013AF2, false, 0},
        {"MaleDrunk", "Skyrim.esm", 0x013AD4, false, 0},
        {"MaleEvenToned", "Skyrim.esm", 0x013AD2, false, 0},
        {"MaleEvenTonedAccented", "Skyrim.esm", 0x0EA267, false, 0},
        {"MaleKhajiit", "Skyrim.esm", 0x013AEC, false, 0},
        {"MaleNord", "Skyrim.esm", 0x013AE6, false, 0},
        {"MaleOrc", "Skyrim.esm", 0x013AEA, false, 0},
        {"MaleYoungEager", "Skyrim.esm", 0x013AD1, false, 0},
        {"MaleBandit", "Skyrim.esm", 0x09843B, false, 1},
        {"MaleCommander", "Skyrim.esm", 0x013AD8, false, 1},
        {"MaleCommoner", "Skyrim.esm", 0x013AD3, false, 1},
        {"MaleCommonerAccented", "Skyrim.esm", 0x0EA266, false, 1},
        {"MaleCondescending", "Skyrim.esm", 0x013AD9, false, 1},
        {"MaleCoward", "Skyrim.esm", 0x013ADB, false, 1},
        {"MaleElfHaughty", "Skyrim.esm", 0x013AF0, false, 1},
        {"MaleForsworn", "Skyrim.esm", 0x09844F, false, 1},
        {"MaleGuard", "Skyrim.esm", 0x0AA8D3, false, 1},
        {"MaleNordCommander", "Skyrim.esm", 0x0E5003, false, 1},
        {"MaleOldGrumpy", "Skyrim.esm", 0x013AD7, false, 1},
        {"MaleOldKindly", "Skyrim.esm", 0x013AD6, false, 1},
        {"MaleSlyCynical", "Skyrim.esm", 0x013AD5, false, 1},
        {"MaleSoldier", "Skyrim.esm", 0x01B55F, false, 1},
        {"MaleWarlock", "Skyrim.esm", 0x09843A, false, 1},
        {"DLC1MaleVampire", "Dawnguard.esm", 0x0176F7, false, 1},
        {"DLC2MaleDarkElfCommoner", "Dragonborn.esm", 0x0247E4, false, 1},
        {"DLC2MaleDarkElfCynical", "Dragonborn.esm", 0x018469, false, 1},
        {"FemaleCommander", "Skyrim.esm", 0x013AE3, true, 0},
        {"FemaleCondescending", "Skyrim.esm", 0x013AE4, true, 0},
        {"FemaleDarkElf", "Skyrim.esm", 0x013AF3, true, 0},
        {"FemaleEvenToned", "Skyrim.esm", 0x013ADD, true, 0},
        {"FemaleOrc", "Skyrim.esm", 0x013AEB, true, 0},
        {"FemaleSultry", "Skyrim.esm", 0x013AE0, true, 0},
        {"FemaleYoungEager", "Skyrim.esm", 0x013ADC, true, 0},
        {"FemaleArgonian", "Skyrim.esm", 0x013AEF, true, 1},
        {"FemaleCommoner", "Skyrim.esm", 0x013ADE, true, 1},
        {"FemaleCoward", "Skyrim.esm", 0x013AE5, true, 1},
        {"FemaleElfHaughty", "Skyrim.esm", 0x013AF1, true, 1},
        {"FemaleKhajiit", "Skyrim.esm", 0x013AED, true, 1},
        {"FemaleNord", "Skyrim.esm", 0x013AE7, true, 1},
        {"FemaleOldGrumpy", "Skyrim.esm", 0x013AE2, true, 1},
        {"FemaleOldKindly", "Skyrim.esm", 0x013AE1, true, 1},
        {"FemaleShrill", "Skyrim.esm", 0x013BC3, true, 1},
        {"DLC2FemaleDarkElfCommoner", "Dragonborn.esm", 0x0247E5, true, 1},
        {"FemaleSoldier", "Skyrim.esm", 0x01B560, true, 2},
        {"DLC1FemaleVampire", "Dawnguard.esm", 0x0176F8, true, 2},
        {"MaleChild", "Skyrim.esm", 0x013AE8, false, 3},
        {"FemaleChild", "Skyrim.esm", 0x013AE9, true, 3},
    }};

    // "Original" = the voice NPCBuilder.esp gave this NPC (recorded at data load).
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
    // 1.1.0-test19: a menu key of one of the two child voices.
    inline bool IsChildKey(std::string_view key) { const auto* e = Find(key); return e && e->group == 3; }
    // 0.7.68: or a load-order record key (ExtraKey.h); the DLL checks the record exists when it resolves the key.
    inline bool Valid(std::string_view key) { return key == original || Find(key) != nullptr || ExtraKey::Valid(key); }
}
