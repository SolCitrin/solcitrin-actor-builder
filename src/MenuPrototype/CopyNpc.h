#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

// 0.7.43 Copy NPC (docs/PLAN-081-COPY-NPC.md, spike + user decisions 2026-11-10). Pure standard C++ so the native tests
// cover it; the game side is CopyNpc.cpp.
namespace NPCB::CopyNpc
{
    // How long after the crosshair left an NPC the "Copy NPC" button still offers it.
    inline constexpr int rememberSeconds = 60;

    // 0.7.47 (user 2026-11-11): the newest choice wins, a crosshair look or a console click. Times in milliseconds on
    // one clock. crosshairRemembered: an NPC is under the crosshair or left it at most rememberSeconds ago;
    // crosshairChosen: when it was looked at; consoleChosen: when the console closed with that NPC selected (a selection
    // the DLL did not see being made counts as the oldest possible choice, the 0.7.43-0.7.46 rule).
    enum class Choice { kNone, kCrosshair, kConsole };
    inline Choice NewestChoice(bool crosshairRemembered, long long crosshairChosen, bool consoleSelected, long long consoleChosen)
    {
        if (crosshairRemembered && (!consoleSelected || crosshairChosen > consoleChosen)) { return Choice::kCrosshair; }
        return consoleSelected ? Choice::kConsole : crosshairRemembered ? Choice::kCrosshair : Choice::kNone;
    }

    // Looking at the same NPC again after a short glance away (or the crosshair coming back after the console closes)
    // is not a new choice; after more than this it is.
    inline constexpr long long relookMilliseconds = 5000;
    inline bool NewLook(bool sameNpcAsLast, long long awayMilliseconds)
    {
        return !sameNpcAsLast || awayMilliseconds > relookMilliseconds;
    }

    // Name-mod suffix removed on Copy only (user 2026-11-10): "Nimaima [Bandit]" -> "Nimaima". Only ONE trailing
    // " [...]" group, and never when nothing would be left. Actors and Save NPC never go through this.
    inline std::string CleanName(std::string name)
    {
        while (!name.empty() && name.back() == ' ') { name.pop_back(); }
        if (name.size() < 3 || name.back() != ']') { return name; }
        const auto open = name.rfind('[');
        if (open == std::string::npos || open == 0 || name[open - 1] != ' ') { return name; }
        std::string stem = name.substr(0, open);
        while (!stem.empty() && stem.back() == ' ') { stem.pop_back(); }
        return stem.find_first_not_of(' ') == std::string::npos ? name : stem;
    }

