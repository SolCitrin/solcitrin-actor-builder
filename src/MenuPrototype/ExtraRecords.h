#pragma once
#include <string>
#include <vector>

namespace RE
{
    class BGSVoiceType;
    class TESClass;
    class TESCombatStyle;
    class TESForm;
}

// 0.7.68 (user 2026-11-16): every class, combat style and adult voice in the load order beyond Actor Builder's own lists,
// with who uses each ("Used by Delphine"). Built once at data load (main thread); read on the main thread.
namespace NPCB::Extras
{
    struct Entry
    {
        RE::TESForm* form = nullptr;
        std::string key;     // ExtraKey "@Plugin.esp|0123AB"
        std::string label;   // editor ID (powerofthree's Tweaks), else the in-game name, else the form ID
        std::string name;    // in-game name (classes); empty for styles and voices
        std::string plugin;  // the record's own plugin
        std::string users;   // "Delphine, Esbern and 3 more" (named NPCs whose record uses it)
        bool female = false; // voices
        bool creature = false; // used only by non-humanoid actors (or by nobody)
    };

    void DataLoaded();
    const std::vector<Entry>& Classes();
    const std::vector<Entry>& Styles();
    const std::vector<Entry>& Voices();   // adult voices used by humanoid NPCs only (no child or creature voices)
    const Entry* Find(const RE::TESForm* form);
    bool VoiceAllowed(const RE::BGSVoiceType* voice);
    std::string Key(const RE::TESForm* form); // ExtraKey for any record from a plugin; empty for runtime forms
    std::string UsersOf(const RE::TESForm* form); // 0.7.73: "Delphine, Esbern and 3 more" for any voice type; "" if none
    // Labels and voices for the menu, sent once per opening: {"on":{..},"classes":[[key,label],..],"styles":[[key,label,creature],..],
    // "voices":[{"key":..,"label":..,"female":..,"users":..}]}.
    std::string MenuJson();
}
