#pragma once
#include <string>

// 0.7.60 Requiem perks for Actors (docs/PLAN-0760-REQUIEM-PERKS.md) and the NPC page's "Perks & effects" tab.
// Only active when Requiem Auto NPC Patcher's SPID files (*RequiemAutoPatcher*_DISTR.ini) are in Data and the
// Options switch is on. Perks go on the Actor's base record (not saved: re-applied every session, like SPID),
// the patcher's attribute abilities too since 0.7.108 (base spell list, BaseAbilities.h; before: Actor::AddSpell on the
// reference, which po3 Tweaks' "Cast Added Spells on Load = false" let lapse after an unload). Actor Builder removes only
// what it added.
namespace NPCB::RequiemPerks
{
    void Initialize();               // registers NPCBAppearance.SyncRequiemPerks (controller, after class/race stats)
    void DataLoaded();               // reads the rule files, records each base's own perks and spells
    void Sync(int slot);             // main thread: make the slot's Requiem perks match its class and race now
    void SyncAll(const char* reason);// main thread
    void QueueSyncAll(const char* reason); // any thread
    bool Available();                // rule files found and usable
    std::string StatusText();        // one line for the Options page
    // Main thread, read-only: the Perks & effects tab for this slot (JSON).
    std::string PerksInfoJson(int slot);
}
