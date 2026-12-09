#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "BaseAbilities.h"
#include <array>
#include <format>
#include <set>
#include <string>
#include <vector>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::BaseAbilities
{
    namespace
    {
        void Log(const std::string& message) { Startup::LogBridge(("[NPCB ABILITIES] " + message).c_str()); }

        // What Actor Builder put on each slot's base list. Main thread only. The base list is not saved but lives as long as
        // the game runs (loading another save keeps it), so this is never cleared on a load: the next sync corrects it.
        std::array<std::set<const RE::SpellItem*>, 20> ours{};

        bool OnList(const RE::TESSpellList::SpellData* list, const RE::SpellItem* spell)
        {
            for (std::uint32_t i = 0; list && list->spells && i < list->numSpells; ++i) { if (list->spells[i] == spell) { return true; } }
            return false;
        }
        bool InAdded(RE::Actor* actor, const RE::SpellItem* spell)
        {
            for (auto* known : actor->GetActorRuntimeData().addedSpells) { if (known == spell) { return true; } }
            return false;
        }
        bool OnRace(RE::Actor* actor, const RE::SpellItem* spell)
        {
            auto* race = actor ? actor->GetRace() : nullptr;
            return race && OnList(race->actorEffects, spell);
        }
        // The spell's running effects on the NPC (the base list has no "remove" of its own for a loaded NPC).
        int EndEffects(RE::Actor* actor, const RE::SpellItem* spell)
        {
            auto* magic = actor ? actor->AsMagicTarget() : nullptr;
            auto* list = magic ? magic->GetActiveEffectList() : nullptr;
            if (!list) { return 0; }
            std::vector<RE::ActiveEffect*> effects; // collected first: a dispel may change the list
            for (auto* effect : *list) {
                if (effect && effect->spell == spell && effect->flags.none(RE::ActiveEffect::Flag::kDispelled)) { effects.push_back(effect); }
            }
            for (auto* effect : effects) { effect->Dispel(true); }
            return static_cast<int>(effects.size());
        }
    }

    bool Ours(int slot, const RE::SpellItem* spell)
    {
        return slot >= 0 && slot < 20 && spell && ours[static_cast<std::size_t>(slot)].contains(spell);
    }

    bool OnRecordOrRace(int slot, RE::Actor* actor, RE::TESNPC* base, const RE::SpellItem* spell)
    {
        return (base && OnList(base->actorEffects, spell) && !Ours(slot, spell)) || OnRace(actor, spell);
    }

    bool Has(int slot, RE::Actor* actor, const RE::SpellItem* spell)
    {
        return Ours(slot, spell) || (actor && InAdded(actor, spell));
    }

    Change Apply(int slot, RE::Actor* actor, RE::TESNPC* base, RE::SpellItem* spell, bool want)
    {
        Change change;
        if (slot < 0 || slot >= 20 || !actor || !base || !spell) { return change; }
        auto& mine = ours[static_cast<std::size_t>(slot)];
        SpellState state;
        state.want = want;
        state.ours = mine.contains(spell);
        state.onBase = OnList(base->actorEffects, spell);
        state.onRace = OnRace(actor, spell);
        state.added = InAdded(actor, spell);
        const auto step = PlanSpell(state);
        if (step.forget) { mine.erase(spell); }
        if (step.dropAdded && actor->RemoveSpell(spell)) { change.droppedAdded = true; }
        if (step.addBase) {
            if (auto* list = base->GetSpellList(); list && list->AddSpell(spell)) {
                mine.insert(spell);
                change.addedBase = true;
            }
        }
        if (step.removeBase) {
            if (auto* list = base->actorEffects; list && list->RemoveSpell(spell)) {
                mine.erase(spell);
                change.removedBase = true;
                change.dispelled = EndEffects(actor, spell);
            }
        }
        change.needsCast = NeedsCast(want, change.addedBase, change.droppedAdded);
        return change;
    }

    int EndLeftoverEffects(RE::Actor* actor, RE::TESNPC* base, RE::SpellItem* spell)
    {
        if (!actor || !base || !spell) { return 0; }
        if (!EndLeftovers(false, OnList(base->actorEffects, spell), OnRace(actor, spell), InAdded(actor, spell))) { return 0; }
        return EndEffects(actor, spell);
    }

    void Refresh(RE::Actor* actor, int slot, const char* reason)
    {
        if (!actor || actor->IsDead() || !actor->Is3DLoaded()) { return; } // not loaded: the game casts them when it loads
        // Same call and arguments as Spell Perk Item Distributor's on-load distribution, plus the race's abilities (a
        // removed old copy ends their effects too). An ability cast again replaces its running effects; it does not stack.
        actor->CastPermanentMagic(false, true, true, false);
        if (auto* combat = actor->GetActorRuntimeData().combatController; combat && combat->inventory) { combat->inventory->dirty = true; }
        Log(std::format("slot={}: base-list abilities cast on the loaded NPC ({}).", slot + 1, reason));
    }
}
