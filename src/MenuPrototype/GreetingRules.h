#pragma once
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

// 0.7.78 (B5, user 2026-11-22: AK69ElliVoice and DLC1SeranaVoice showed no "no greetings" warning, yet an Actor
// with them could not be spoken to): can an Actor with a given voice say a greeting line? The DLL reads the
// game's greeting lines (topics of subtype Hello) and their conditions; this header is the rule, pure standard C++ so
// the native tests cover it.
//
// An Actor is nobody in particular: conditions about who the speaker is (GetIsID, GetIsReference, GetIsAliasRef,
// GetInFaction, on the speaker) and about quests (GetQuestRunning, GetStage, GetStageDone, GetVMQuestVariable) are
// taken to read 0 for it (not that character, not in that faction, that quest not at that stage). GetIsVoiceType on
// the speaker reads 1 for the voice being checked (or a list holding it), else 0. Anything else (time, place, the
// player, combat, globals) could pass at some moment, so it does not rule a line out.
namespace NPCB::Greetings
{
    // Known (0.7.78, full LoreRim Part 2): the DLL already worked the item out (the game checked it now, e.g. a global
    // or a condition on the player); `known` holds the result.
    enum class Kind : std::uint8_t { Generic, Specific, Voice, Known };
    enum class Op : std::uint8_t { kEqualTo, kNotEqualTo, kGreaterThan, kGreaterThanOrEqualTo, kLessThan, kLessThanOrEqualTo };

    struct Item
    {
        Kind kind = Kind::Generic;
        Op op = Op::kEqualTo;
        float value = 1.0F;
        bool isOR = false;          // OR with the next item (the game's own rule: OR groups bind before AND)
        const void* voice = nullptr; // Kind::Voice: the voice type or form list the condition names
        bool known = true;           // Kind::Known: the result
    };

    // Condition function IDs (CommonLibSSE FUNCTION_DATA::FunctionID; the game's own numbers).
    namespace Function
    {
        constexpr std::uint16_t kGetQuestRunning = 56, kGetStage = 58, kGetStageDone = 59, kGetIsRace = 69, kGetInFaction = 71, kGetIsID = 72,
                                kGetGlobalValue = 74, kGetIsReference = 136, kGetIsCurrentPackage = 161, kGetIsVoiceType = 426,
                                kHasKeyword = 560, kGetIsAliasRef = 566, kGetVMQuestVariable = 629;
    }

    // `onSpeaker`: the condition runs on the subject (the NPC who speaks), not on the player or another reference.
    // `global`: the comparison value is a global variable (unknown here, so the item stays Generic).
    inline Kind KindOf(std::uint16_t function, bool onSpeaker, bool global)
    {
        if (global) { return Kind::Generic; }
        using namespace Function;
        switch (function) {
        case kGetQuestRunning: case kGetStage: case kGetStageDone: case kGetVMQuestVariable: return Kind::Specific;
        case kGetIsID: case kGetIsReference: case kGetIsAliasRef: case kGetInFaction: case kGetIsCurrentPackage:
            return onSpeaker ? Kind::Specific : Kind::Generic;
        case kGetIsVoiceType: return onSpeaker ? Kind::Voice : Kind::Generic;
        default: return Kind::Generic;
        }
    }

    // 0.7.78 (Part 1 E, 2026-11-22: every voice, Serana's too, kept one Dawnguard werewolf greeting): an Actor is
    // always one of the playable races, so GetIsRace on the speaker for a race that is not playable reads 0 (Specific);
    // for a playable race it could be either (Generic).
    inline Kind RaceKind(bool onSpeaker, bool global, bool playableRace)
    {
        return global || !onSpeaker || playableRace ? Kind::Generic : Kind::Specific;
    }

    inline bool Compare(float x, Op op, float v)
    {
        switch (op) {
        case Op::kEqualTo: return x == v;
        case Op::kNotEqualTo: return x != v;
        case Op::kGreaterThan: return x > v;
        case Op::kGreaterThanOrEqualTo: return x >= v;
        case Op::kLessThan: return x < v;
        case Op::kLessThanOrEqualTo: return x <= v;
        }
        return true;
    }

