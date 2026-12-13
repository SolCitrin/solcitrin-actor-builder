#pragma once
#include <cstdint>
#include <string>

// 1.1.0-test19 (item 130, user 2026-12-12): the game's two general child voices on any Actor, and the rules around them.
// Pure logic, native tests cover it. The voices are known by record (Skyrim.esm MaleChild / FemaleChild), never by the word
// "child" in a name: LoreRim's "zorafairchildvoice" belongs to an adult.
//
// The firm limit has no setting, on purpose: while OStim or SexLab is installed, only Actors on a child race may have a child
// voice. Those mods keep children out by the race, so an adult with a child's voice would pass as an adult there.
namespace NPCB::ChildVoices
{
    inline constexpr std::uint32_t kMale = 0x013AE8, kFemale = 0x013AE9; // Skyrim.esm
    inline constexpr bool IsChildVoiceID(std::uint32_t skyrimLocalID) noexcept { return skyrimLocalID == kMale || skyrimLocalID == kFemale; }

    struct Case
    {
        bool childVoice = false;  // the voice asked about is one of the two
        bool childRace = false;   // the Actor is on one of Actor Builder's child races
        bool adultScenes = false; // OStim or SexLab is installed
        bool spouse = false;      // the player's spouse
        bool wedding = false;     // a wedding is being arranged and the Actor can be married
    };
    enum class Refusal { None, AdultScenes, Spouse, Wedding };
    inline constexpr Refusal Check(const Case& c) noexcept
    {
        if (!c.childVoice) { return Refusal::None; }
        if (c.adultScenes && !c.childRace) { return Refusal::AdultScenes; }
        if (c.spouse) { return Refusal::Spouse; }
        if (c.wedding) { return Refusal::Wedding; }
        return Refusal::None;
    }
    inline const char* Reason(Refusal refusal) noexcept
    {
        switch (refusal) {
        case Refusal::None: return "";
        case Refusal::AdultScenes: return "Child voices are not available for adults while OStim or SexLab is installed.";
        case Refusal::Spouse: return "Your spouse cannot get a child voice.";
        case Refusal::Wedding: return "A wedding is being arranged: no child voice for this Actor now.";
        }
        return "";
    }

    // The marriage rule: a child race OR a child voice means no marriage and no Lover; Ally (3) is the highest rank.
    inline constexpr bool CountsAsChild(bool childRace, bool childVoice) noexcept { return childRace || childVoice; }
    inline constexpr int HighestRank(bool countsAsChild) noexcept { return countsAsChild ? 3 : 4; }
}
