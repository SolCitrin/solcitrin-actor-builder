#pragma once

namespace RE { class SpellItem; }
namespace SKSE { class SerializationInterface; }
#include <cstdint>

// 0.7.95 (vampires, docs/PLAN-VAMPIRISM-BUILD.md section 2): the abilities an Actor gets with a vampire race and
// loses with a normal race. The vanilla stage-1 vampire abilities (sun weakness, frost resistance, fire weakness), the
// vanilla NPC Vampiric Drain of the NPC's level (crVampireDrain00-07, user 2026-11-26) and, when Sun Affects NPC
// Vampires is loaded, its _SunDamageNPC (0.7.105; before: _SunDamage, now only removed). Rules in RaceTable.h (PlanExtras, DrainTier).
namespace NPCB::VampireExtras
{
    // Main thread. Adds the missing extras on a vampire race (the drain tier follows the level), removes them on a
    // normal race. Runs wherever the Requiem perk sync runs: every race / class change, Reset, Load NPC, level sync and
    // after every save load.
    void Sync(int slot, const char* reason);
    // One of Actor Builder's vampire extras (the Spells page and "Unlearn all" leave them alone).
    bool IsExtra(const RE::SpellItem* spell);
    // 0.7.96 co-save record (Casing.cpp holds the callback set): the slots Actor Builder gave a sun ability, whose
    // left-behind sun penalty it watches for (CleanSunLeftover in VampireExtras.cpp).
    inline constexpr std::uint32_t kSunRecord = 'VSUN', kSunVersion = 1;
    void Save(SKSE::SerializationInterface* intfc);
    void LoadRecord(SKSE::SerializationInterface* intfc, std::uint32_t version, std::uint32_t length);
    void Revert();
}
