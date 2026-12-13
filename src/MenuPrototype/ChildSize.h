#pragma once

#include <chrono>
#include <cmath>
#include <cstdint>

// 1.1.0-test15 (item 124): the rules of the child size check (ChildCombat.cpp SizeCheck), without game types, so the
// native tests can run them. One call per child and check (every 3 seconds).
//
// Where a wrong size comes from (SkyrimSE 1.6.1170, read in the game code 2026-12-11): furniture with the RaceToScale
// keyword (lean spots) shows its user at size 1.0. An Actor already in such a spot when its area loads gets that size
// written into its own reference scale: 100 / 0.8 = 125% on a child, 100 / 1.03 = 97% on a Nord. Leaving the spot puts
// the old value back, but only when the game runs its leave code and still has the old value. If not, the child stays at
// adult size, and the reference scale is saved, so it stays so for good. `setscale` in the console writes the same value.
//
// So the reference scale is checked in EVERY posture (1.0.2-test14 skipped a child in furniture: test14 A5, "No shrink"),
// and putting it back is the only thing done to a child that sits. Building the 3D again or writing the root node waits
// until it stands. A child in a lean spot with a right reference scale is left alone: the game resizes it when it leaves.
namespace NPCB::ChildSize
{
    // 1.0.2-test14 (item 122): an Actor's own small height variation stays. Only more than this far off is wrong.
    inline constexpr float kTolerance = 0.10f;
    inline constexpr std::uint16_t kOwnMin = 90, kOwnMax = 110; // percent

    using Clock = std::chrono::steady_clock;

    struct State
    {
        int scaleChecks = 0;  // checks in a row with a wrong reference scale (any posture)
        int sizeChecks = 0;   // checks in a row standing, reference scale right, shown size wrong
        int step = 0;         // 1 = reference scale put back, 2 = 3D built again, 3 = root scale written
        int fixes = 0;        // since `since`
        Clock::time_point since{};
        std::uint16_t goodRefScale = 0; // the last reference scale it had while standing at the right size (co-save)
        bool noted = false;   // "waits until it stands" was logged
    };

    struct Seen
    {
        float shown = 0.0f;         // root node scale
        float expected = 0.0f;      // race height x base NPC height
        std::uint16_t refScale = 100;
        std::uint16_t cachedRef = 0; // reference scale the game keeps while its furniture resizes the Actor (0 = none)
        bool standing = true;       // not sitting, leaning, mounted or heading for furniture
    };

    enum class Act { None, Right, RightAgain, Waits, ReferenceScale, Rebuild, Root, GiveUp };

    inline bool OwnRange(std::uint16_t percent) noexcept { return percent >= kOwnMin && percent <= kOwnMax; }

    // The Actor's own reference scale: the last good one, else the one the furniture code keeps, else 100%.
    inline std::uint16_t Own(const State& s, const Seen& seen) noexcept
    {
        if (OwnRange(s.goodRefScale)) { return s.goodRefScale; }
        if (OwnRange(seen.cachedRef)) { return seen.cachedRef; }
        return 100;
    }

    inline Act Next(State& s, const Seen& seen, Clock::time_point now) noexcept
    {
        if (seen.expected <= 0.1f) { return Act::None; }
        const bool scaleWrong = !OwnRange(seen.refScale);
        const bool sizeWrong = std::abs(seen.shown / seen.expected - 1.0f) > kTolerance;
        if (!scaleWrong && !sizeWrong) {
            const bool again = s.step > 0;
            s.scaleChecks = s.sizeChecks = s.step = 0;
            s.noted = false;
            if (seen.standing && seen.cachedRef == 0) { s.goodRefScale = seen.refScale; }
            return again ? Act::RightAgain : Act::Right;
        }
        s.scaleChecks = scaleWrong ? s.scaleChecks + 1 : 0;
        s.sizeChecks = !scaleWrong && seen.standing ? s.sizeChecks + 1 : 0;
        if (!scaleWrong && !seen.standing) {
            if (s.noted) { return Act::None; }
            s.noted = true;
            return Act::Waits;
        }
        if (s.scaleChecks < 2 && s.sizeChecks < 2) { return Act::None; } // twice in a row: never during a race change
        if (s.fixes == 0 || now - s.since > std::chrono::minutes(2)) { s.fixes = 0; s.since = now; }
        if (s.fixes >= 6) {
            if (s.fixes > 6) { return Act::None; }
            ++s.fixes;
            return Act::GiveUp;
        }
        ++s.fixes;
        s.scaleChecks = s.sizeChecks = 0;
        if (scaleWrong) { s.step = 1; return Act::ReferenceScale; }
        if (s.step < 2) { s.step = 2; return Act::Rebuild; }
        s.step = 3;
        return Act::Root;
    }
}
