#pragma once
#include "Presets.h"
#include <functional>
#include <string>

namespace RE { class Actor; }

// 0.7.41 NPC presets: the game side (Presets.cpp). Pure helpers and the file format are in Presets.h.
namespace NPCB::Presets
{
    void Initialize();                      // registers the NPCBAppearance preset natives
    std::string ListJson();                 // main thread: every readable preset for the Load page
    std::string Delete(const std::string& id); // moves the preset folder into Presets/.deleted; result line
    bool Exists(const std::string& id);
    std::string SexOf(const std::string& id); // "Male" / "Female", "" when unreadable
    std::string NpcNameOf(const std::string& id); // 0.7.57: the in-game name the preset gives, "" when unreadable
    // 0.7.101: the preset's Remove the vampire face (1 removed, 0 the game's; -1 = not a human, elf or orc vampire race).
    int VampireFaceOf(const std::string& id);
    // 0.7.43 Copy NPC / Rename preset (main thread).
    std::string RaceKey(RE::Actor* actor);    // menu race key of the actor's race (Skyrim.esm playable races), "" otherwise
    std::string Now();                        // "2026-11-10 18:30" (local time)
    std::string Rename(const std::string& id, const std::string& name);
    // Writes a captured preset (face "none"); nameFor(n) gives the name to try, n = 1, 2, ...; returns the result line.
    std::string SaveCaptured(Preset p, const std::function<std::string(int)>& nameFor);
}
