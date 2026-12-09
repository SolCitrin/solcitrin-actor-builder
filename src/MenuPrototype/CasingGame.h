#pragma once
#include <string>
#include <string_view>

namespace RE { class Actor; }

// 0.7.57 name casing, game side (Casing.cpp). The rule itself is Casing.h.
namespace NPCB::Casing
{
    void Initialize();                       // 0.7.75: SKSE co-save for the names Actor Builder gave (exact spelling)
    void Loaded();                           // 0.7.75: after a save loads, puts those spellings back (main thread task)
    void DataLoaded();                       // race names as the game records spell them (read in C++)
    void Remember(const std::string& name);  // a spelling Actor Builder knows is right (preset names, typed names)
    // 0.7.78: right before Actor Builder renames an NPC (rename, Load NPC): the spelling to give back in the top-left
    // message the rename shows in Papyrus, before CheckName runs (full LoreRim 2026-11-22: it said "delphine").
    void Expect(int slot, const std::string& wanted);
    // Any thread: corrects `text` with the 20 NPCs' live names (read now, in C++), the race names and the
    // remembered spellings.
    std::string FixNow(std::string_view text);
    // After Actor Builder set an NPC's name to `wanted` (rename, Load NPC): logs whether the game kept the spelling and,
    // when only the case differs, puts it right from C++ (0.7.75: next frame, main thread). Returns the NPC's name afterwards.
    std::string CheckName(int slot, const std::string& wanted);
}
