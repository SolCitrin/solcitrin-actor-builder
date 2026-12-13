#pragma once
#include <cstdint>
#include <string_view>

// 1.0.1-test7 child Actors, route C. A child Actor keeps
// the vanilla Child flag; the engine's "is this a child?" question is answered "no" in damage and combat code ONLY for an
// Actor Builder Actor (NPCBuilder.esp 0x800-0x813) on one of Actor Builder's four child races (0x1510-0x1513). The code
// spots and hook shapes are adapted from powerofthree's Slayable Offspring SKSE and Savage Offspring SKSE (GPL-3.0).
namespace SKSE { class SerializationInterface; }
namespace RE { class Actor; class TESRace; }

namespace NPCB::ChildCombat
{
    // 1.0.2-test13 (item 120, input rule R1): kPostPostLoad (after every plugin's kPostLoad, so po3's patches are seen):
    // byte-checks and patches each spot, writes the package and invulnerability hooks; reads no form. One log line per spot.
    void InstallPatches();
    // kDataLoaded: caches the forms, adds the event sinks, then lets the hooks act for Actor Builder's child Actors.
    void DataLoaded();
    // One of Actor Builder's four child races (needs DataLoaded's cache; false before it).
    bool IsScabChildRace(const RE::TESRace* race) noexcept;
    // 1.1.0-test19: "Nord" / "Imperial" / "Redguard" / "Breton" for one of those four, "" for any other race.
    std::string_view ChildPeopleOf(const RE::TESRace* race) noexcept;
    // An Actor Builder Actor on an Actor Builder child race.
    bool IsScabChild(const RE::Actor* actor) noexcept;
    // Slot 0-19 is an Actor Builder child now.
    bool IsChildSlot(int slot) noexcept;
    // "Child can fight" (per slot, default on, kept in the co-save): off = it flees like a vanilla child. Damage ignores it.
    bool CanFight(int slot) noexcept;
    void SetCanFight(int slot, bool on) noexcept;
    // Co-save records 'CHLD' (the 20-bit "can't fight" mask) and, since 1.1.0-test15, 'CHSZ' (each child's own reference
    // scale, ChildSize.h), through Casing.cpp's callbacks.
    void Save(SKSE::SerializationInterface* intfc);
    bool LoadRecord(SKSE::SerializationInterface* intfc, std::uint32_t type, std::uint32_t version);
    void Revert() noexcept;
    // 1.0.1-test11: SKSE's save message (before the game writes the save, main thread): the "ignored by sandbox" flags
    // Actor Builder put on lean spots come off, so no save keeps one.
    void BeforeSave();
}
