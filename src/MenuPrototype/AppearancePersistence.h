#pragma once
#include <array>
#include <cstdint>
#include <string>

namespace RE { class Actor; class BGSVoiceType; }
namespace SKSE { class SerializationInterface; }

namespace NPCB::Appearance
{
    // 0.7.73, main thread: the voice a menu key (catalog key, "Original" or "@Plugin|ID") gives this slot's NPC, as
    // the Change voice action would resolve it (sex checked); nullptr if none.
    RE::BGSVoiceType* VoiceForKey(int slot, const std::string& key);
    // 1.1.0-test19 (item 130, ChildVoices.h). IsChildVoice: MaleChild / FemaleChild, by record. AdultScenesInstalled: OStim or
    // SexLab is loaded (looked up once, at game start). ChildVoiceRefusal, main or script thread: why this slot cannot
    // have that voice ("" = it can); every way to give a voice asks it. HasChildVoice: the slot's voice now.
    bool IsChildVoice(const RE::BGSVoiceType* voice);
    bool AdultScenesInstalled();
    std::string ChildVoiceRefusal(int slot, const RE::BGSVoiceType* voice);
    bool HasChildVoice(int slot);
    // 0.7.11, main thread only: the slot's current voice as a catalog key
    // ("" when unavailable, the editor ID when not in the catalog) and its sex.
    std::string VoiceKey(int slot);
    bool IsFemale(int slot);
    // 0.7.14, main thread only: the slot's current combat style as a catalog key
    // ("Original" for the plugin's style, the editor ID when not in the catalog).
    std::string CombatStyleKey(int slot);
    // 0.7.15, main thread only: the slot's class as a catalog key ("Original" = plugin class).
    std::string ClassKey(int slot);
    // 0.7.28, main thread only, menu open: set the slot's voice / combat style / class (with its stats) at once,
    // exactly as the controller would; the controller records it when the menu closes. ok = the change took.
    struct Applied
    {
        bool ok = false;
        std::string message;
    };
    Applied ApplyVoiceNow(int slot, const std::string& key);
    Applied ApplyCombatStyleNow(int slot, const std::string& key);
    Applied ApplyClassNow(int slot, const std::string& key);
    // 0.7.29, main thread, read-only: the class window data for this slot (JSON).
    std::string ClassInfoJson(int slot);
    // 0.7.31, main thread, read-only: the combat style window data for this slot (JSON, raw record settings).
    std::string CombatStyleInfoJson(int slot);
    std::string RaceInfoJson(int slot); // 0.7.58 race window: the ten races as the load order has them (0.7.95: 20)
    // 0.7.95 co-save record of the own head parts swapped out for a vampire race's eyes (Casing.cpp calls these).
    inline constexpr std::uint32_t kEyesRecord = 'EYES', kEyesVersion = 1;
    void SaveEyes(SKSE::SerializationInterface* intfc);
    void LoadEyes(SKSE::SerializationInterface* intfc, std::uint32_t version);
    void RevertEyes();
    // 0.7.101 "Remove the vampire face" (off by default), per Actor; co-save record 'VFAC' (Casing.cpp calls these).
    inline constexpr std::uint32_t kFaceRecord = 'VFAC', kFaceVersion = 1;
    void SaveVampireFace(SKSE::SerializationInterface* intfc);
    void LoadVampireFace(SKSE::SerializationInterface* intfc, std::uint32_t version);
    void RevertVampireFace();
    bool VampireFaceOn(int slot);
    // Main thread. on: applied by the next look load (RaceLookKey); off: Actor Builder's head texture set comes off at once.
    void SetVampireFace(int slot, bool on, const char* why);
    // Menu (NPC page switch): kept until the menu closes; the answer line for the menu.
    std::string QueueVampireFace(int slot, bool on);
    // Menu snapshot: ",\"vampireFace\":N,\"vampireFacePending\":M" (N -1 = not a human, elf or orc vampire race, 0 the
    // game's, 1 removed; M -1 none, else the pending choice).
    std::string VampireFaceJson(int slot);
    // Menu closed: the NPC page switches, each with a forced look restore (skipSlot: a confirmed race change, Reset or
    // Load NPC of that NPC decides instead).
    void ApplyPendingVampireFaces(int skipSlot);
    // 0.7.115, Skyrim 1.7+ only (no-op on 1.6.1170): right after Actor Builder's own RaceMenu apply (Looks::MarkOwnLook).
    // A vampire race's overlay left on by RaceMenu 0.5 is cleared and the loaded look's parts put back; head rebuilt.
    void AfterRaceMenuApply(RE::Actor* actor);
    // 1.1.0 (review finding 5): per Actor, whether the controller is changing its look right now.
    std::array<bool, 20> ApplyingNow();
    void Initialize();
    void DataLoaded();
    void Loaded(bool success);
    void Reset();
}