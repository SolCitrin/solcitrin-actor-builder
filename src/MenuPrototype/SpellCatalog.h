#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

// 0.7.19 spells: game-independent helpers for the tome catalog (unit-tested natively).
// The catalog itself is built in Spells.cpp from every BOOK with "Teaches Spell".
namespace NPCB::SpellCatalog
{
    // Actor value numbers of the five magic schools (CommonLib RE::ActorValue).
    inline std::string_view SchoolName(int actorValue)
    {
        switch (actorValue) {
        case 18: return "Alteration";
        case 19: return "Conjuration";
        case 20: return "Destruction";
        case 21: return "Illusion";
        case 22: return "Restoration";
        default: return "Other";
        }
    }

    // Spell level as the game names it, from the costliest effect's Minimum Skill Level.
    inline std::string_view LevelName(int minimumSkill)
    {
        if (minimumSkill >= 100) { return "Master"; }
        if (minimumSkill >= 75) { return "Expert"; }
        if (minimumSkill >= 50) { return "Adept"; }
        if (minimumSkill >= 25) { return "Apprentice"; }
        return "Novice";
    }

    // Magic effect archetypes (RE::EffectArchetypes::ArchetypeID numbers) the combat AI has no
    // caster behaviour for: utility spells NPCs rarely or never cast in a fight. Marked, never hidden.
    // 2026-11-07 research: the AI has 14 caster classes (Offensive, Restore, Summon, Cloak, Ward,
    // Light, Invisibility, Paralyze, Reanimate, Stagger, Disarm, BoundItem, TargetEffect, Script).
    inline bool AiUnlikely(int archetype)
    {
        switch (archetype) {
        case 6:   // Calm
        case 7:   // Demoralize
        case 8:   // Frenzy
        case 15:  // Lock
        case 16:  // Open
        case 19:  // Detect Life
        case 20:  // Telekinesis
        case 23:  // Soul Trap
        case 24:  // Turn Undead
        case 25:  // Guide (Clairvoyance)
            return true;
        default:
            return false;
        }
    }

    // 0.7.65 spell types (user 2026-11-15: filter the spell list by what a spell does). Bits, so a spell with several
    // effects can carry several types. From one magic effect's archetype (RE::EffectArchetypes::ArchetypeID), its
    // primary actor value, its resist value and its Hostile / Detrimental flags. Cloaks also take their cloak spell's
    // types (Spells.cpp). Anything not recognised is Utility.
    enum Type : int { kFire = 1, kFrost = 2, kShock = 4, kDamage = 8, kHealing = 16, kSummon = 32, kWard = 64, kBuff = 128,
        kControl = 256, kUtility = 512 };
    inline int EffectTypes(int archetype, int primaryAV, int resistAV, bool hostile, bool detrimental)
    {
        switch (archetype) {
        case 10: case 17: case 18: case 22: return kSummon;                 // command summoned, bound weapon, summon, reanimate
        // 0.7.90 (fix A, user chose A + B + C 2026-11-25): Stagger (33) is not "Calm, fear, frenzy & paralysis": it
        // made Thundercrack's "Thunderstruck" and Requiem's impact stagger control spells. It falls to Utility.
        case 6: case 7: case 8: case 9: case 21: case 24: case 30: case 42:
            return kControl;                                                 // calm, fear, frenzy, disarm, paralysis, turn undead, concussion, banish
        case 3: case 27: case 28: case 29: return kHealing;                 // cures
        case 11: case 14: case 36: case 37: case 38: case 39: case 41: case 44: case 46:
            return kBuff;                                                    // invisibility, night eye, slow time, rally, ...
        case 0: case 1: case 4: case 5: case 31: case 32: case 34: case 35: case 40: break; // value changes, script, cloak, hazard
        default: return kUtility;                                            // light, lock, open, detect life, telekinesis, ...
        }
        if (primaryAV == 63) { return kWard; }                              // Ward Power
        const int element = resistAV == 41 ? kFire : resistAV == 43 ? kFrost : resistAV == 42 ? kShock : 0;
        if (hostile || detrimental) { return element ? element : kDamage; }
        if (archetype == 35 || archetype == 40) { return element ? element : kBuff; }
        const bool pool = primaryAV == 24 || primaryAV == 25 || primaryAV == 26; // health, magicka, stamina
        if (pool && archetype != 34) { return kHealing; }                    // restore (34 = fortify maximum: a buff)
        if (primaryAV < 0 || primaryAV >= 0xFF) { return kUtility; }
        return kBuff;
    }

