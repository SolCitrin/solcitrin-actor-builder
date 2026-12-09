#pragma once

// 0.7.108 (user 2026-12-01, "Yes, option a"; crash-014AD84/TEST-PLAN.md "Part 2 results"): Actor Builder's abilities go on
// the Actor's BASE spell list (TESNPC actorEffects), the way Spell Perk Item Distributor gives them, instead of
// Actor::AddSpell on the reference. With po3 Tweaks' "Cast Added Spells on Load = false" an AddSpell'd ability stayed
// listed but stopped running after the NPC unloaded and loaded again during play (Recall, then Move to Player); base
// list abilities are cast by the game itself every time the NPC loads, whatever that setting says.
// The base list is not saved: Actor Builder puts its abilities back every session, at every sync (after a load once the
// classes are restored, when an Actor loads, class / race / level / Reset / Load NPC, the Options switch).
// Covers the Requiem rule abilities (RequiemPerks.cpp) and the vampire extras (VampireExtras.cpp).
namespace RE { class Actor; class TESNPC; class SpellItem; }

namespace NPCB::BaseAbilities
{
    // ---- the rule for one spell (pure, tested in PrismaProtocolTests) ----
    struct SpellState
    {
        bool want = false;    // Actor Builder's rules give it now
        bool ours = false;    // Actor Builder put it on the base list this session
        bool onBase = false;  // on the base list now (ours, the record's, or another mod's such as SPID)
        bool onRace = false;  // on the race's spell list
        bool added = false;   // in the reference's addedSpells: Actor Builder's old copy (0.7.60-0.7.107 AddSpell'd these)
    };
    struct Step
    {
        bool dropAdded = false;   // Actor::RemoveSpell the old copy (migration; the effects go with it)
        bool addBase = false;     // put it on the base list
        bool removeBase = false;  // take it off the base list and end its running effects
        bool forget = false;      // ours but no longer on the base list (something replaced the list): stop counting it ours
    };
    inline Step PlanSpell(const SpellState& s)
    {
        Step step;
        // Every old copy goes, wanted or not: a wanted one comes back from the base list, where the game itself casts it.
        step.dropAdded = s.added;
        step.forget = s.ours && !s.onBase;
        if (s.want) {
            // Already on the base list (ours, the record's, SPID's) or the race's: nothing to add.
            step.addBase = !s.onBase && !s.onRace;
        } else {
            // Only what Actor Builder put there; the record's, the race's and other mods' spells are never touched.
            step.removeBase = s.ours && s.onBase;
        }
        return step;
    }
    // A live NPC needs its base (and race) abilities cast now: the game casts them only when the NPC loads. Needed when a
    // wanted spell was just put on the base list, or its old copy was just removed (Actor::RemoveSpell ends the spell's
    // running effects, also those the record or race gave).
    inline bool NeedsCast(bool want, bool addedBase, bool droppedAdded) { return want && (addedBase || droppedAdded); }
    // 0.7.127: a spell Actor Builder no longer gives at all (Requiem's stat abilities) may still RUN on an Actor from an
    // older build: its ability effects were saved with the NPC, and nothing removes them once the spell is on no list
    // (the base list is not saved, so a new session finds nothing to take off). Its running effects are ended when no
    // list gives it any more: not the base list (record, SPID, another mod), not the race, not the reference's own list.
    inline bool EndLeftovers(bool given, bool onBase, bool onRace, bool added) { return !given && !onBase && !onRace && !added; }

    // ---- game side (BaseAbilities.cpp; main thread) ----
    struct Change
    {
        bool droppedAdded = false;
        bool addedBase = false;
        bool removedBase = false;
        bool needsCast = false;   // wanted and (re)placed: call Refresh once after the slot's sync
        int dispelled = 0;        // running effects ended with a removal
    };
    // Makes one spell on one Actor match `want`, by the rule above.
    Change Apply(int slot, RE::Actor* actor, RE::TESNPC* base, RE::SpellItem* spell, bool want);
    // Actor Builder put this spell on the slot's base list this session.
    bool Ours(int slot, const RE::SpellItem* spell);
    // On the base list or the race's list (not Actor Builder's): counts as "already on the NPC".
    bool OnRecordOrRace(int slot, RE::Actor* actor, RE::TESNPC* base, const RE::SpellItem* spell);
    // Actor Builder's copy is there: on the base list by Actor Builder, or an old AddSpell copy.
    bool Has(int slot, RE::Actor* actor, const RE::SpellItem* spell);
    // If the NPC is loaded: cast its base-list and race abilities now (Actor::CastPermanentMagic, the call Spell Perk
    // Item Distributor makes after it distributes to a loaded NPC) and tell its combat AI that its spells changed.
    void Refresh(RE::Actor* actor, int slot, const char* reason);
    // 0.7.127: after Apply(..., want = false) for a spell Actor Builder no longer gives: ends the spell's running effects
    // when EndLeftovers says so (as the base-list removal does). Returns how many effects were ended.
    int EndLeftoverEffects(RE::Actor* actor, RE::TESNPC* base, RE::SpellItem* spell);
}
