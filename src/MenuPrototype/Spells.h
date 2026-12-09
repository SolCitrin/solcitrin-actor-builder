#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace RE { class SpellItem; }

// 0.7.19 spells (user design 2026-11-07): teach any spell that a spell tome in the load order
// teaches, straight onto the NPC reference (Actor::AddSpell, saved with the game). No book item
// is ever created. Main thread only, except the Papyrus native registered by Initialize.
namespace NPCB::Spells
{
    void Initialize();   // registers NPCBAppearance.CatalogSpellsKnown (used by Reset)
    void DataLoaded();   // scans every BOOK once; logs counts
    // JSON array of catalog entries for the menu (built once, cached).
    const std::string& CatalogJson();
    // JSON object for one slot: {"known":[[id,name,removable,inCatalog,school,tier,concentration],...],"skills":[alt,conj,dest,illu,rest]}
    // (school, tier and concentration since 0.7.131, item 95).
    std::string SlotJson(int slot);
    // 0.7.20: {"slot":n,"dual":2.80,"costs":{"0001C789":41,...}}: this NPC's cost for every catalog/known spell.
    std::string CostsJson(int slot);
    // 0.7.20: {"level":n,"hms":[hp,hpMax,mp,mpMax,sp,spMax],"skills":[18 skills, AV 6..23]} or null.
    std::string StatsJson(int slot);
    // Menu actions; return the result line shown in the menu.
    std::string Teach(int slot, std::uint32_t formID);
    std::string Remove(int slot, std::uint32_t formID);
    // 0.7.41 presets: runtime form IDs of the spells taught to this slot in game (catalog spells added to the
    // reference: what Reset removes). Reads only; safe from the Papyrus VM thread like CatalogSpellsKnown.
    std::vector<std::uint32_t> TaughtSpellIDs(int slot);
    // 0.7.43 Copy NPC: the catalog (tome) spell matching this spell by form or by name; nullptr when none. Main thread.
    RE::SpellItem* CatalogMatch(const RE::SpellItem* spell);
}