    // 0.7.79 modded spell types (docs/DESIGN-SPELL-TYPES.md, options A + B; user chose "Yes, as recommended" 2026-11-22).
    // Same rule as tools/spell-type-scan.py "B_keywords" (keep the two in step).
    // Vanilla magic effect keywords (Skyrim.esm), as bits; Spells.cpp looks the keyword forms up once.
    enum Keyword : int { kKwDamageFire = 1, kKwDamageFrost = 2, kKwDamageShock = 4, kKwRestoreHealth = 8, kKwInfluence = 16,
        kKwInfluenceFear = 32, kKwInfluenceCharm = 64, kKwInfluenceFrenzy = 128, kKwTurnUndead = 256, kKwSummonFire = 512,
        kKwSummonFrost = 1024, kKwSummonShock = 2048, kKwSummonUndead = 4096, kKwSummonFamiliar = 8192 };
    // Skyrim.esm form IDs of those keywords, in bit order.
    inline constexpr std::uint32_t kKeywordForms[14] = {0x01CEAD, 0x01CEAE, 0x01CEAF, 0x01CEB0, 0x078098, 0x0424E0, 0x0424EE,
        0x0C44B6, 0x0BD83F, 0x024823, 0x024829, 0x02482A, 0x02482B, 0x1091CF};

    // B: what an effect's keywords say. Plain MagicInfluence only on a Hostile effect (it is also on ally buffs such as
    // Rally). MagicParalysis / MagicSlow are left out on purpose (Requiem puts them on ordinary frost and poison spells).
    inline int KeywordTypes(int keywords, bool hostile)
    {
        int t = 0;
        if (keywords & kKwDamageFire) { t |= kFire; }
        if (keywords & kKwDamageFrost) { t |= kFrost; }
        if (keywords & kKwDamageShock) { t |= kShock; }
        if (keywords & (kKwInfluenceFear | kKwInfluenceCharm | kKwInfluenceFrenzy | kKwTurnUndead)) { t |= kControl; }
        if ((keywords & kKwInfluence) && hostile) { t |= kControl; }
        if (keywords & kKwRestoreHealth) { t |= kHealing; }
        if (keywords & (kKwSummonFire | kKwSummonFrost | kKwSummonShock | kKwSummonUndead | kKwSummonFamiliar)) { t |= kSummon; }
        return t;
    }

    // 0.7.90 one effect's keyword types (fixes B + C, user 2026-11-25; tools/spell-type-scan.py keyword_types_0790):
    // B: a hidden effect's keywords add no control type (Requiem adds hidden Fear / Paralyze / Stagger perk extras to
    //    destruction spells: Unbounded Flames, Elemental Blast...).
    // C: on an effect that names a resistance (41 fire, 42 shock, 43 frost, 44 magic), the resistance wins: an element
    //    keyword counts only when it agrees with it. Magic Resist = none (Expel Shade: absorb, Magic Resist, an
    //    author's MagicDamageFrost keyword -> Damage); Resist Shock + MagicDamageShock = Shock (Lightning Cascade);
    //    Resist Frost + MagicDamageShock = none (Requiem's hidden "taper" effect on Sparks). An element keyword on an
    //    effect with no resistance still counts (Encase In Nightmare).
    inline int EffectKeywordTypes(int keywords, bool hostile, bool hidden, int resistAV)
    {
        int t = KeywordTypes(keywords, hostile);
        if (hidden) { t &= ~kControl; }
        if (resistAV >= 41 && resistAV <= 44) {
            const int agrees = resistAV == 41 ? kFire : resistAV == 42 ? kShock : resistAV == 43 ? kFrost : 0;
            t &= ~((kFire | kFrost | kShock) & ~agrees);
        }
        return t;
    }

