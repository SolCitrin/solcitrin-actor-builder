#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// 0.7.81 (user 2026-11-23: "the game loads, it has the same looks as before. That's it."): a fingerprint of the look
// Actor Builder gave an Actor (what RaceMenu's preset apply writes into the NPC record in memory: head parts, face
// sliders and presets, weight, hair colour). Taken right after Actor Builder's own apply; compared when the game saves.
// If another tool changed the look since, Actor Builder stops restoring its own look at load. Pure C++ (native tests).
namespace NPCB::Looks
{
    struct Fingerprint
    {
        bool valid = false;
        std::vector<std::uint32_t> parts;    // the record's head parts (form IDs, sorted)
        std::vector<std::uint32_t> overlays; // head-part overlays, if the record has them (sorted)
        std::uint32_t hairColor = 0;
        bool faceData = false;
        std::array<int, 19> morphs{};        // face sliders, in thousandths
        std::array<int, 4> presets{};        // nose / eyes / mouth / brows preset numbers
        int weight = 0;                      // in thousandths
    };

    inline int Thousandths(float value) { return std::isfinite(value) ? static_cast<int>(std::lround(value * 1000.0F)) : 0; }

    inline void Sort(std::vector<std::uint32_t>& ids) { std::sort(ids.begin(), ids.end()); }

    // "" = the same look; otherwise what differs, for the log ("head parts, face sliders").
    inline std::string Differences(const Fingerprint& before, const Fingerprint& now)
    {
        std::string text;
        const auto add = [&](const char* what) { text += (text.empty() ? "" : ", ") + std::string(what); };
        if (before.parts != now.parts || before.overlays != now.overlays) { add("head parts"); }
        if (before.hairColor != now.hairColor) { add("hair colour"); }
        if (before.faceData != now.faceData || before.morphs != now.morphs) { add("face sliders"); }
        if (before.presets != now.presets) { add("face presets"); }
        if (before.weight != now.weight) { add("weight"); }
        return text;
    }

    // 0.7.82 (0.7.81 test, docs/BATCH-0781-TESTING.md Part 1 step 3): right after Actor Builder's Reset (its original look),
    // NPA's "Revert to vanilla" changed only the hair colour (and the skin tone, which this fingerprint does not hold).
    // That is still Actor Builder's original look, so it never counts as another tool's. Every other difference does.
    inline bool ChangedByOtherTool(const Fingerprint& own, bool ownIsOriginal, const Fingerprint& now)
    {
        const auto differs = Differences(own, now);
        return !differs.empty() && !(ownIsOriginal && differs == "hair colour");
    }

    // 0.7.82 Reset pop-ups: the NPA note shows only when NPA is installed and Actor Builder cannot vouch for the look
    // (another tool changed it, or Actor Builder gave this NPC no look this session, so it cannot tell).
    inline bool ResetNeedsNpaNote(bool npaInstalled, bool flagged, bool ownKnown, bool changedNow)
    {
        return npaInstalled && (flagged || !ownKnown || changedNow);
    }

    // 0.7.92 (S2, W1): the same FACE: head parts (and overlays) and face sliders / presets. Weight and hair colour are
    // left out: the plugin's new starting face is recognised by its head parts and sliders (docs/PLAN-S2 section 2.4).
    inline bool SameFace(const Fingerprint& a, const Fingerprint& b)
    {
        return a.valid && b.valid && a.parts == b.parts && a.overlays == b.overlays && a.faceData == b.faceData &&
            a.morphs == b.morphs && a.presets == b.presets;
    }

    // 0.7.92 (S2): a short face fingerprint for NPCBMenu.log ("head parts 1A2B3C4D (6), sliders 9F8E7D6C"), so a load
    // before and after the upgrade can be compared line by line. FNV-1a over the numbers.
    inline std::uint32_t Fnv(const std::vector<std::uint32_t>& values)
    {
        std::uint32_t h = 2166136261u;
        for (const auto v : values) {
            for (int shift = 0; shift < 32; shift += 8) { h = (h ^ ((v >> shift) & 0xFFu)) * 16777619u; }
        }
        return h;
    }
    inline std::string Summary(const Fingerprint& f)
    {
        if (!f.valid) { return "no record"; }
        std::vector<std::uint32_t> parts = f.parts;
        parts.insert(parts.end(), f.overlays.begin(), f.overlays.end());
        std::vector<std::uint32_t> face;
        for (const auto m : f.morphs) { face.push_back(static_cast<std::uint32_t>(m)); }
        for (const auto p : f.presets) { face.push_back(static_cast<std::uint32_t>(p)); }
        char text[96];
        std::snprintf(text, sizeof(text), "head parts %08X (%zu), sliders %08X%s", Fnv(parts), parts.size(), Fnv(face),
            f.faceData ? "" : " (no face data)");
        return text;
    }

    // Co-save record (0.7.81, version 1): 20 bytes, 1 = "another tool changed this NPC's look after Actor Builder's".
    inline constexpr std::uint32_t kRecord = 'LOOK', kVersion = 1;
    // 0.7.82: a second record (older DLLs skip it): 20 bytes, 1 = "Actor Builder's look for this NPC is its original one
    // (given by Reset)", so the hair-colour rule above still holds after a reload.
    inline constexpr std::uint32_t kOriginalRecord = 'LKOR', kOriginalVersion = 1;
}