    // Cuts UTF-8 text to at most `bytes` bytes without splitting a character.
    inline std::string Utf8Prefix(const std::string& text, std::size_t bytes)
    {
        if (text.size() <= bytes) { return text; }
        std::size_t end = bytes;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) { --end; }
        return text.substr(0, end);
    }

    // Auto preset name "<name> <YYYY-MM-DD> <HH.MM>" (Windows folder names cannot hold ':'), at most 64 bytes.
    // `stamp` is "2026-11-09 20.15"; `n` > 1 adds " (n)" when that name is taken.
    inline std::string PresetName(const std::string& npcName, const std::string& stamp, int n = 1)
    {
        const std::string tail = " " + stamp + (n > 1 ? " (" + std::to_string(n) + ")" : std::string{});
        std::string stem = Utf8Prefix(npcName.empty() ? std::string("NPC") : npcName, 64 - std::min<std::size_t>(tail.size(), 60));
        while (!stem.empty() && stem.back() == ' ') { stem.pop_back(); }
        return (stem.empty() ? std::string("NPC") : stem) + tail;
    }

    // BGSRelationship level (Lover 0 ... Acquaintance 4 ... Archnemesis 8) -> Papyrus/NPCB rank 4 ... 0 ... -4.
    inline int RankFromLevel(int level) { return level < 0 || level > 8 ? 0 : 4 - level; }

    // Nearest NPCB class: skill weights first (sum of differences, then sum of squared differences), then attribute
    // weights, then catalog order.
    inline std::size_t NearestClass(const std::array<std::uint8_t, 18>& skills, const std::array<std::uint8_t, 3>& attributes,
        const std::vector<std::pair<std::array<std::uint8_t, 18>, std::array<std::uint8_t, 3>>>& candidates)
    {
        std::size_t best = 0;
        int bestSkills = std::numeric_limits<int>::max(), bestSquares = bestSkills, bestAttributes = bestSkills;
        for (std::size_t i = 0; i < candidates.size(); ++i) {
            int s = 0, q = 0, a = 0;
            for (std::size_t k = 0; k < 18; ++k) {
                const int diff = std::abs(int(skills[k]) - int(candidates[i].first[k]));
                s += diff; q += diff * diff;
            }
            for (std::size_t k = 0; k < 3; ++k) { a += std::abs(int(attributes[k]) - int(candidates[i].second[k])); }
            if (s < bestSkills || (s == bestSkills && (q < bestSquares || (q == bestSquares && a < bestAttributes)))) {
                best = i; bestSkills = s; bestSquares = q; bestAttributes = a;
            }
        }
        return best;
    }

    // Nearest NPCB combat style (0.7.46, full-LoreRim batch 2026-11-11). Input per style: CSGD offense, defense, group,
    // melee, magic, ranged, shout, unarmed, staff, avoid threat (0-9), then CSME/CSCR/CSLR (10-22, not compared), then
    // 1 if dual wielding is allowed (23). 0.7.43 summed relative differences over all 23 numbers equally, so the many
    // 1.0 defaults decided: Requiem's guard styles (offense 0.6, melee 3.4) came out Pacifist (offense 0), a melee bandit
    // VampireCaster. Now compared, weighted: what the style prefers (melee/magic/ranged/unarmed/staff, each divided by
    // the largest of them) x3, offense x2 (capped at 1.5), defense x1 (capped at 1.5), avoid threat x0.5, dual
    // wielding x0.5. passiveOnly (Pacifist) is picked only for a source that barely attacks (offense < 0.1).
    // Ties go to the earlier catalog entry. Checked against all 346 full-LoreRim styles (docs/FULL-LORERIM-SUITE-PLAN.md).
    inline constexpr float passiveOffense = 0.1f;
    inline double StyleDistance(const std::vector<float>& a, const std::vector<float>& b)
    {
        const auto at = [](const std::vector<float>& v, std::size_t i, float fallback) { return i < v.size() ? v[i] : fallback; };
        const auto shape = [&](const std::vector<float>& v) {
            std::array<double, 5> p{at(v, 3, 1.f), at(v, 4, 1.f), at(v, 5, 1.f), at(v, 7, 1.f), at(v, 8, 1.f)};
            const double top = std::max(*std::max_element(p.begin(), p.end()), 1e-6);
            for (auto& x : p) { x = std::max(x, 0.0) / top; }
            return p;
        };
        const auto sa = shape(a), sb = shape(b);
        double d = 0.0;
        for (std::size_t i = 0; i < sa.size(); ++i) { d += 3.0 * std::abs(sa[i] - sb[i]); }
        const auto capped = [&](const std::vector<float>& v, std::size_t i) { return std::min<double>(at(v, i, 1.f), 1.5); };
        d += 2.0 * std::abs(capped(a, 0) - capped(b, 0));
        d += 1.0 * std::abs(capped(a, 1) - capped(b, 1));
        d += 0.5 * std::abs(double(at(a, 9, 1.f)) - at(b, 9, 1.f));
        d += 0.5 * std::abs(double(at(a, 23, 0.f) > 0.5f) - double(at(b, 23, 0.f) > 0.5f));
        return d;
    }
    inline std::size_t NearestStyle(const std::vector<float>& source, const std::vector<std::vector<float>>& candidates,
        std::size_t passiveOnly = static_cast<std::size_t>(-1))
    {
        std::size_t best = 0;
        double bestDistance = std::numeric_limits<double>::max();
        const bool passiveSource = !source.empty() && source[0] < passiveOffense;
        for (std::size_t i = 0; i < candidates.size(); ++i) {
            if (i == passiveOnly && !passiveSource) { continue; }
            const double d = StyleDistance(source, candidates[i]);
            if (d < bestDistance - 1e-9) { best = i; bestDistance = d; }
        }
        return best;
    }

    // Generic voice for a unique one (user 2026-11-09: same sex, then the race's usual voice). All are NPCB catalog keys.
    inline std::string_view FallbackVoice(std::string_view race, bool female)
    {
        if (race == "Nord") { return female ? "FemaleNord" : "MaleNord"; }
        if (race == "DarkElf") { return female ? "FemaleDarkElf" : "MaleDarkElf"; }
        if (race == "HighElf" || race == "WoodElf") { return female ? "FemaleElfHaughty" : "MaleElfHaughty"; }
        if (race == "Orc") { return female ? "FemaleOrc" : "MaleOrc"; }
        if (race == "Khajiit") { return female ? "FemaleKhajiit" : "MaleKhajiit"; }
        if (race == "Argonian") { return female ? "FemaleArgonian" : "MaleArgonian"; }
        return female ? "FemaleEvenToned" : "MaleEvenToned"; // Breton, Imperial, Redguard, anything else
    }

    // Spell names match "close variants" (user 2026-11-10): case-insensitive, surrounding spaces ignored.
    inline bool SameSpellName(std::string_view a, std::string_view b)
    {
        const auto trim = [](std::string_view s) {
            while (!s.empty() && s.front() == ' ') { s.remove_prefix(1); }
            while (!s.empty() && s.back() == ' ') { s.remove_suffix(1); }
            return s;
        };
        a = trim(a); b = trim(b);
        return !a.empty() && a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
            return std::tolower(x) == std::tolower(y);
        });
    }

    // Personality actor values clamped to the menu's ranges (aggression 0-3, confidence 0-4, morality 0-3, assistance 0-2).
    inline std::array<int, 4> Personality(float aggression, float confidence, float morality, float assistance)
    {
        const auto at = [](float v, int high) { return std::clamp(static_cast<int>(std::lround(v)), 0, high); };
        return {at(aggression, 3), at(confidence, 4), at(morality, 3), at(assistance, 2)};
    }

    // User 2026-11-10: a copy never attacks the player on sight. Very aggressive (2) / Frenzied (3) attack anyone
    // who is not their friend (a bandit copy attacked the player); capped to Aggressive (1). True when capped.
    inline bool CapAggression(std::array<int, 4>& personality)
    {
        if (personality[0] <= 1) { return false; }
        personality[0] = 1;
        return true;
    }

    // A reference form id the menu sent back ("0001A2B3", 1-8 hex digits, not 0).
    inline bool ParseRef(std::string_view text, std::uint32_t& out)
    {
        if (text.empty() || text.size() > 8) { return false; }
        std::uint32_t value = 0;
        for (char c : text) {
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (d < 0) { return false; }
            value = value * 16 + static_cast<std::uint32_t>(d);
        }
        out = value;
        return value != 0;
    }
}