    // A, first fix: an element from the resist value counts even when the effect is not flagged Hostile (Frozen Orb), for
    // value change / script / hazard archetypes. types = EffectTypes (cloak followed).
    inline int RuleTypes(int types, int archetype, int resistAV)
    {
        const int element = resistAV == 41 ? kFire : resistAV == 43 ? kFrost : resistAV == 42 ? kShock : 0;
        const bool kind = archetype == 0 || archetype == 1 || archetype == 5 || archetype == 31 || archetype == 32 || archetype == 34 || archetype == 40;
        if (element && (types & (kUtility | kDamage)) && kind) { return (types & ~(kUtility | kDamage)) | element; }
        return types;
    }

    // B: a value change on Fame (60) or Infamy (61) is a dummy number other effects read (Requiem, Apocalypse), not damage.
    inline bool DummyEffect(int archetype, int primaryAV)
    {
        return (archetype == 0 || archetype == 5 || archetype == 34) && (primaryAV == 60 || primaryAV == 61);
    }

    // A, second fix: Utility only when nothing else was found.
    inline int Tidy(int bits) { return (bits & ~kUtility) ? (bits & ~kUtility) : (bits ? bits : static_cast<int>(kUtility)); }

    // One effect of a spell, as the catalog reads it. types = EffectTypes (cloak followed); keywords = Keyword bits.
    struct EffectFacts
    {
        int types = 0;
        int archetype = 0;
        int primaryAV = -1;
        int resistAV = -1;
        bool hostile = false;
        bool hidden = false; // "hide in UI": its rule types don't count, its keywords do (0.7.90: but never as control)
        int keywords = 0;
    };

    // 0.7.91 (0.7.90 side effects, docs/DESIGN-SPELL-TYPES.md; tools/spell-type-scan.py F_0791 keeps in step):
    // the element keywords of an effect, as type bits.
    inline int KeywordElements(int keywords)
    {
        return ((keywords & kKwDamageFire) ? kFire : 0) | ((keywords & kKwDamageFrost) ? kFrost : 0) | ((keywords & kKwDamageShock) ? kShock : 0);
    }
    // 0.7.91: on a Spawn Hazard effect (archetype 40) an element keyword decides the element, not the effect's own resist
    // value: the hazard it places does the damage (Storm Zone names Resist Frost; its keyword and its hazard say shock).
    inline int HazardElement(int archetype, int keywords, int types)
    {
        const int kw = KeywordElements(keywords);
        return archetype == 40 && kw ? (types & ~(kFire | kFrost | kShock)) | kw : types;
    }
    // 0.7.91: a visible Stagger effect (archetype 33) is "Calm, fear, frenzy & paralysis" when it is the spell's main
    // effect, i.e. nothing else gave the spell a type (Telekinetic Disarm, Tharn's Prison, Banish Living, Thrumming Stone,
    // Nature's Fury). Beside a damage or element type it stays out, as 0.7.90's fix A chose (Thundercrack: Shock).
    inline int MainStagger(int bits, bool visibleStagger) { return bits == kUtility && visibleStagger ? static_cast<int>(kControl) : bits; }

    // A spell's type bits from all its effects (never 0: Utility when nothing was found).
    template <class Range>
    inline int SpellTypes(const Range& effects)
    {
        int rules = 0, rulesB = 0, keywords = 0;
        bool stagger = false;
        for (const EffectFacts& e : effects) {
            if (!e.hidden) {
                const int r = HazardElement(e.archetype, e.keywords, RuleTypes(e.types, e.archetype, e.resistAV));
                rules |= r;
                if (!DummyEffect(e.archetype, e.primaryAV)) { rulesB |= r; }
                stagger = stagger || e.archetype == 33;
            }
            keywords |= EffectKeywordTypes(e.keywords, e.hostile, e.hidden, e.resistAV);
            if (e.archetype == 40) { keywords |= KeywordElements(e.keywords); } // 0.7.91, as HazardElement
        }
        const int combined = rulesB | keywords;
        return MainStagger(Tidy((combined & ~kUtility) ? combined : rules), stagger);
    }