    inline bool ItemPasses(const Item& item, const std::function<bool(const void*)>& voiceMatches)
    {
        switch (item.kind) {
        case Kind::Specific: return Compare(0.0F, item.op, item.value);
        case Kind::Voice: return Compare(voiceMatches && voiceMatches(item.voice) ? 1.0F : 0.0F, item.op, item.value);
        case Kind::Known: return item.known;
        default: return true;
        }
    }

    // Every AND part must pass; an OR group (items joined by isOR, plus the item after them) passes if any member does.
    inline bool CouldPass(const std::vector<Item>& items, const std::function<bool(const void*)>& voiceMatches)
    {
        bool group = false, inGroup = false;
        for (const auto& item : items) {
            group = (inGroup && group) || ItemPasses(item, voiceMatches);
            inGroup = item.isOR;
            if (!inGroup && !group) { return false; }
            if (!inGroup) { group = false; }
        }
        return !inGroup || group; // a dangling OR at the end (malformed) counts like a closed group
    }

    // True if any Voice item names this voice (a line written for it, whether or not it could pass).
    inline bool NamesVoice(const std::vector<Item>& items, const std::function<bool(const void*)>& voiceMatches)
    {
        for (const auto& item : items) { if (item.kind == Kind::Voice && voiceMatches && voiceMatches(item.voice)) { return true; } }
        return false;
    }

    // 0.7.83 (unique voices, docs/DESIGN-UNIQUE-VOICE-DIALOGUE.md): recruit lines ("Follow me. I need your help.") are read
    // with the same rule, except their follower-state conditions (PotentialFollowerFaction, CurrentFollowerFaction,
    // PotentialHireling, the PlayerFollowerCount global): those change while playing and Actor Builder sets them itself,
    // so they could pass.
    inline Kind FollowerStateKind(Kind normal, bool followerStateForm) { return followerStateForm ? Kind::Generic : normal; }

    // 0.7.83: for every candidate voice, how many lines could pass (the same answer as CouldPass per voice and line,
    // without trying every voice on every line). A voice that no Voice item of a line names sees all of them as
    // false, exactly like "no voice"; so only named voices need their own check. `matches(param, voice)`: does that
    // condition's voice parameter (a voice type, or a form list) match this candidate? Asked once per distinct parameter
    // and candidate.
    inline std::vector<int> CountPerVoice(const std::vector<std::vector<Item>>& lines, const std::vector<const void*>& candidates,
        const std::function<bool(const void* param, const void* voice)>& matches)
    {
        std::vector<int> counts(candidates.size(), 0);
        std::vector<std::pair<const void*, std::vector<std::size_t>>> named; // parameter -> candidates it matches
        const auto namedBy = [&](const void* param) -> const std::vector<std::size_t>& {
            for (const auto& entry : named) { if (entry.first == param) { return entry.second; } }
            std::vector<std::size_t> hits;
            for (std::size_t i = 0; i < candidates.size(); ++i) { if (matches(param, candidates[i])) { hits.push_back(i); } }
            named.emplace_back(param, std::move(hits));
            return named.back().second;
        };
        std::vector<char> seen(candidates.size(), 0);
        for (const auto& items : lines) {
            std::vector<std::size_t> own;
            for (const auto& item : items) {
                if (item.kind != Kind::Voice) { continue; }
                for (const auto i : namedBy(item.voice)) { if (!seen[i]) { seen[i] = 1; own.push_back(i); } }
            }
            const bool base = CouldPass(items, [](const void*) { return false; });
            if (base) { for (auto& c : counts) { ++c; } }
            for (const auto i : own) {
                seen[i] = 0;
                const void* voice = candidates[i];
                const bool pass = CouldPass(items, [&](const void* param) { return matches(param, voice); });
                if (pass != base) { counts[i] += pass ? 1 : -1; }
            }
        }
        return counts;
    }

    // 0.7.83: Actor Builder's own silent lines are for voices with none of their own (all or nothing per list: a voice
    // with the game's recruit line gets none of Actor Builder's follower lines, or the window would show them twice).
    inline bool NeedsOwnLines(int lines) { return lines <= 0; }
}
