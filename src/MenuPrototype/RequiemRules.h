#pragma once
#include <algorithm>
#include <cstdint>
#include <cctype>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// 0.7.60 Requiem perks for Actors (user 2026-11-14, Option B in docs/PLAN-0760-REQUIEM-PERKS.md).
// Requiem Auto NPC Patcher hands Requiem's NPC perks and attribute abilities out through SPID rule files
// (*RequiemAutoPatcher*_DISTR.ini); SPID gives them once per game session, at an NPC's first load, and never
// looks again after a class or race change. Actor Builder therefore reads the same files and works out what a
// Actor with its CURRENT class and race would get. This header is pure standard C++ (native tests):
// the SPID line syntax for the fields these files use (form | string filters | form filters), and the
// keyword pass + perk/spell matching. Fields 4-7 (level, traits, count, chance) are not used by these files;
// a rule that sets any of them is skipped (counted as unsupported) rather than guessed.
// SPID semantics (source 7.3.0, LookupFilters / FormData): a filter field is a comma list; entries joined by '+'
// must all match; an entry starting with '-' excludes; '*' starts a partial (substring) match; with at least one
// positive entry, one of them must match. "NONE" or empty = no filter.
namespace NPCB::RequiemRules
{
    enum class Kind { Keyword, Perk, Spell };

    struct Filter
    {
        std::vector<std::vector<std::string>> any;  // OR of AND groups
        std::vector<std::vector<std::string>> none; // exclusions (an AND group each)
        [[nodiscard]] bool Empty() const { return any.empty() && none.empty(); }
    };

    struct Rule
    {
        Kind kind = Kind::Perk;
        std::string form;      // "0x79355~Skyrim.esm" or an editor ID
        Filter strings;
        Filter forms;
        int line = 0;
    };

    struct Parsed
    {
        std::vector<Rule> rules;
        int unsupported = 0;   // perk/spell/keyword lines with level/trait/count/chance values
        int ignored = 0;       // other SPID types (items, outfits, factions...)
    };

    inline std::string Lower(std::string_view text)
    {
        std::string out(text);
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return out;
    }

    inline std::string Trim(std::string_view text)
    {
        const auto first = text.find_first_not_of(" \t\r\n");
        if (first == std::string_view::npos) { return {}; }
        const auto last = text.find_last_not_of(" \t\r\n");
        return std::string(text.substr(first, last - first + 1));
    }

    inline std::vector<std::string> Split(std::string_view text, char separator)
    {
        std::vector<std::string> parts;
        std::size_t start = 0;
        while (true) {
            const auto at = text.find(separator, start);
            parts.push_back(Trim(text.substr(start, at == std::string_view::npos ? std::string_view::npos : at - start)));
            if (at == std::string_view::npos) { break; }
            start = at + 1;
        }
        return parts;
    }

    inline Filter ParseFilter(std::string_view field)
    {
        Filter filter;
        const auto text = Trim(field);
        if (text.empty() || Lower(text) == "none") { return filter; }
        for (const auto& entry : Split(text, ',')) {
            if (entry.empty()) { continue; }
            std::vector<std::string> group;
            bool exclude = false;
            for (auto part : Split(entry, '+')) {
                if (!part.empty() && part.front() == '-') { exclude = true; part = Trim(std::string_view(part).substr(1)); }
                if (!part.empty()) { group.push_back(part); }
            }
            if (group.empty()) { continue; }
            (exclude ? filter.none : filter.any).push_back(std::move(group));
        }
        return filter;
    }