    // ---- 1.1.0-test27 NPC spells and powers (DESIGN-NPC-SPELLS, approved 2026-12-13) ----
    // The hand a spell is made for, from its equip slot (Skyrim.esm EQUP records).
    enum class Hand : int { kNone = 0, kLeft = 1, kRight = 2, kEither = 3, kBoth = 4 };
    inline Hand HandOf(std::uint32_t equipSlot)
    {
        switch (equipSlot) {
        case 0x13F42: return Hand::kRight;
        case 0x13F43: return Hand::kLeft;
        case 0x13F44: return Hand::kEither;
        case 0x13F45: return Hand::kBoth;
        default: return Hand::kNone; // voice, none
        }
    }
    // The short code the menu gets: L, R, E (one version, fits either hand), B (two-handed), "" (no hand).
    inline std::string_view HandCode(Hand hand)
    {
        switch (hand) {
        case Hand::kLeft: return "L";
        case Hand::kRight: return "R";
        case Hand::kEither: return "E";
        case Hand::kBoth: return "B";
        default: return "";
        }
    }
    inline std::string_view HandLabel(Hand hand)
    {
        switch (hand) {
        case Hand::kLeft: return "left hand";
        case Hand::kRight: return "right hand";
        case Hand::kEither: return "left or right hand";
        case Hand::kBoth: return "both hands";
        default: return "";
        }
    }

    // One spell record behind a row (same name and main effect): its hand, how many people and creatures hold it.
    struct Version
    {
        Hand hand = Hand::kNone;
        int people = 0, creatures = 0;
        std::uint32_t formID = 0;
    };
    // Which records a row offers (indices into its versions, -1 = none): a left and a right one together, or one alone.
    struct Offer
    {
        int left = -1, right = -1, single = -1;
        bool creature = false; // no person holds any version
        int Main() const { return single >= 0 ? single : right; }
    };
    // Records people hold come before records only creatures hold; then the most holders; then the lowest form ID. A left
    // and a right version together win; else one that fits either hand; else the only hand there is; else two-handed; else
    // one without a hand.
    inline Offer ChooseVersions(const std::vector<Version>& versions)
    {
        Offer offer;
        offer.creature = true;
        for (const auto& v : versions) { offer.creature = offer.creature && v.people <= 0; }
        const auto best = [&](Hand hand) {
            int found = -1;
            const auto key = [&](int i) {
                const auto& v = versions[static_cast<std::size_t>(i)];
                return std::make_tuple(offer.creature ? -v.creatures : -v.people, v.formID);
            };
            for (int i = 0; i < static_cast<int>(versions.size()); ++i) {
                const auto& v = versions[static_cast<std::size_t>(i)];
                if (v.hand != hand || (!offer.creature && v.people <= 0)) { continue; }
                if (found < 0 || key(i) < key(found)) { found = i; }
            }
            return found;
        };
        const int left = best(Hand::kLeft), right = best(Hand::kRight);
        if (left >= 0 && right >= 0) { offer.left = left; offer.right = right; return offer; }
        for (const int one : {best(Hand::kEither), right, left, best(Hand::kBoth), best(Hand::kNone)}) {
            if (one >= 0) { offer.single = one; break; }
        }
        return offer;
    }

    // Who has a power: races by name (people only), else how many NPCs, else how many creatures.
    inline std::string UsedBy(const std::set<std::string>& races, int npcs, int creatures)
    {
        if (!races.empty()) {
            std::string text = "used by ";
            int n = 0;
            for (const auto& race : races) {
                if (n == 3) { return text + " and " + std::to_string(races.size() - 3) + " more"; }
                text += (n++ ? ", " : "") + race;
            }
            return text;
        }
        if (npcs > 0) { return "used by " + std::to_string(npcs) + (npcs == 1 ? " NPC" : " NPCs"); }
        return "used by " + std::to_string(creatures) + (creatures == 1 ? " creature" : " creatures");
    }

