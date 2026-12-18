#pragma once
#include <cstdint>
#include <string>

namespace RE { class Actor; struct StaticFunctionTag; }
namespace SKSE { class SerializationInterface; }

// 0.7.81 automatic "keep another tool's look" (game side; rules in LookFingerprint.h).
namespace NPCB::Looks
{
    // Papyrus natives (NPCBAppearance): right after Actor Builder's own RaceMenu apply; and the restore's question.
    void MarkOwnLook(RE::StaticFunctionTag*, RE::Actor* actor);
    bool LookKeptByOtherTool(RE::StaticFunctionTag*, RE::Actor* actor);
    // 0.7.95: Actor Builder itself changed head parts after its own apply (the vampire race's eyes): the look it gave now
    // includes them. Only when Actor Builder's look is known this session and no other tool has changed it.
    void RefreshOwnLook(RE::Actor* actor);
    // Co-save, called from Casing.cpp (one save / load / revert callback set per plugin).
    void Save(SKSE::SerializationInterface* intfc);
    void LoadRecord(SKSE::SerializationInterface* intfc, std::uint32_t version, std::uint32_t length);
    void Revert();
    // 0.7.82: Reset's record (the original look), read by Casing.cpp like the one above.
    void LoadOriginalRecord(SKSE::SerializationInterface* intfc, std::uint32_t version, std::uint32_t length);
    // 0.7.82: called when Actor Builder dispatches a look change (Reset = its original look; race change, Load NPC = not).
    void NoteOwnChange(int slot, bool reset);
    // 0.7.82 Reset pop-ups: NPA.dll in SKSE/Plugins; and whether this NPC's Reset pop-up mentions NPA's Revert.
    bool NpaInstalled();
    bool ResetNpaNote(int slot);
    // 0.7.92 (S2, W1): NPCBuilder.esp's own starting faces, recorded at kDataLoaded (before any save loads); whether the
    // NPC shows its record's face right now (also the Papyrus native NPCBAppearance.ShowsPluginFace); a short face
    // fingerprint for the log.
    void RecordPluginFaces();
    bool ShowsPluginFace(RE::StaticFunctionTag*, RE::Actor* actor);
    std::string FaceSummary(RE::Actor* actor);
    // 1.0.1-test10 (item 116): True when the built face shows no tint texture (the fingerprint's "tint -"): the face
    // renders black. False when it has one or the face is not built yet (unknown).
    bool FaceTintMissing(RE::Actor* actor);
    // 1.1.0-test30 (item 154): True when the Actor still has the look Actor Builder gave it in this session (no other tool
    // changed it since). False when Actor Builder gave it none in this session.
    bool HasOwnLook(RE::Actor* actor);
    // 1.1.0-test23: True when the picture drawn on the built face is NPCBuilder.esp's own face tint (the Actor's adult
    // starting face), whatever the face's texture paths say. False when it is another one or cannot be read.
    bool ShowsPluginTint(RE::Actor* actor);
}
