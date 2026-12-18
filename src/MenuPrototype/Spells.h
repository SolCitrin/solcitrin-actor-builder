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
    void Initialize();   // registers NPCBAppearance.CatalogSpellsKnown (used by Reset and Load NPC)
    void DataLoaded();   // scans every BOOK, then every NPC's and race's spell list, once; logs counts
    // JSON array of catalog entries for the menu (built once, cached).
    const std::string& CatalogJson();
    // 1.1.0-test27: {"spells":[...],"powers":[...]}: spells and powers an NPC or a race has in its own record and no spell
    // tome teaches. Same fields as the tome catalog, plus kind (npc / power / lesser), hand (L, R, LR, E, B, ""), left and
    // right (the two records of an LR row), all (every record behind the row), cre (only creatures have it), used (who has
    // a power), twin and cheap (the tome spell with the same main effect; cheaper than it).
    const std::string& NpcCatalogJson();
    // 1.1.0-test29 (roadmap 143) "Active effects": what runs on the Actor now and runs out by itself, one row per spell.
    struct EffectRow
    {
        std::uint32_t formID = 0;                   // the spell, power, shout or scroll
        std::string name, effects, caster, plugin;  // effects: its visible effects; caster: "" = the Actor itself, "unknown" = gone
        std::string description;
        int secondsLeft = 0;                        // the longest of its effects
        bool inactive = false;                      // all of them are asleep (a condition is off)
    };
    std::vector<EffectRow> EffectRows(int slot);
    // JSON object for one slot: {"known":[[id,name,removable,inCatalog,school,tier,concentration,kind,hand],...],"skills":[alt,conj,dest,illu,rest]}
    // (school, tier and concentration since 0.7.131, item 95; since 1.1.0-test27 hand and kind: 0 spell, 1 NPC spell,
    // 2 power, 3 lesser power). 1.1.0-test29: also "effects":[[id,name,effects,seconds left,caster,inactive,plugin,description],...].
    std::string SlotJson(int slot);
    // 0.7.20: {"slot":n,"dual":2.80,"costs":{"0001C789":41,...}}: this NPC's cost for every catalog/known spell.
    std::string CostsJson(int slot);
    // 0.7.20: {"level":n,"hms":[hp,hpMax,mp,mpMax,sp,spMax],"skills":[18 skills, AV 6..23]} or null.
    std::string StatsJson(int slot);
    // Menu actions; return the result line shown in the menu.
    std::string Teach(int slot, std::uint32_t formID);
    std::string Remove(int slot, std::uint32_t formID);
    // 1.1.0-test29: ends the rows of EffectRows (formID 0 = all). Always-on effects are never touched. The game takes an
    // ended effect away at its next update, so after the menu closes.
    std::string ClearEffects(int slot, std::uint32_t formID);
    // 0.7.41 presets: runtime form IDs of the spells (1.1.0-test27: and NPC spells and powers) taught to this slot in game
    // (catalog spells added to the reference: what Reset removes). Reads only; safe from the Papyrus VM thread like CatalogSpellsKnown.
    std::vector<std::uint32_t> TaughtSpellIDs(int slot);
    // 0.7.43 Copy NPC: what to teach for this spell: the spell or power itself when a list offers it (1.1.0-test27: the NPC
    // spells and Powers too), else the tome spell of that name; nullptr when none. Main thread.
    RE::SpellItem* CatalogMatch(const RE::SpellItem* spell);
}