    // ---- 1.1.0-test29 (roadmap 143-145; tools/spell-clarity-survey.py keeps the same rules) ----
    // The damage part of a cloak ("Frost Cloak Freeze"): the spell a Cloak effect fires, not one to cast. One made for a
    // certain hand is a spell NPCs cast themselves that a cloak borrows (the vampires' left-hand drain): it stays listed.
    inline bool CloakPart(bool firedByCloak, Hand hand)
    {
        return firedByCloak && hand != Hand::kLeft && hand != Hand::kRight && hand != Hand::kBoth;
    }

    // How long a spell lasts. counts = the effect is visible and does something (not a line of text with magnitude 0).
    struct DurationFact
    {
        bool counts = false;
        std::uint32_t seconds = 0;
    };
    struct Lasting
    {
        std::uint32_t seconds = 0; // the longest; 0 = nothing worth a line (instant, or a single second)
        bool upTo = false;         // some of its effects end earlier
    };
    template <class Range>
    inline Lasting LastsFor(const Range& effects)
    {
        Lasting out;
        for (const DurationFact& e : effects) { if (e.counts && e.seconds > out.seconds) { out.seconds = e.seconds; } }
        if (out.seconds < 2) { return {}; }
        for (const DurationFact& e : effects) { out.upTo = out.upTo || (e.counts && e.seconds != out.seconds); }
        return out;
    }

    // Conditions of an effect, reduced to what "only works in combat" needs.
    enum class Asks : int { kOther = 0, kInCombat = 1, kIsPlayer = 2 };
    struct ConditionFact
    {
        bool orNext = false; // the game's OR flag: joined with the next condition (OR binds before AND)
        Asks asks = Asks::kOther;
    };
    // Does this comparison pass only when the function says yes? op: 0 ==, 1 !=, 2 >, 3 >=, 4 <, 5 <=.
    inline bool TrueWhenYes(int op, float value)
    {
        const auto passes = [&](float x) {
            switch (op) {
            case 0: return x == value;
            case 1: return x != value;
            case 2: return x > value;
            case 3: return x >= value;
            case 4: return x < value;
            case 5: return x <= value;
            default: return false;
            }
        };
        return passes(1.0f) && !passes(0.0f);
    }
    // True when the conditions hold for an NPC in combat only: one OR group asks nothing but "in combat" (and "is it the
    // player", which an Actor never is).
    template <class Range>
    inline bool CombatOnly(const Range& conditions)
    {
        bool combat = false, other = false;
        for (const ConditionFact& c : conditions) {
            combat = combat || c.asks == Asks::kInCombat;
            other = other || c.asks == Asks::kOther;
            if (c.orNext) { continue; }
            if (combat && !other) { return true; }
            combat = other = false;
        }
        return combat && !other; // the last condition carried the OR flag
    }

    // "Active effects": may Actor Builder end this running effect? Only one that came from a spell, a power, a shout or a
    // scroll and runs out by itself. Never: always-on effects (race, perks, gear, Requiem, the Actor's own abilities),
    // diseases, potions, poisons and enchantments; nor the effect that keeps a raised or commanded one going (ending it
    // kills that Actor) or a werewolf / vampire lord form. Numbers: RE::MagicSystem::SpellType and CastingType,
    // RE::EffectArchetypes::ArchetypeID (asserted in Spells.cpp).
    inline bool Clearable(int spellType, int castingType, int archetype, float duration)
    {
        const bool cast = spellType == 0 || spellType == 2 || spellType == 3 || spellType == 11 || spellType == 13;
        const bool keeps = archetype == 10 || archetype == 22 || archetype == 36 || archetype == 46;
        return cast && castingType != 0 && !keeps && std::isfinite(duration) && duration > 0.0f;
    }
    // Whole seconds an effect still has; one that is stuck past its end stays listed with 0.
    inline int SecondsLeft(float duration, float elapsed)
    {
        const float left = duration - elapsed;
        return !std::isfinite(left) || left <= 0.0f ? 0 : static_cast<int>(std::ceil(std::min(left, 2.0e9f)));
    }

