#include "ActorLabel.h"
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "CopyNpc.h"
#include "CopyNpcGame.h"
#include "ClassCatalog.h"
#include "CombatStyleCatalog.h"
#include "VoiceCatalog.h"
#include "ExtraRecords.h"
#include "PrismaProtocol.h"
#include "Presets.h"
#include "AppearancePersistence.h"
#include "PresetsGame.h"
#include "Spells.h"
#include "RaceTable.h"
#include <chrono>
#include <cstring>
#include <format>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

// 0.7.43 Copy NPC, game side (docs/PLAN-081-COPY-NPC.md). Reads the target only: the source NPC is never changed.
// All functions except the crosshair sink run on the main thread (SKSE tasks / Prisma commands).
namespace NPCB::CopyNpc
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        std::mutex targetMutex;
        RE::FormID current = 0, last = 0; // reference under the crosshair now / the last one seen
        Clock::time_point lastSeen{};
        // 0.7.47: when the crosshair NPC was chosen (looked at), the console selection and when it was chosen (console
        // closed with it selected; there is no "selection changed" event), and whether the console is open.
        Clock::time_point lookedAt{};
        RE::FormID consoleRef = 0;
        Clock::time_point consoleAt{}; // {} = oldest: a selection the DLL did not see being made
        bool consoleOpen = false;

        long long Ms(Clock::time_point at) { return std::chrono::duration_cast<std::chrono::milliseconds>(at.time_since_epoch()).count(); }

        void Log(const std::string& message) { Startup::LogBridge(("[NPCB COPY] " + message).c_str()); }

        class CrosshairSink final : public RE::BSTEventSink<SKSE::CrosshairRefEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const SKSE::CrosshairRefEvent* event, RE::BSTEventSource<SKSE::CrosshairRefEvent>*) override
            {
                auto* ref = event ? event->crosshairRef.get() : nullptr;
                auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
                std::scoped_lock lock(targetMutex);
                if (consoleOpen) { return RE::BSEventNotifyControl::kContinue; } // 0.7.47: the console click decides
                const auto now = Clock::now();
                if (actor && actor != RE::PlayerCharacter::GetSingleton()) {
                    const auto id = actor->GetFormID();
                    if (id != current && NewLook(id == last, std::chrono::duration_cast<std::chrono::milliseconds>(now - lastSeen).count())) { lookedAt = now; }
                    current = last = id;
                    lastSeen = now;
                } else {
                    if (current) { lastSeen = now; } // the time the crosshair LEFT the NPC
                    current = 0;
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // 0.7.47: the console selection counts from the moment the console closes with it selected.
        class ConsoleSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (!event || event->menuName != RE::Console::MENU_NAME) { return RE::BSEventNotifyControl::kContinue; }
                const auto selected = RE::Console::GetSelectedRef();
                const RE::FormID id = selected ? selected->GetFormID() : 0;
                std::scoped_lock lock(targetMutex);
                consoleOpen = event->opening;
                if (!event->opening && id != consoleRef) {
                    consoleRef = id;
                    consoleAt = Clock::now();
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        RE::Actor* Usable(RE::TESObjectREFR* ref)
        {
            auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
            if (!actor || actor == RE::PlayerCharacter::GetSingleton() || actor->IsDeleted() || actor->IsDisabled() ||
                !actor->Is3DLoaded() || !actor->GetActorBase()) { return nullptr; }
            return actor;
        }

        // 0.7.47 (user 2026-11-11): the newest choice wins: the remembered crosshair NPC (still under it, or left it at
        // most rememberSeconds ago) or the console selection, whichever was chosen last. Main thread.
        RE::Actor* Target()
        {
            const auto selected = RE::Console::GetSelectedRef();
            auto* console = Usable(selected.get());
            RE::FormID id = 0;
            long long lookMs = 0, consoleMs = 0;
            {
                std::scoped_lock lock(targetMutex);
                if (current) { id = current; }
                else if (last && Clock::now() - lastSeen <= std::chrono::seconds(rememberSeconds)) { id = last; }
                lookMs = Ms(lookedAt);
                const RE::FormID consoleId = selected ? selected->GetFormID() : 0;
                if (consoleId != consoleRef) { consoleRef = consoleId; consoleAt = {}; } // made without the console closing
                consoleMs = consoleAt == Clock::time_point{} ? std::numeric_limits<long long>::min() : Ms(consoleAt);
            }
            auto* look = id ? Usable(RE::TESForm::LookupByID<RE::TESObjectREFR>(id)) : nullptr;
            return NewestChoice(look != nullptr, lookMs, console != nullptr, consoleMs) == Choice::kConsole ? console : look;
        }

        int BuilderSlot(RE::Actor* actor)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            for (int slot = 0; slot < 20 && actor && data; ++slot) {
                if (data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") == actor) { return slot; }
            }
            return -1;
        }

        std::string PluginOf(const RE::TESForm* form)
        {
            const auto* file = form ? form->GetFile(0) : nullptr;
            return file ? std::string(file->GetFilename()) : std::string{};
        }

        std::string FormText(const RE::TESForm* form)
        {
            if (!form) { return "none"; }
            const auto plugin = PluginOf(form);
            return plugin.empty() ? std::format("{:08X}", form->GetFormID()) : std::format("{} {:06X}", plugin, form->GetLocalFormID());
        }

        std::string Clean(std::string text)
        {
            for (auto& c : text) { if (static_cast<unsigned char>(c) < 32 || c == '|') { c = ' '; } }
            return text;
        }

        struct Row
        {
            std::string field, value;
            int copy = 0;      // 1 will be copied, 0 shown only
            std::string note;  // shown after the value
            int tone = 0;      // 0 plain, 1 yellow, 2 red ("not copied" / cannot be copied)
        };

        struct Readout
        {
            RE::Actor* actor = nullptr;
            std::string refHex, rawName, npcName, refusal;
            int builder = -1;
            Presets::Preset preset;
            std::vector<Row> rows;
        };

        // Everything is read from the LIVE actor and its own base object. For levelled/templated actors that base is
        // the resolved one (0xFF...): the editor base of a bandit is an empty stub (DevBench spike 2026-11-10).
        Readout Read(RE::Actor* actor)
        {
            Readout r;
            r.actor = actor;
            auto* base = actor->GetActorBase();
            auto* data = RE::TESDataHandler::GetSingleton();
            auto& p = r.preset;
            r.refHex = std::format("{:08X}", actor->GetFormID());
            r.builder = BuilderSlot(actor);
            const char* shown = actor->GetDisplayFullName();
            r.rawName = Clean(shown && *shown ? shown : (base->GetName() ? base->GetName() : ""));
            // Name-mod suffix removed on Copy only; never on an Actor (its name is the player's).
            r.npcName = r.builder >= 0 ? r.rawName : CleanName(r.rawName);
            if (r.npcName.empty()) { r.npcName = "NPC"; }
            p.npcName = Utf8Prefix(r.npcName, 64);
            r.rows.push_back({"Name", p.npcName, 1, r.npcName != r.rawName ? "(\"" + r.rawName + "\" without the name-mod tag)" : "", 0});

            const bool female = base->IsFemale();
            p.sex = female ? "Female" : "Male";
            r.rows.push_back({"Sex", p.sex, 1, "", 0});

            p.race = Presets::RaceKey(actor);
            const auto* race = actor->GetRace();
            std::string raceName = race && race->GetName() && *race->GetName() ? race->GetName() : FormText(race);
            // 0.7.95 (user 2026-11-26): a vanilla vampire NPC is copied with its vampire race ("Nord vampire").
            if (!p.race.empty()) { raceName = RaceTable::Label(RaceTable::RaceOf(p.race), raceName); }
            if (race && race->data.flags.all(RE::RACE_DATA::Flag::kChild)) { r.refusal = "Children cannot be copied."; }
            if (p.race.empty()) {
                r.rows.push_back({"Race", raceName, 0, "Race not supported: cannot be copied (only the 10 playable races and their vampire races).", 2});
                if (r.refusal.empty()) { r.refusal = "Race not supported: cannot be copied."; }
            } else {
                r.rows.push_back({"Race", raceName, 1, "", 0});
            }

            // Voice: catalog voice of the same sex, else its own (1.0.1), else the nearest generic (same sex, then race), red note.
            // The voice field itself (as the rest of NPCB reads it): GetObjectVoiceType() returned a garbage pointer on a
            // levelled bandit base and the editor-ID call on it crashed (0.7.43 crash 2026-11-10).
            auto* voice = base->voiceType;
            const Voices::Entry* voiceEntry = nullptr;
            for (const auto& e : Voices::catalog) {
                if (voice && data && e.female == female && data->LookupForm<RE::BGSVoiceType>(e.formID, e.plugin) == voice) { voiceEntry = &e; break; }
            }
            // 1.0.1 (user 2026-12-09, "always copy them, and always load them"): any other adult humanoid voice of the
            // same sex is copied as itself (an ExtraKey, as the voice page's "Show all voices" uses), switch on or off.
            const Extras::Entry* voiceExtra = voice && !voiceEntry && Extras::VoiceAllowed(voice) ? Extras::Find(voice) : nullptr;
            if (voiceExtra && (voiceExtra->female != female || voiceExtra->key.empty())) { voiceExtra = nullptr; }
            // 1.1.0-test19 (item 130): some adults have a child's voice; not copied where adults cannot have one.
            const bool childRefused = voiceEntry && Voices::IsChildKey(voiceEntry->key) && Appearance::AdultScenesInstalled();
            if (voiceEntry && !childRefused) {
                p.voice = std::string(voiceEntry->key);
                r.rows.push_back({"Voice", p.voice, 1, "", 0});
            } else if (voiceExtra) {
                p.voice = voiceExtra->key;
                r.rows.push_back({"Voice", voiceExtra->label, 1, "", 0});
            } else {
                p.voice = std::string(FallbackVoice(RaceTable::KeyOf(RaceTable::NormalOf(RaceTable::RaceOf(p.race))), female));
                const char* editor = voice ? voice->GetFormEditorID() : nullptr;
                const std::string named = editor && *editor ? editor : FormText(voice);
                if (childRefused) {
                    r.rows.push_back({"Voice", p.voice, 1, "Child voice (" + std::string(voiceEntry->key) + "): not copied, " + p.voice +
                        " picked instead. Child voices are not available for adults while OStim or SexLab is installed.", 2});
                } else { r.rows.push_back({"Voice", p.voice, 1, "Unique voice (" + named + "): not copied, " + p.voice + " picked instead.", 2}); }
            }

            // Class: the listed one, else the nearest by skill and attribute weights (user 2026-11-10).
            auto* cls = base->npcClass;
            const std::string className = cls && cls->GetName() && *cls->GetName() ? cls->GetName() : FormText(cls);
            p.cls = std::string(Classes::original);
            if (cls) {
                const Classes::Entry* exact = nullptr;
                for (const auto& e : Classes::catalog) {
                    if (data && data->LookupForm<RE::TESClass>(e.formID, "Skyrim.esm") == cls) { exact = &e; break; }
                }
                const Extras::Entry* clsExtra = exact ? nullptr : Extras::Find(cls); // 1.0.1: copied as itself
                if (clsExtra && clsExtra->key.empty()) { clsExtra = nullptr; }
                if (exact) {
                    p.cls = std::string(exact->key);
                    r.rows.push_back({"Class", className, 1, "", 0});
                } else if (clsExtra) {
                    p.cls = clsExtra->key;
                    r.rows.push_back({"Class", className, 1, "", 0});
                } else {
                    std::array<std::uint8_t, 18> skills{};
                    std::array<std::uint8_t, 3> attributes{cls->data.attributeWeights.health, cls->data.attributeWeights.magicka, cls->data.attributeWeights.stamina};
                    static_assert(sizeof(cls->data.skillWeights) == 18);
                    std::memcpy(skills.data(), &cls->data.skillWeights, 18);
                    std::vector<std::pair<std::array<std::uint8_t, 18>, std::array<std::uint8_t, 3>>> candidates;
                    for (const auto& e : Classes::catalog) { candidates.push_back({e.skills, e.attributes}); }
                    const auto& nearest = Classes::catalog[NearestClass(skills, attributes, candidates)];
                    p.cls = std::string(nearest.key);
                    r.rows.push_back({"Class", className, 1, "Class not in Actor Builder's list: not copied, nearest listed class " + p.cls + " picked instead.", 2});
                }
            } else {
                r.rows.push_back({"Class", "none", 0, "No class: Actor Builder's original kept.", 2});
            }

            // Combat style: the listed one, else the nearest by the style's numbers.
            auto* style = base->combatStyle;
            p.style = std::string(CombatStyles::original);
            const auto numbers = [](const RE::TESCombatStyle* s) {
                std::vector<float> v(10 + 8 + 4 + 1 + 1);
                static_assert(sizeof(s->generalData) == 40 && sizeof(s->meleeData) == 32 && sizeof(s->closeRangeData) == 16 && sizeof(s->longRangeData) == 4);
                std::memcpy(v.data(), &s->generalData, 40);
                std::memcpy(v.data() + 10, &s->meleeData, 32);
                std::memcpy(v.data() + 18, &s->closeRangeData, 16);
                std::memcpy(v.data() + 22, &s->longRangeData, 4);
                v[23] = s->flags.all(RE::TESCombatStyle::FLAG::kAllowDualWielding) ? 1.f : 0.f; // 0.7.46: compared too
                return v;
            };
            if (style) {
                const CombatStyles::Entry* exact = nullptr;
                std::vector<const CombatStyles::Entry*> entries;
                std::vector<std::vector<float>> candidates;
                std::size_t passiveOnly = static_cast<std::size_t>(-1);
                for (const auto& e : CombatStyles::catalog) {
                    auto* form = data ? data->LookupForm<RE::TESCombatStyle>(e.formID, e.plugin) : nullptr;
                    if (!form) { continue; }
                    if (form == style) { exact = &e; }
                    if (e.key == "Pacifist") { passiveOnly = entries.size(); } // only for styles that barely attack
                    entries.push_back(&e);
                    candidates.push_back(numbers(form));
                }
                const Extras::Entry* styleExtra = exact ? nullptr : Extras::Find(style); // 1.0.1: copied as itself
                if (styleExtra && styleExtra->key.empty()) { styleExtra = nullptr; }
                if (exact) {
                    p.style = std::string(exact->key);
                    r.rows.push_back({"Combat style", p.style, 1, "", 0});
                } else if (styleExtra) {
                    p.style = styleExtra->key;
                    r.rows.push_back({"Combat style", styleExtra->label, 1, "", 0});
                } else if (!entries.empty()) {
                    p.style = std::string(entries[NearestStyle(numbers(style), candidates, passiveOnly)]->key);
                    r.rows.push_back({"Combat style", "own style (" + FormText(style) + ")", 1,
                        "Combat style not in Actor Builder's list: not copied, nearest listed style " + p.style + " picked instead.", 2});
                }
            } else {
                r.rows.push_back({"Combat style", "none", 0, "No combat style: Actor Builder's original kept.", 2});
            }

            // Personality (base values, like Actor Builder's Behaviour tab).
            auto* av = actor->AsActorValueOwner();
            auto pers = Personality(av->GetBaseActorValue(RE::ActorValue::kAggression), av->GetBaseActorValue(RE::ActorValue::kConfidence),
                av->GetBaseActorValue(RE::ActorValue::kMorality), av->GetBaseActorValue(RE::ActorValue::kAssistance));
            const int sourceAggression = pers[0];
            const bool capped = CapAggression(pers);
            p.aggression = pers[0]; p.confidence = pers[1]; p.morality = pers[2]; p.assistance = pers[3];
            static constexpr const char* aggression[]{"Unaggressive", "Aggressive", "Very aggressive", "Frenzied"};
            static constexpr const char* confidence[]{"Cowardly", "Cautious", "Average", "Brave", "Foolhardy"};
            static constexpr const char* morality[]{"Any crime", "Violence against enemies", "Property crime only", "No crime"};
            static constexpr const char* assistance[]{"Helps nobody", "Helps allies", "Helps friends and allies"};
            r.rows.push_back({"Personality", std::format("{} · {} · {} · {}", aggression[p.aggression], confidence[p.confidence], morality[p.morality], assistance[p.assistance]), 1,
                capped ? std::string(aggression[sourceAggression]) + " would attack you on sight: not copied, capped to Aggressive (change it on the Behaviour tab)." : "", capped ? 2 : 0});

            // Relationship rank with the player, from the NPC's relationship records (none = Acquaintance, 0).
            p.rank = 0;
            auto* playerBase = RE::PlayerCharacter::GetSingleton() ? RE::PlayerCharacter::GetSingleton()->GetActorBase() : nullptr;
            if (base->relationships && playerBase) {
                for (auto* rel : *base->relationships) {
                    if (rel && ((rel->npc1 == base && rel->npc2 == playerBase) || (rel->npc2 == base && rel->npc1 == playerBase))) {
                        p.rank = RankFromLevel(static_cast<int>(rel->level.get()));
                        break;
                    }
                }
            }
            const bool childVoice = Voices::IsChildKey(p.voice); // 1.1.0-test19: no marriage, no Lover
            const bool wasLover = childVoice && p.rank > 3;
            if (wasLover) { p.rank = 3; }
            static constexpr const char* ranks[]{"Archnemesis", "Enemy", "Foe", "Rival", "Acquaintance", "Friend", "Confidant", "Ally", "Lover"};
            r.rows.push_back({"Relationship with you", ranks[p.rank + 4], 1, wasLover ? "Lover is not available with a child voice: Ally instead." : "", wasLover ? 2 : 0});

            // Follower / marriage eligibility from the vanilla factions, stored as yes/no (never the faction).
            auto* potentialFollower = data ? data->LookupForm<RE::TESFaction>(0x5C84D, "Skyrim.esm") : nullptr;
            auto* currentFollower = data ? data->LookupForm<RE::TESFaction>(0x5C84E, "Skyrim.esm") : nullptr;
            auto* potentialMarriage = data ? data->LookupForm<RE::TESFaction>(0x19809, "Skyrim.esm") : nullptr;
            p.follower = (potentialFollower && actor->IsInFaction(potentialFollower)) ||
                (currentFollower && actor->IsInFaction(currentFollower) && actor->GetFactionRank(currentFollower, false) >= 0);
            p.marriage = !childVoice && potentialMarriage && actor->IsInFaction(potentialMarriage);
            r.rows.push_back({"Can be recruited", p.follower ? "Yes" : "No", 1, "", 0});
            r.rows.push_back({"Can be married", p.marriage ? "Yes" : "No", 1, childVoice ? "Not available with a child voice." : "", 0});

            // Spells: base list + added in game. 1.1.0-test27: an NPC spell or a power is copied as it is (both hands stay
            // both hands); any other spell becomes the tome spell of that name.
            std::vector<RE::SpellItem*> all;
            int levelled = 0;
            if (base->actorEffects) {
                for (std::uint32_t i = 0; i < base->actorEffects->numSpells; ++i) { if (base->actorEffects->spells[i]) { all.push_back(base->actorEffects->spells[i]); } }
                levelled = static_cast<int>(base->actorEffects->numlevSpells);
            }
            for (auto* s : actor->GetActorRuntimeData().addedSpells) { if (s) { all.push_back(s); } }
            std::vector<std::string> copied, notCopied, abilities;
            for (auto* s : all) {
                const char* sn = s->GetName();
                const std::string name = Clean(sn && *sn ? sn : FormText(s));
                auto* match = Spells::CatalogMatch(s);
                if (!match) { (s->GetSpellType() == RE::MagicSystem::SpellType::kSpell ? notCopied : abilities).push_back(name); continue; }
                const bool seen = std::any_of(p.spells.begin(), p.spells.end(), [&](const Presets::SpellRef& x) {
                    return x.local == match->GetLocalFormID() && x.plugin == PluginOf(match);
                });
                if (seen || PluginOf(match).empty()) { continue; }
                const char* mn = match->GetName();
                p.spells.push_back({PluginOf(match), match->GetLocalFormID(), Clean(mn && *mn ? mn : name)});
                const auto line = p.spells.back().name + (p.spells.back().name == name ? std::string{} : " (from " + name + ")");
                if (std::ranges::find(copied, line) == copied.end()) { copied.push_back(line); } // left and right hand: named once
            }
            const auto join = [](const std::vector<std::string>& v) {
                std::string text;
                for (const auto& s : v) { text += (text.empty() ? "" : ", ") + s; }
                return text;
            };
            r.rows.push_back({"Spells and powers", copied.empty() ? "none" : join(copied), 1, "", 0});
            if (!notCopied.empty()) { r.rows.push_back({"Other spells", join(notCopied), 0, "In none of Actor Builder's spell lists: not copied.", 2}); }
            if (!abilities.empty()) { r.rows.push_back({"Abilities and other powers", join(abilities), 0, "", 0}); }
            if (levelled) { r.rows.push_back({"Levelled spell lists", std::to_string(levelled), 0, "", 0}); }

            // Shown only.
            r.rows.push_back({"Level", std::to_string(actor->GetLevel()), 0, "Actor Builder levels follow yours.", 0});
            r.rows.push_back({"Survival", actor->IsEssential() ? "Essential" : actor->IsProtected() ? "Protected" : "Mortal", 0, "The copy is saved as Essential (Actor Builder's default).", 0});
            if (actor->IsDead()) { r.rows.push_back({"State", "Dead", 0, "", 0}); }
            std::vector<std::string> factions;
            int unnamed = 0;
            for (const auto& f : base->factions) {
                if (!f.faction) { continue; }
                const char* fn = f.faction->GetName();
                if (fn && *fn) { factions.push_back(Clean(fn)); } else { ++unnamed; }
            }
            r.rows.push_back({"Factions", (factions.empty() ? std::string("none named") : join(factions)) + (unnamed ? std::format(" (+{} unnamed)", unnamed) : std::string{}), 0, "Factions are not copied.", 0});

            // Source: the placed reference, else the editor base (spawned levelled NPC), else nothing.
            const RE::TESForm* origin = actor->IsDynamicForm() ? nullptr : actor;
            if (!origin) {
                if (auto* extra = actor->extraList.GetByType<RE::ExtraLeveledCreature>(); extra && extra->originalBase && !extra->originalBase->IsDynamicForm()) { origin = extra->originalBase; }
            }
            const auto plugin = PluginOf(origin);
            p.source = r.builder >= 0 ? "NPCB|" + std::to_string(r.builder) :
                std::format("Captured|{}|{:06X}|{}", plugin, origin && !plugin.empty() ? origin->GetLocalFormID() : 0u, p.npcName);
            r.rows.push_back({"Source", r.builder >= 0 ? ActorLabel(r.builder) : plugin.empty() ? "spawned in game" : plugin + std::format(" {:06X}", origin->GetLocalFormID()), 0, "", 0});

            p.face = "none";
            p.protection = 1;
            Log(std::format("Read {} '{}' base {:08X} (sex {}, race {}, voice {}, class {}, style {}, rank {}, follower {}, marriage {}, {} tome spells).",
                r.refHex, r.rawName, base->GetFormID(), p.sex, p.race.empty() ? "unsupported" : p.race, p.voice, p.cls, p.style, p.rank, p.follower, p.marriage, p.spells.size()));
            return r;
        }

        // "2026-11-10 18:30" -> "2026-11-10 18.30" (no ':' in Windows folder names).
        std::string Stamp()
        {
            auto now = Presets::Now();
            for (auto& c : now) { if (c == ':') { c = '.'; } }
            return now;
        }

        RE::Actor* Requested(const std::string& refText)
        {
            std::uint32_t id = 0;
            auto* target = Target();
            return ParseRef(refText, id) && target && target->GetFormID() == id ? target : nullptr;
        }
    }

    void DataLoaded()
    {
        static CrosshairSink sink;
        if (auto* source = SKSE::GetCrosshairRefEventSource()) {
            source->AddEventSink(&sink);
            Log("Crosshair memory registered.");
        } else {
            Log("Crosshair event source unavailable: Copy NPC falls back to the console selection.");
        }
        static ConsoleSink consoleSink;
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&consoleSink);
            Log("Console selection memory registered (the newest choice wins).");
        }
    }

    std::string TargetJson()
    {
        auto* actor = Target();
        if (!actor) { return "null"; }
        const char* shown = actor->GetDisplayFullName();
        const std::string name = shown && *shown ? shown : "NPC";
        return "{\"ref\":" + Prisma::Protocol::Quote(std::format("{:08X}", actor->GetFormID())) + ",\"name\":" + Prisma::Protocol::Quote(Clean(name)) + '}';
    }

    std::string InfoJson(const std::string& refText)
    {
        using Prisma::Protocol::Quote;
        auto* actor = Requested(refText);
        if (!actor) {
            return "{\"ok\":false,\"ref\":" + Quote(refText) + ",\"refusal\":" + Quote("That NPC is no longer under your crosshair or nearby. Look at it again and reopen the menu.") + '}';
        }
        const auto r = Read(actor);
        std::string json = "{\"ok\":true,\"ref\":" + Quote(r.refHex) + ",\"name\":" + Quote(r.npcName) + ",\"rawName\":" + Quote(r.rawName) +
            ",\"builder\":" + std::to_string(r.builder) + ",\"presetName\":" + Quote(PresetName(r.npcName, Stamp())) +
            ",\"refusal\":" + Quote(r.refusal) + ",\"rows\":[";
        for (std::size_t i = 0; i < r.rows.size(); ++i) {
            const auto& row = r.rows[i];
            json += (i ? "," : "") + std::string("{\"field\":") + Quote(row.field) + ",\"value\":" + Quote(row.value) +
                ",\"copy\":" + std::to_string(row.copy) + ",\"note\":" + Quote(row.note) + ",\"tone\":" + std::to_string(row.tone) + '}';
        }
        return json + "]}";
    }

    std::string Capture(const std::string& refText)
    {
        auto* actor = Requested(refText);
        if (!actor) { return "That NPC is no longer under your crosshair or nearby. Nothing saved."; }
        auto r = Read(actor);
        if (!r.refusal.empty()) { return r.npcName + ": " + r.refusal + " Nothing saved."; }
        r.preset.saved = Presets::Now();
        const auto stamp = Stamp();
        const auto name = r.npcName;
        return Presets::SaveCaptured(r.preset, [&](int n) { return PresetName(name, stamp, n); });
    }
}