    inline Parsed Parse(std::string_view text)
    {
        Parsed parsed;
        if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
            static_cast<unsigned char>(text[2]) == 0xBF) {
            text.remove_prefix(3);
        }
        int number = 0;
        std::size_t start = 0;
        while (start <= text.size()) {
            auto end = text.find('\n', start);
            if (end == std::string_view::npos) { end = text.size(); }
            auto line = Trim(text.substr(start, end - start));
            start = end + 1;
            ++number;
            if (const auto comment = line.find(';'); comment != std::string::npos) { line = Trim(std::string_view(line).substr(0, comment)); }
            const auto eq = line.find('=');
            if (line.empty() || eq == std::string::npos) {
                if (end == text.size()) { break; }
                continue;
            }
            const auto type = Lower(Trim(std::string_view(line).substr(0, eq)));
            Rule rule;
            rule.line = number;
            if (type == "keyword") { rule.kind = Kind::Keyword; }
            else if (type == "perk") { rule.kind = Kind::Perk; }
            else if (type == "spell") { rule.kind = Kind::Spell; }
            else { ++parsed.ignored; if (end == text.size()) { break; } continue; }
            const auto fields = Split(std::string_view(line).substr(eq + 1), '|');
            bool extra = false;
            for (std::size_t i = 3; i < fields.size(); ++i) {
                if (!fields[i].empty() && Lower(fields[i]) != "none") { extra = true; }
            }
            if (extra || fields.empty() || fields[0].empty()) { ++parsed.unsupported; if (end == text.size()) { break; } continue; }
            rule.form = fields[0];
            if (fields.size() > 1) { rule.strings = ParseFilter(fields[1]); }
            if (fields.size() > 2) { rule.forms = ParseFilter(fields[2]); }
            parsed.rules.push_back(std::move(rule));
            if (end == text.size()) { break; }
        }
        return parsed;
    }

    // What the evaluator knows about the NPC. Names are lower case: keyword editor IDs (its own, its race's and
    // those given in this pass), plus its own editor ID and name. formMatches answers a form-filter entry
    // ("0x13176~Skyrim.esm", an editor ID, or a plugin name) against the NPC, its class, race, keywords, factions.
    struct Npc
    {
        std::set<std::string> keywords;
        std::set<std::string> names;
        std::function<bool(const std::string&)> formMatches;
    };

    inline bool StringPartMatches(const std::string& part, const Npc& npc, const std::set<std::string>& given)
    {
        const bool partial = !part.empty() && part.front() == '*';
        const auto wanted = Lower(partial ? std::string_view(part).substr(1) : std::string_view(part));
        auto hit = [&](const std::set<std::string>& names) {
            if (!partial) { return names.contains(wanted); }
            return std::any_of(names.begin(), names.end(), [&](const std::string& name) { return name.find(wanted) != std::string::npos; });
        };
        return hit(npc.keywords) || hit(given) || hit(npc.names);
    }

    inline bool FilterMatches(const Filter& filter, const std::function<bool(const std::string&)>& part)
    {
        auto group = [&](const std::vector<std::string>& parts) { return std::all_of(parts.begin(), parts.end(), part); };
        if (std::any_of(filter.none.begin(), filter.none.end(), group)) { return false; }
        return filter.any.empty() || std::any_of(filter.any.begin(), filter.any.end(), group);
    }

    inline bool RuleMatches(const Rule& rule, const Npc& npc, const std::set<std::string>& given)
    {
        if (!FilterMatches(rule.strings, [&](const std::string& p) { return StringPartMatches(p, npc, given); })) { return false; }
        if (rule.forms.Empty()) { return true; }
        return FilterMatches(rule.forms, [&](const std::string& p) {
            // A form filter entry can also name a keyword the pass gave (SPID matches keywords in form filters).
            return (npc.formMatches && npc.formMatches(p)) || given.contains(Lower(p));
        });
    }

    struct Result
    {
        std::set<std::string> keywords;  // lower-case editor IDs given by Keyword rules (plus the forced ones)
        std::vector<std::string> perks;  // rule form strings, in file order, no duplicates
        std::vector<std::string> spells;
    };

    // forced = keywords the NPC is treated as having from the start (ActorRebalancedForRequiem: the keyword
    // Requiem Auto NPC Patcher would have written onto a patched NPC). Keyword rules run until nothing changes
    // (SPID sorts them by dependency; the fixpoint gives the same set), then perk and spell rules.
    inline Result Evaluate(const std::vector<Rule>& rules, const Npc& npc, const std::vector<std::string>& forced)
    {
        Result result;
        for (const auto& f : forced) { result.keywords.insert(Lower(f)); }
        for (bool changed = true; changed;) {
            changed = false;
            for (const auto& rule : rules) {
                if (rule.kind != Kind::Keyword) { continue; }
                const auto name = Lower(rule.form);
                if (result.keywords.contains(name) || npc.keywords.contains(name)) { continue; }
                if (RuleMatches(rule, npc, result.keywords)) { result.keywords.insert(name); changed = true; }
            }
        }
        for (const auto& rule : rules) {
            if (rule.kind == Kind::Keyword || !RuleMatches(rule, npc, result.keywords)) { continue; }
            auto& list = rule.kind == Kind::Perk ? result.perks : result.spells;
            if (std::find(list.begin(), list.end(), rule.form) == list.end()) { list.push_back(rule.form); }
        }
        return result;
    }

    // "0x79355~Skyrim.esm" -> {0x79355, "Skyrim.esm"}; false for an editor ID.
    inline bool SplitFormID(std::string_view text, std::uint32_t& id, std::string& plugin)
    {
        const auto tilde = text.find('~');
        if (tilde == std::string_view::npos || tilde < 3 || (text.substr(0, 2) != "0x" && text.substr(0, 2) != "0X")) { return false; }
        std::uint32_t value = 0;
        for (const char c : text.substr(2, tilde - 2)) {
            const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (digit < 0 || value > 0x0FFFFFFF) { return false; }
            value = value * 16 + static_cast<std::uint32_t>(digit);
        }
        id = value;
        plugin = Trim(text.substr(tilde + 1));
        return !plugin.empty();
    }

    // The Requiem type a class's rules give (Requiem Auto NPC Patcher's own words), from the keywords given.
    inline std::string Category(const Result& result)
    {
        if (result.keywords.contains("reqclassisbattlemage")) { return "Battle mage"; }
        if (result.keywords.contains("reqclassispuremage")) { return "Pure mage"; }
        if (result.keywords.contains("reqclassiswarrior")) { return "Warrior"; }
        return {};
    }

    // 0.7.76 (user 2026-11-19, "Guess from skills"): a class from another mod that the patcher never saw on an NPC has no
    // reqClassIs* rule, so the NPC got no Requiem type (1 perk instead of ~15). Guess the type from the class's skill
    // weights (TESClass order: 1H, 2H, archery, block, smithing, heavy, light, pickpocket, lockpicking, sneak, alchemy,
    // speech, alteration, conjuration, destruction, illusion, restoration, enchanting): weapon and armour skills vs the
    // five magic schools. Magic share up to 25% = Warrior, from 75% = Pure mage, a real mix = Battle mage. No guess when
    // the class weighs neither (crafting / thief-only classes).
    struct Guess
    {
        std::string category; // "Warrior" / "Battle mage" / "Pure mage", empty = no guess
        std::string keyword;  // the keyword Requiem's rules would have given (forced into the evaluation pass)
    };
    inline Guess GuessFromSkills(const std::uint8_t (&weights)[18])
    {
        const int combat = weights[0] + weights[1] + weights[2] + weights[3] + weights[5] + weights[6];
        const int magic = weights[12] + weights[13] + weights[14] + weights[15] + weights[16];
        if (combat + magic == 0) { return {}; }
        if (magic * 4 <= combat + magic) { return {"Warrior", "reqClassIsWarrior"}; }
        if (magic * 4 >= (combat + magic) * 3) { return {"Pure mage", "reqClassIsPureMage"}; }
        return {"Battle mage", "reqClassIsBattleMage"};
    }

    // 0.7.127 (user 2026-12-05, "Yes, before 1.0"; docs/RESEARCH-ACTOR-STATS-VS-PLAYER.md option 1): Actors keep Requiem's
    // perks and its other abilities, but not the patcher's STAT abilities (Fortify Health/Magicka/Stamina per Level and the
    // "Negative" health offsets). Those are the level growth of NPCs whose base stats the patcher flattened; an Actor's
    // base already grows with level (Actor Builder's class formula), so the two counted the growth twice.
    // Recognised by the record's effect data (read at runtime from the load order, so the same in LoreRim's Synthesis
    // override and in Requiem 6.x): an ABILITY whose every effect is a value modifier (or peak value modifier) on Health,
    // Magicka or Stamina. An ability with any other effect (armour traits, weapon damage, scripts) stays.
    // Codes as the game has them (RE::EffectSetting::Archetype, RE::ActorValue; static_assert in RequiemPerks.cpp).
    inline constexpr int kArchetypeValueModifier = 0;
    inline constexpr int kArchetypePeakValueModifier = 34;
    inline constexpr int kAvHealth = 24, kAvMagicka = 25, kAvStamina = 26;
    struct EffectFacts
    {
        int archetype = -1;   // the magic effect's archetype
        int actorValue = -1;  // its primary actor value (-1 = none)
    };
    inline bool IsStatEffect(const EffectFacts& e)
    {
        return (e.archetype == kArchetypeValueModifier || e.archetype == kArchetypePeakValueModifier) &&
            (e.actorValue == kAvHealth || e.actorValue == kAvMagicka || e.actorValue == kAvStamina);
    }
    inline bool IsStatAbility(bool ability, const std::vector<EffectFacts>& effects)
    {
        return ability && !effects.empty() && std::all_of(effects.begin(), effects.end(), IsStatEffect);
    }

    // Perk/effect descriptions: <mag> and <dur> placeholders (as the game writes them) with the given values.
    inline std::string FillPlaceholders(std::string text, const std::string& magnitude, const std::string& duration)
    {
        auto replace = [&](std::string_view tag, const std::string& value) {
            for (std::size_t at = 0; (at = Lower(text).find(tag, at)) != std::string::npos;) {
                text.replace(at, tag.size(), value);
                at += value.size();
            }
        };
        replace("<mag>", magnitude);
        replace("<dur>", duration);
        return text;
    }
}