    // Number as the game prints it in a description: rounded, no decimals.
    inline std::string Number(float value)
    {
        if (!std::isfinite(value)) { return "0"; }
        return std::to_string(static_cast<long long>(std::lround(value)));
    }

    // Fills a magic effect description the way the spell menu does: <mag>, <dur> and <area>
    // become the effect's numbers; any other <...> tag is dropped. Text is capped (UI only).
    inline std::string Describe(std::string_view text, float magnitude, std::uint32_t duration, std::uint32_t area)
    {
        std::string out;
        for (std::size_t i = 0; i < text.size() && out.size() < 600; ++i) {
            if (text[i] != '<') { out += text[i]; continue; }
            const auto end = text.find('>', i);
            if (end == std::string_view::npos || end - i > 40) { out += text[i]; continue; }
            std::string tag(text.substr(i + 1, end - i - 1));
            for (auto& c : tag) { if (c >= 'A' && c <= 'Z') { c = static_cast<char>(c - 'A' + 'a'); } }
            if (tag == "mag") { out += Number(magnitude); }
            else if (tag == "dur") { out += std::to_string(duration); }
            else if (tag == "area") { out += std::to_string(area); }
            i = end;
        }
        // Collapse runs of spaces left by dropped tags.
        std::string collapsed;
        for (const char c : out) {
            if (c == ' ' && !collapsed.empty() && collapsed.back() == ' ') { continue; }
            collapsed += c;
        }
        while (!collapsed.empty() && collapsed.back() == ' ') { collapsed.pop_back(); }
        return collapsed;
    }

    // Menu command payload: an 8-digit hex runtime form ID ("0001C789"). Strict.
    inline bool ParseFormID(std::string_view text, std::uint32_t& formID)
    {
        if (text.size() != 8) { return false; }
        std::uint32_t value = 0;
        for (const char c : text) {
            value <<= 4;
            if (c >= '0' && c <= '9') { value |= static_cast<std::uint32_t>(c - '0'); }
            else if (c >= 'A' && c <= 'F') { value |= static_cast<std::uint32_t>(c - 'A' + 10); }
            else if (c >= 'a' && c <= 'f') { value |= static_cast<std::uint32_t>(c - 'a' + 10); }
            else { return false; }
        }
        if (value == 0) { return false; }
        formID = value;
        return true;
    }

    // One exclusion line: "Plugin.esp|0x012345" or "Plugin.esp|012345" (local form ID, the
    // spell's or the tome's). '#' starts a comment. Returns false for blank/comment/invalid lines.
    inline bool ParseExclusion(std::string_view line, std::string& plugin, std::uint32_t& localID)
    {
        const auto hash = line.find('#');
        if (hash != std::string_view::npos) { line = line.substr(0, hash); }
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) { line.remove_prefix(1); }
        while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r')) { line.remove_suffix(1); }
        const auto bar = line.find('|');
        if (bar == std::string_view::npos || bar == 0) { return false; }
        auto id = line.substr(bar + 1);
        if (id.size() > 2 && id[0] == '0' && (id[1] == 'x' || id[1] == 'X')) { id.remove_prefix(2); }
        if (id.empty() || id.size() > 8) { return false; }
        std::uint32_t value = 0;
        for (const char c : id) {
            value <<= 4;
            if (c >= '0' && c <= '9') { value |= static_cast<std::uint32_t>(c - '0'); }
            else if (c >= 'A' && c <= 'F') { value |= static_cast<std::uint32_t>(c - 'A' + 10); }
            else if (c >= 'a' && c <= 'f') { value |= static_cast<std::uint32_t>(c - 'a' + 10); }
            else { return false; }
        }
        plugin = std::string(line.substr(0, bar));
        // A full light-plugin ID as xEdit shows it (FExxxyyy) keeps only its 12-bit local part,
        // matching TESForm::GetLocalFormID(); anything else keeps 24 bits.
        localID = id.size() == 8 && (value >> 24) == 0xFE ? (value & 0xFFF) : (value & 0x00FFFFFF);
        return true;
    }
}
