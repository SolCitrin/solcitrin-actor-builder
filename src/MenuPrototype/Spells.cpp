#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Spells.h"
#include "VampireExtras.h"
#include "SpellCatalog.h"
#include "PrismaProtocol.h"
#include "CopyNpc.h"
#include <algorithm>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::Spells
{
    namespace
    {
        static_assert(static_cast<int>(RE::EffectArchetypes::ArchetypeID::kCalm) == 6 &&
            static_cast<int>(RE::EffectArchetypes::ArchetypeID::kLock) == 15 &&
            static_cast<int>(RE::EffectArchetypes::ArchetypeID::kDetectLife) == 19 &&
            static_cast<int>(RE::EffectArchetypes::ArchetypeID::kTelekinesis) == 20 &&
            static_cast<int>(RE::EffectArchetypes::ArchetypeID::kSoulTrap) == 23 &&
            static_cast<int>(RE::EffectArchetypes::ArchetypeID::kGuide) == 25,
            "SpellCatalog::AiUnlikely uses these archetype numbers");
        static_assert(static_cast<int>(RE::EffectArchetypes::ArchetypeID::kCommandSummoned) == 10 &&
            static_cast<int>(RE::EffectArchetypes::ArchetypeID::kReanimate) == 22 &&
            static_cast<int>(RE::EffectArchetypes::ArchetypeID::kWerewolf) == 36 &&
            static_cast<int>(RE::EffectArchetypes::ArchetypeID::kVampireLord) == 46 &&
            static_cast<int>(RE::MagicSystem::SpellType::kSpell) == 0 && static_cast<int>(RE::MagicSystem::SpellType::kPower) == 2 &&
            static_cast<int>(RE::MagicSystem::SpellType::kLesserPower) == 3 && static_cast<int>(RE::MagicSystem::SpellType::kVoicePower) == 11 &&
            static_cast<int>(RE::MagicSystem::SpellType::kScroll) == 13 && static_cast<int>(RE::MagicSystem::CastingType::kConstantEffect) == 0,
            "SpellCatalog::Clearable uses these numbers");
        static_assert(static_cast<int>(RE::ActorValue::kAlteration) == 18 && static_cast<int>(RE::ActorValue::kRestoration) == 22);

        void Log(const std::string& message) { Startup::LogBridge(("[NPCB SPELLS] " + message).c_str()); }

        struct Entry
        {
            RE::SpellItem* spell;
            std::string name, school, level, description, plugin, tome;
            int schoolValue, minimumSkill;
            bool aiUnlikely;
            int baseCost = 0;           // 0.7.20: magicka cost before skill/perks (what the spell record says)
            bool concentration = false; // cost is per second
            int types = 0;              // 0.7.65: SpellCatalog::Type bits
            int delivery = 0;           // 0.7.65: RE::MagicSystem::Delivery (self, touch, aimed, target actor, location)
            SpellCatalog::Lasting lasts{}; // 1.1.0-test29: how long it lasts (nothing for a concentration spell)
            bool combatOnly = false;       // 1.1.0-test29: its main effect does nothing on an NPC outside combat
            SpellCatalog::Hand slot = SpellCatalog::Hand::kNone; // 1.1.0-test29: the hand it is made for (tomes: for the Hand filter)
        };

        // Base magicka cost as the record defines it: the override when the spell has one, else the sum
        // of its effects' load-time costs (the same numbers the Creation Kit shows).
        int BaseCost(const RE::SpellItem* spell)
        {
            if (spell->data.flags.all(RE::SpellItem::SpellFlag::kCostOverride)) { return spell->data.costOverride; }
            float total = 0.0f;
            for (const auto* effect : spell->effects) { if (effect) { total += effect->cost; } }
            // Whole magicka, decimals dropped like SKSE's GetEffectiveMagickaCost and the game's menus (0.7.21).
            return static_cast<int>(std::floor(total));
        }
        std::vector<Entry> catalog;
        std::unordered_map<RE::FormID, std::size_t> byID;
        // 0.7.79: the vanilla magic effect keywords that say what an effect does (SpellCatalog::kKeywordForms order).
        const RE::BGSKeyword* typeKeywords[14]{};

        int KeywordMask(const RE::EffectSetting* mgef)
        {
            int mask = 0;
            for (int i = 0; i < 14 && mgef; ++i) {
                if (typeKeywords[i] && mgef->HasKeyword(typeKeywords[i])) { mask |= 1 << i; }
            }
            return mask;
        }
        std::string catalogJson = "[]";

        // 1.1.0-test27: one row of the NPC spells or Powers list: every record with the same name and main effect.
        struct NpcEntry
        {
            Entry facts{};                               // from the offered record (the right-hand one of a pair)
            std::vector<RE::SpellItem*> records;         // every version, offered or not
            std::vector<SpellCatalog::Version> versions; // same order
            SpellCatalog::Offer offer;
            std::set<std::string> races;                 // people races that have it
            int npcs = 0, creatures = 0;                 // how many NPCs / creatures have it
            int kind = 1;                                // 1 NPC spell, 2 power, 3 lesser power
            std::string twin;                            // the tome spell with the same main effect
            bool cheaper = false;                        // ... and this one costs less
            RE::SpellItem* Record(int index) const { return index >= 0 ? records[static_cast<std::size_t>(index)] : nullptr; }
            std::string Hand() const
            {
                return offer.left >= 0 ? std::string("LR") : std::string(SpellCatalog::HandCode(versions[static_cast<std::size_t>(offer.single)].hand));
            }
        };
        std::vector<NpcEntry> npcCatalog;
        std::unordered_map<RE::FormID, std::pair<std::size_t, std::size_t>> npcByID; // any version -> its row, its place there
        std::string npcCatalogJson = "{\"spells\":[],\"powers\":[]}";
        std::unordered_set<RE::FormID> tomeTaught; // every spell any tome teaches, offered or not
        // 1.1.0-test29 (roadmap 145 a): the damage parts of cloaks, in no list. Kept, because 1.1.0-test27 and test28 could
        // teach one: Reset must still take it away.
        std::unordered_set<RE::FormID> cloakParts;

        bool InAnyCatalog(RE::FormID id) { return byID.contains(id) || npcByID.contains(id); }

        std::string Hex(RE::FormID id) { return std::format("{:08X}", id); }

        std::string PluginOf(const RE::TESForm* form)
        {
            const auto* file = form ? form->GetFile(0) : nullptr;
            return file ? std::string(file->GetFilename()) : std::string{};
        }

        // Optional user list: Data/SKSE/Plugins/NPCBuilder/SpellExclusions.txt, lines "Plugin.esp|0x012345"
        // naming a spell or a tome (local form ID). Missing file = no exclusions.
        std::set<std::pair<std::string, std::uint32_t>> LoadExclusions()
        {
            std::set<std::pair<std::string, std::uint32_t>> result;
            std::ifstream stream("Data/SKSE/Plugins/NPCBuilder/SpellExclusions.txt");
            std::string line, plugin;
            std::uint32_t id = 0;
            while (stream && std::getline(stream, line)) {
                if (SpellCatalog::ParseExclusion(line, plugin, id)) {
                    std::transform(plugin.begin(), plugin.end(), plugin.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    result.emplace(plugin, id);
                }
            }
            return result;
        }
        bool Excluded(const std::set<std::pair<std::string, std::uint32_t>>& exclusions, const RE::TESForm* form)
        {
            if (exclusions.empty() || !form) { return false; }
            auto plugin = PluginOf(form);
            std::transform(plugin.begin(), plugin.end(), plugin.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return exclusions.contains({plugin, form->GetLocalFormID()});
        }

        bool Visible(const RE::Effect* effect)
        {
            return effect && effect->baseEffect && !effect->baseEffect->data.flags.all(RE::EffectSetting::EffectSettingData::Flag::kHideInUI);
        }

        // 0.7.65: what one magic effect does, as SpellCatalog::Type bits. A cloak also takes its cloak spell's types
        // (one level: Flame Cloak is Fire).
        int TypesOf(const RE::EffectSetting* mgef, bool followCloak = true)
        {
            if (!mgef) { return 0; }
            const auto archetype = static_cast<int>(mgef->GetArchetype());
            int types = SpellCatalog::EffectTypes(archetype, static_cast<int>(mgef->data.primaryAV), static_cast<int>(mgef->data.resistVariable),
                mgef->IsHostile(), mgef->IsDetrimental());
            if (followCloak && archetype == static_cast<int>(RE::EffectArchetypes::ArchetypeID::kCloak)) {
                const auto* cloak = mgef->data.associatedForm ? mgef->data.associatedForm->As<RE::SpellItem>() : nullptr;
                int inner = 0;
                // 0.7.90 (fix B): the cloak spell's hidden effects don't count (Dull Ember's cloak spell carries
                // Requiem's hidden Fear and Slow extras: it was Fire + Frost + control, now Fire), unless all are hidden.
                int shown = 0;
                if (cloak) {
                    for (const auto* effect : cloak->effects) {
                        if (!effect || !effect->baseEffect) { continue; }
                        const int t = TypesOf(effect->baseEffect, false);
                        inner |= t;
                        if (Visible(effect)) { shown |= t; }
                    }
                }
                if (shown) { inner = shown; }
                if (inner) { types = inner; }
            }
            return types;
        }

        RE::Actor* SlotActor(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (slot < 0 || slot >= 20 || !data) { return nullptr; }
            auto* actor = data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp");
            auto* base = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp");
            return actor && base && actor->GetActorBase() == base ? actor : nullptr;
        }

        bool Added(RE::Actor* actor, const RE::SpellItem* spell)
        {
            for (auto* known : actor->GetActorRuntimeData().addedSpells) {
                if (known == spell) { return true; }
            }
            return false;
        }

        // Spells NPCB is allowed to take away again on Reset: added to this reference, in the catalog.
        std::vector<RE::SpellItem*> CatalogSpellsKnown(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            std::vector<RE::SpellItem*> result;
            bool npcb = false;
            for (int slot = 0; slot < 20 && actor; ++slot) { npcb = npcb || SlotActor(slot) == actor; }
            if (!npcb) { return result; }
            for (auto* spell : actor->GetActorRuntimeData().addedSpells) {
                if (spell && (InAnyCatalog(spell->GetFormID()) || cloakParts.contains(spell->GetFormID()))) { result.push_back(spell); } // 1.1.0-test27: NPC spells and powers too
            }
            return result;
        }

        bool Register(RE::BSScript::IVirtualMachine* vm)
        {
            if (!vm) { return false; }
            vm->RegisterFunction("CatalogSpellsKnown", "NPCBAppearance", CatalogSpellsKnown);
            return true;
        }

        std::string Name(RE::Actor* actor)
        {
            const char* name = actor ? actor->GetDisplayFullName() : nullptr;
            return name && *name ? std::string(name) : std::string("This NPC");
        }

        SpellCatalog::Hand SlotOf(const RE::SpellItem* spell)
        {
            const auto* slot = spell ? spell->GetEquipSlot() : nullptr;
            return slot ? SpellCatalog::HandOf(slot->GetFormID()) : SpellCatalog::Hand::kNone;
        }

        // 1.1.0-test29 (roadmap 145 b): one condition list, as SpellCatalog::CombatOnly reads it.
        std::vector<SpellCatalog::ConditionFact> ConditionsOf(const RE::TESCondition& list)
        {
            using Function = RE::FUNCTION_DATA::FunctionID;
            std::vector<SpellCatalog::ConditionFact> out;
            for (auto* item = list.head; item && out.size() < 64; item = item->next) {
                const auto& d = item->data;
                auto asks = SpellCatalog::Asks::kOther;
                if (!d.flags.global && !d.flags.swapTarget && d.object.get() == RE::CONDITIONITEMOBJECT::kSelf &&
                    SpellCatalog::TrueWhenYes(static_cast<int>(d.flags.opCode), d.comparisonValue.f)) {
                    const auto function = d.functionData.function.get();
                    // The game turned the form ID into a pointer when it loaded the record; anything small is still an ID.
                    const auto raw = reinterpret_cast<std::uintptr_t>(d.functionData.params[0]);
                    const auto asked = [&] { return raw > 0xFFFFFFFFull ? reinterpret_cast<const RE::TESForm*>(raw)->GetFormID() : static_cast<RE::FormID>(raw); };
                    if (function == Function::kIsInCombat) { asks = SpellCatalog::Asks::kInCombat; }
                    else if (function == Function::kGetIsID && asked() == 0x7) { asks = SpellCatalog::Asks::kIsPlayer; }
                    else if (function == Function::kGetIsReference && asked() == 0x14) { asks = SpellCatalog::Asks::kIsPlayer; }
                }
                out.push_back({d.flags.isOR, asks});
            }
            return out;
        }
        // The main effect (the first one the menus show) of a spell cast on oneself: does it ask for combat?
        bool OnlyInCombat(const RE::SpellItem* spell)
        {
            if (spell->GetDelivery() != RE::MagicSystem::Delivery::kSelf) { return false; }
            for (const auto* effect : spell->effects) {
                if (!Visible(effect)) { continue; }
                return SpellCatalog::CombatOnly(ConditionsOf(effect->conditions)) || SpellCatalog::CombatOnly(ConditionsOf(effect->baseEffect->conditions));
            }
            return false;
        }
        SpellCatalog::Lasting LastsFor(const RE::SpellItem* spell)
        {
            if (spell->GetCastingType() == RE::MagicSystem::CastingType::kConcentration) { return {}; }
            std::vector<SpellCatalog::DurationFact> facts;
            for (const auto* effect : spell->effects) {
                if (!Visible(effect)) { continue; }
                using Archetype = RE::EffectArchetypes::ArchetypeID;
                const auto type = effect->baseEffect->GetArchetype();
                const bool value = type == Archetype::kValueModifier || type == Archetype::kPeakValueModifier || type == Archetype::kDualValueModifier;
                facts.push_back({!value || effect->GetMagnitude() != 0.0f, effect->GetDuration()});
            }
            return SpellCatalog::LastsFor(facts);
        }

        // What the lists show about one spell record; false when none of its effects is visible.
        bool ReadFacts(RE::SpellItem* spell, Entry& out)
        {
            bool visible = false;
            std::vector<SpellCatalog::EffectFacts> facts; // 0.7.79: every effect, hidden ones for their keywords
            for (auto* effect : spell->effects) {
                if (!effect || !effect->baseEffect) { continue; }
                const auto* base = effect->baseEffect;
                facts.push_back({TypesOf(base), static_cast<int>(base->GetArchetype()), static_cast<int>(base->data.primaryAV),
                    static_cast<int>(base->data.resistVariable), base->IsHostile(), !Visible(effect), KeywordMask(base)});
            }
            out.description.clear();
            out.aiUnlikely = false;
            for (auto* effect : spell->effects) {
                if (!Visible(effect)) { continue; }
                visible = true;
                out.aiUnlikely = out.aiUnlikely || SpellCatalog::AiUnlikely(static_cast<int>(effect->baseEffect->GetArchetype()));
                const char* text = effect->baseEffect->magicItemDescription.c_str();
                const auto line = SpellCatalog::Describe(text ? text : "", effect->GetMagnitude(), effect->GetDuration(), effect->GetArea());
                if (!line.empty() && out.description.size() < 900) { out.description += (out.description.empty() ? "" : " ") + line; }
            }
            if (!visible) { return false; }
            auto* costliest = spell->GetCostliestEffectItem();
            auto* mgef = costliest ? costliest->baseEffect : nullptr;
            const char* name = spell->GetName();
            out.spell = spell;
            out.name = name ? name : "";
            out.schoolValue = mgef ? static_cast<int>(mgef->GetMagickSkill()) : -1;
            out.minimumSkill = mgef ? mgef->GetMinimumSkillLevel() : 0;
            out.school = std::string(SpellCatalog::SchoolName(out.schoolValue));
            out.level = std::string(SpellCatalog::LevelName(out.minimumSkill));
            out.plugin = PluginOf(spell);
            out.baseCost = BaseCost(spell);
            out.concentration = spell->GetCastingType() == RE::MagicSystem::CastingType::kConcentration;
            out.types = SpellCatalog::SpellTypes(facts);
            out.delivery = static_cast<int>(spell->GetDelivery());
            out.lasts = LastsFor(spell);
            out.combatOnly = OnlyInCombat(spell);
            out.slot = SlotOf(spell);
            return true;
        }

        // A row's JSON, without its closing brace.
        std::string EntryFields(const Entry& e)
        {
            return "{\"id\":" + Prisma::Protocol::Quote(Hex(e.spell->GetFormID())) + ",\"name\":" + Prisma::Protocol::Quote(e.name) +
                ",\"school\":" + Prisma::Protocol::Quote(e.school) + ",\"av\":" + std::to_string(e.schoolValue) +
                ",\"level\":" + Prisma::Protocol::Quote(e.level) + ",\"skill\":" + std::to_string(e.minimumSkill) +
                ",\"desc\":" + Prisma::Protocol::Quote(e.description) + ",\"ai\":" + (e.aiUnlikely ? "1" : "0") +
                ",\"cost\":" + std::to_string(e.baseCost) + ",\"conc\":" + (e.concentration ? "1" : "0") +
                ",\"plugin\":" + Prisma::Protocol::Quote(e.plugin) + ",\"tome\":" + Prisma::Protocol::Quote(e.tome) +
                ",\"types\":" + std::to_string(e.types) + ",\"del\":" + std::to_string(e.delivery) +
                // 1.1.0-test29: only where there is something to say.
                (e.lasts.seconds ? ",\"dur\":" + std::to_string(e.lasts.seconds) : std::string{}) + (e.lasts.upTo ? ",\"upto\":1" : "") +
                (e.combatOnly ? ",\"combat\":1" : "");
        }

        // ---- 1.1.0-test27 NPC spells and powers (DESIGN-NPC-SPELLS section 2) ----
        // The rule: it has a name and a visible effect, no spell tome teaches it, and an NPC or a race has it in its own
        // record, straight or through a levelled spell list. Powers that only run a script stay in on purpose (Khajiit
        // Night Eye and Orc Berserker Rage do). Reads records only.
        struct Holders
        {
            std::set<std::string> races; // names of people races
            int npcs = 0, creatures = 0; // NPC records of people races; NPC and race records of creatures
            int raceRecords = 0;         // people races' records
        };

        // People: the race has the game's "this is an NPC" keyword, or is a playable one.
        bool PeopleRace(const RE::TESRace* race, const RE::BGSKeyword* people)
        {
            return race && ((people && race->HasKeyword(people)) || race->data.flags.any(RE::RACE_DATA::Flag::kPlayable));
        }

        void SpellsIn(RE::TESLevSpell* list, std::set<RE::SpellItem*>& out, int depth)
        {
            if (!list || depth > 6) { return; }
            for (auto& entry : list->entries) {
                if (!entry.form) { continue; }
                if (auto* spell = entry.form->As<RE::SpellItem>()) { out.insert(spell); }
                else if (auto* inner = entry.form->As<RE::TESLevSpell>()) { SpellsIn(inner, out, depth + 1); }
            }
        }
        std::set<RE::SpellItem*> SpellsOf(const RE::TESSpellList::SpellData* list)
        {
            std::set<RE::SpellItem*> out;
            for (std::uint32_t i = 0; list && list->spells && i < list->numSpells && i < 512; ++i) {
                if (list->spells[i]) { out.insert(list->spells[i]); }
            }
            for (std::uint32_t i = 0; list && list->levSpells && i < list->numlevSpells && i < 512; ++i) { SpellsIn(list->levSpells[i], out, 0); }
            return out;
        }

        RE::FormID MainEffect(const RE::SpellItem* spell)
        {
            return spell && !spell->effects.empty() && spell->effects[0] && spell->effects[0]->baseEffect ? spell->effects[0]->baseEffect->GetFormID() : 0;
        }

        void BuildNpcCatalog(RE::TESDataHandler* data, const std::set<std::pair<std::string, std::uint32_t>>& exclusions)
        {
            npcCatalog.clear();
            npcByID.clear();
            cloakParts.clear();
            constexpr const char* kOwnPlugin = "NPCBuilder.esp";
            auto* people = data->LookupForm<RE::BGSKeyword>(0x13794, "Skyrim.esm"); // ActorTypeNPC
            std::unordered_map<RE::SpellItem*, Holders> holders;
            int npcsRead = 0, racesRead = 0;
            for (auto* race : data->GetFormArray<RE::TESRace>()) {
                if (!race || PluginOf(race) == kOwnPlugin) { continue; }
                const bool person = PeopleRace(race, people);
                const char* name = race->GetName();
                ++racesRead;
                for (auto* spell : SpellsOf(race->actorEffects)) {
                    auto& h = holders[spell];
                    if (!person) { ++h.creatures; continue; }
                    ++h.raceRecords;
                    if (name && *name) { h.races.insert(name); }
                }
            }
            for (auto* npc : data->GetFormArray<RE::TESNPC>()) {
                // Not the player, not Actor Builder's own Actors, not NPCs the game made while running.
                if (!npc || npc->GetFormID() == 0x7 || (npc->GetFormID() >> 24) == 0xFF || PluginOf(npc) == kOwnPlugin) { continue; }
                const bool person = PeopleRace(npc->race, people);
                ++npcsRead;
                for (auto* spell : SpellsOf(npc->actorEffects)) {
                    auto& h = holders[spell];
                    ++(person ? h.npcs : h.creatures);
                }
            }
            // 1.1.0-test29: every spell a Cloak effect fires.
            std::unordered_set<const RE::SpellItem*> fired;
            for (const auto* mgef : data->GetFormArray<RE::EffectSetting>()) {
                if (!mgef || mgef->GetArchetype() != RE::EffectArchetypes::ArchetypeID::kCloak || !mgef->data.associatedForm) { continue; }
                if (const auto* part = mgef->data.associatedForm->As<RE::SpellItem>()) { fired.insert(part); }
            }
            int own = 0, tome = 0, unnamed = 0, hidden = 0, excluded = 0, extras = 0;
            std::map<std::tuple<int, std::string, RE::FormID>, std::size_t> rowOf;
            std::map<RE::FormID, RE::SpellItem*> ordered; // by form ID: a row's versions come out the same every time
            for (const auto& [spell, h] : holders) { ordered.emplace(spell->GetFormID(), spell); }
            for (const auto& [id, spell] : ordered) {
                const auto type = spell->GetSpellType();
                const int kind = type == RE::MagicSystem::SpellType::kSpell ? 1 : type == RE::MagicSystem::SpellType::kPower ? 2 :
                    type == RE::MagicSystem::SpellType::kLesserPower ? 3 : 0;
                if (!kind || (id >> 24) == 0xFF) { continue; }
                if (PluginOf(spell) == kOwnPlugin) { ++own; continue; }
                if (tomeTaught.contains(id)) { ++tome; continue; }
                if (kind == 1 && SpellCatalog::CloakPart(fired.contains(spell), SlotOf(spell))) { cloakParts.insert(id); continue; }
                const char* name = spell->GetName();
                if (!name || !*name) { ++unnamed; continue; }
                if (Excluded(exclusions, spell)) { ++excluded; continue; }
                // Vampiric Drain comes and goes with a vampire race (VampireExtras): a taught copy would be taken away again.
                if (VampireExtras::IsExtra(spell)) { ++extras; continue; }
                Entry facts{};
                if (!ReadFacts(spell, facts)) { ++hidden; continue; }
                std::string lower = facts.name;
                std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                const auto [at, isNew] = rowOf.emplace(std::make_tuple(kind, lower, MainEffect(spell)), npcCatalog.size());
                if (isNew) {
                    npcCatalog.emplace_back();
                    npcCatalog.back().kind = kind;
                }
                auto& row = npcCatalog[at->second];
                const auto& h = holders[spell];
                row.records.push_back(spell);
                row.versions.push_back({kind == 1 ? SlotOf(spell) : SpellCatalog::Hand::kNone,
                    h.npcs + h.raceRecords, h.creatures, id});
                row.races.insert(h.races.begin(), h.races.end());
                row.npcs += h.npcs;
                row.creatures += h.creatures;
            }
            // The tome spell with the same main effect, the same name first.
            std::unordered_map<RE::FormID, std::vector<const Entry*>> tomesByEffect;
            for (const auto& e : catalog) {
                if (const auto effect = MainEffect(e.spell)) { tomesByEffect[effect].push_back(&e); }
            }
            for (auto& row : npcCatalog) {
                row.offer = SpellCatalog::ChooseVersions(row.versions);
                ReadFacts(row.Record(row.offer.Main()), row.facts);
                const auto found = row.kind == 1 ? tomesByEffect.find(MainEffect(row.facts.spell)) : tomesByEffect.end();
                if (found == tomesByEffect.end()) { continue; }
                const Entry* twin = found->second.front();
                for (const auto* e : found->second) {
                    if (CopyNpc::SameSpellName(e->name, row.facts.name)) { twin = e; break; }
                }
                row.twin = twin->name;
                row.cheaper = row.facts.baseCost < twin->baseCost;
            }
            std::sort(npcCatalog.begin(), npcCatalog.end(), [](const NpcEntry& a, const NpcEntry& b) {
                const bool pa = a.kind != 1, pb = b.kind != 1;
                if (pa != pb) { return pb; }
                if (pa) { return std::tie(a.facts.name, a.kind) < std::tie(b.facts.name, b.kind); }
                return std::tie(a.facts.school, a.facts.minimumSkill, a.facts.name) < std::tie(b.facts.school, b.facts.minimumSkill, b.facts.name);
            });
            std::string spells, powers;
            int rows[2][2]{}, records[2][2]{}, pairs = 0;
            for (std::size_t i = 0; i < npcCatalog.size(); ++i) {
                const auto& row = npcCatalog[i];
                const int power = row.kind != 1 ? 1 : 0;
                ++rows[power][row.offer.creature ? 1 : 0];
                pairs += row.offer.left >= 0 ? 1 : 0;
                std::string all;
                for (std::size_t v = 0; v < row.records.size(); ++v) {
                    npcByID.emplace(row.records[v]->GetFormID(), std::make_pair(i, v));
                    ++records[power][row.versions[v].people > 0 ? 0 : 1];
                    all += (v ? "," : "") + Prisma::Protocol::Quote(Hex(row.records[v]->GetFormID()));
                }
                auto& out = power ? powers : spells;
                out += (out.empty() ? "" : ",") + EntryFields(row.facts) + ",\"kind\":" +
                    (row.kind == 1 ? "\"npc\"" : row.kind == 2 ? "\"power\"" : "\"lesser\"") + ",\"hand\":" + Prisma::Protocol::Quote(row.Hand());
                if (row.offer.left >= 0) {
                    out += ",\"left\":" + Prisma::Protocol::Quote(Hex(row.Record(row.offer.left)->GetFormID())) +
                        ",\"right\":" + Prisma::Protocol::Quote(Hex(row.Record(row.offer.right)->GetFormID()));
                }
                out += ",\"all\":[" + all + "],\"cre\":" + (row.offer.creature ? "1" : "0") + ",\"used\":" +
                    Prisma::Protocol::Quote(SpellCatalog::UsedBy(row.races, row.npcs, row.creatures)) +
                    ",\"twin\":" + Prisma::Protocol::Quote(row.twin) + ",\"cheap\":" + (row.cheaper ? "1" : "0") + '}';
            }
            npcCatalogJson = "{\"spells\":[" + spells + "],\"powers\":[" + powers + "]}";
            Log(std::format("NPC spells: people have {} spells in {} rows; only creatures have {} in {} rows; {} rows have a left and a right hand. "
                "Powers: people have {} in {} rows; only creatures have {} in {} rows.", records[0][0], rows[0][0], records[0][1], rows[0][1], pairs,
                records[1][0], rows[1][0], records[1][1], rows[1][1]));
            Log(std::format("NPC spells read from {} NPCs and {} races (left out: {} taught by a tome, {} unnamed, {} hidden effects, {} excluded by "
                "SpellExclusions.txt, {} from {}, {} vampire drains, {} damage parts of a cloak); JSON {} bytes.", npcsRead, racesRead, tome, unnamed, hidden,
                excluded, own, kOwnPlugin, extras, cloakParts.size(), npcCatalogJson.size()));
        }
    }

    void Initialize()
    {
        if (const auto* papyrus = SKSE::GetPapyrusInterface()) { papyrus->Register(Register); }
    }

    void DataLoaded()
    {
        catalog.clear();
        byID.clear();
        tomeTaught.clear();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) { Log("No data handler; spell catalog empty."); return; }
        const auto exclusions = LoadExclusions();
        int keywordsFound = 0;
        for (int i = 0; i < 14; ++i) {
            typeKeywords[i] = data->LookupForm<RE::BGSKeyword>(SpellCatalog::kKeywordForms[i], "Skyrim.esm");
            if (typeKeywords[i]) { ++keywordsFound; }
        }
        Log(std::format("Spell types: {} of 14 vanilla effect keywords found.", keywordsFound));
        int tomes = 0, skippedType = 0, skippedName = 0, skippedHidden = 0, skippedExcluded = 0, duplicates = 0;
        for (auto* book : data->GetFormArray<RE::TESObjectBOOK>()) {
            if (!book || !book->TeachesSpell()) { continue; }
            auto* spell = book->GetSpell();
            if (!spell) { continue; }
            ++tomes;
            tomeTaught.insert(spell->GetFormID());
            if (spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell) { ++skippedType; continue; }
            const char* bookName = book->GetName();
            const char* spellName = spell->GetName();
            if (!bookName || !*bookName || !spellName || !*spellName) { ++skippedName; continue; }
            if (Excluded(exclusions, book) || Excluded(exclusions, spell)) { ++skippedExcluded; continue; }
            if (byID.contains(spell->GetFormID())) { ++duplicates; continue; }
            Entry entry{};
            if (!ReadFacts(spell, entry)) { ++skippedHidden; continue; }
            entry.tome = bookName;
            byID.emplace(spell->GetFormID(), catalog.size());
            catalog.push_back(std::move(entry));
        }
        std::sort(catalog.begin(), catalog.end(), [](const Entry& a, const Entry& b) {
            return std::tie(a.school, a.minimumSkill, a.name) < std::tie(b.school, b.minimumSkill, b.name);
        });
        byID.clear();
        std::string json = "[";
        for (std::size_t i = 0; i < catalog.size(); ++i) {
            const auto& e = catalog[i];
            byID.emplace(e.spell->GetFormID(), i);
            if (i) { json += ','; }
            // 1.1.0-test29: the hand for the Hand filter. Its own field: "hand" means a row with versions (NPC spells).
            json += EntryFields(e) + ",\"eq\":" + Prisma::Protocol::Quote(SpellCatalog::HandCode(e.slot)) + '}';
        }
        json += ']';
        catalogJson = std::move(json);
        Log(std::format("Spell catalog: {} spells from {} spell tomes (skipped: {} not a castable spell, {} unnamed, {} hidden effects, "
            "{} excluded by SpellExclusions.txt, {} duplicate tomes); {} exclusion lines; JSON {} bytes.",
            catalog.size(), tomes, skippedType, skippedName, skippedHidden, skippedExcluded, duplicates, exclusions.size(), catalogJson.size()));
        // 0.7.79: spells per type (compare with tools/spell-type-scan.py "B_keywords").
        int count[10]{}, utilityOnly = 0;
        for (const auto& e : catalog) {
            for (int b = 0; b < 10; ++b) { if (e.types & (1 << b)) { ++count[b]; } }
            if (e.types == SpellCatalog::kUtility) { ++utilityOnly; }
        }
        Log(std::format("Spell types: Fire {}, Frost {}, Shock {}, Damage {}, Healing {}, Summon {}, Ward {}, Buff {}, Control {}, Utility {} ({} Utility only).",
            count[0], count[1], count[2], count[3], count[4], count[5], count[6], count[7], count[8], count[9], utilityOnly));
        BuildNpcCatalog(data, exclusions);
    }

    const std::string& CatalogJson() { return catalogJson; }
    const std::string& NpcCatalogJson() { return npcCatalogJson; }


    // 0.7.20: what each catalog (and known) spell costs THIS NPC now, by the engine's own cost routine
    // (skill and perks included), plus the dual-cast multiplier the game uses. Computed on request only.
    std::string CostsJson(int slot)
    {
        auto* actor = SlotActor(slot);
        float dual = 2.8f;
        if (auto* gmst = RE::GameSettingCollection::GetSingleton()) {
            if (auto* s = gmst->GetSetting("fMagicDualCastingCostMult")) { dual = s->GetFloat(); }
        }
        std::string json = "{\"slot\":" + std::to_string(slot) + ",\"dual\":" + std::format("{:.2f}", dual) + ",\"costs\":{";
        if (actor) {
            bool first = true;
            std::unordered_set<RE::FormID> seen;
            auto add = [&](RE::SpellItem* spell) {
                if (!spell || !seen.insert(spell->GetFormID()).second) { return; }
                const float cost = spell->CalculateMagickaCost(actor);
                if (!first) { json += ','; }
                first = false;
                json += Prisma::Protocol::Quote(Hex(spell->GetFormID())) + ':' + std::to_string(static_cast<int>(std::floor(std::isfinite(cost) ? cost : 0.0f)));
            };
            for (const auto& e : catalog) { add(e.spell); }
            for (const auto& row : npcCatalog) { if (row.kind == 1) { add(row.facts.spell); } } // 1.1.0-test27
            for (auto* spell : actor->GetActorRuntimeData().addedSpells) { add(spell); }
            // 0.7.131 (item 95): the record's own spells too, so the Known spells table has a magicka cost for every row.
            if (auto* base = actor->GetActorBase(); base && base->actorEffects && base->actorEffects->spells) {
                for (std::uint32_t i = 0; i < base->actorEffects->numSpells && i < 512; ++i) {
                    auto* spell = base->actorEffects->spells[i];
                    if (spell && spell->GetSpellType() == RE::MagicSystem::SpellType::kSpell) { add(spell); }
                }
            }
        }
        return json + "}}";
    }

    // 0.7.20 stats page: level, health/magicka/stamina (current and maximum) and the 18 skills in
    // actor-value order (One-handed 6 ... Enchanting 23), current values as the console's getav shows.
    std::string StatsJson(int slot)
    {
        auto* actor = SlotActor(slot);
        auto* values = actor ? actor->AsActorValueOwner() : nullptr;
        if (!values) { return "null"; }
        auto value = [&](RE::ActorValue av) { return std::to_string(static_cast<int>(std::lround(values->GetActorValue(av)))); };
        auto maximum = [&](RE::ActorValue av) { return std::to_string(static_cast<int>(std::lround(values->GetPermanentActorValue(av)))); };
        std::string json = "{\"level\":" + std::to_string(actor->GetLevel()) + ",\"hms\":[" +
            value(RE::ActorValue::kHealth) + ',' + maximum(RE::ActorValue::kHealth) + ',' +
            value(RE::ActorValue::kMagicka) + ',' + maximum(RE::ActorValue::kMagicka) + ',' +
            value(RE::ActorValue::kStamina) + ',' + maximum(RE::ActorValue::kStamina) + "],\"skills\":[";
        for (int av = 6; av <= 23; ++av) {
            if (av > 6) { json += ','; }
            json += value(static_cast<RE::ActorValue>(av));
        }
        return json + "]}";
    }

    // ---- 1.1.0-test29 (roadmap 143) Active effects ----
    namespace
    {
        const char* Text(const RE::TESForm* form)
        {
            const char* name = form ? form->GetName() : nullptr;
            return name ? name : "";
        }
        bool MayEnd(const RE::ActiveEffect* effect)
        {
            const auto* base = effect ? effect->GetBaseObject() : nullptr;
            return base && effect->spell && effect->flags.none(RE::ActiveEffect::Flag::kDispelled) &&
                SpellCatalog::Clearable(static_cast<int>(effect->spell->GetSpellType()), static_cast<int>(effect->spell->GetCastingType()),
                    static_cast<int>(base->GetArchetype()), effect->duration);
        }
        // The running effects Actor Builder may end, by spell. A spell that shows none of them in the game's own menu is
        // another mod's machinery (a timer, a switch): not listed and never ended. Pointers are good for this call only.
        std::map<RE::FormID, std::vector<RE::ActiveEffect*>> Running(RE::Actor* actor)
        {
            std::map<RE::FormID, std::vector<RE::ActiveEffect*>> out;
            auto* magic = actor ? actor->AsMagicTarget() : nullptr;
            auto* list = magic ? magic->GetActiveEffectList() : nullptr;
            if (!list) { return out; }
            for (auto* effect : *list) {
                if (MayEnd(effect)) { out[effect->spell->GetFormID()].push_back(effect); }
            }
            std::erase_if(out, [](const auto& entry) {
                return std::none_of(entry.second.begin(), entry.second.end(), [](const RE::ActiveEffect* e) {
                    return !e->GetBaseObject()->data.flags.all(RE::EffectSetting::EffectSettingData::Flag::kHideInUI);
                });
            });
            return out;
        }
    }

    std::vector<EffectRow> EffectRows(int slot)
    {
        std::vector<EffectRow> rows;
        auto* actor = SlotActor(slot);
        for (const auto& [id, effects] : Running(actor)) {
            EffectRow row;
            row.formID = id;
            row.name = Text(effects.front()->spell);
            row.plugin = PluginOf(effects.front()->spell);
            row.inactive = true;
            std::set<std::string> named;
            bool own = false;
            for (const auto* effect : effects) {
                const auto* base = effect->GetBaseObject();
                row.inactive = row.inactive && effect->flags.any(RE::ActiveEffect::Flag::kInactive);
                row.secondsLeft = std::max(row.secondsLeft, SpellCatalog::SecondsLeft(effect->duration, effect->elapsedSeconds));
                if (const auto caster = effect->caster.get(); caster && caster.get() == actor) { own = true; }
                else if (const char* who = caster ? caster->GetDisplayFullName() : nullptr; who && *who && row.caster.empty()) { row.caster = who; }
                if (base->data.flags.all(RE::EffectSetting::EffectSettingData::Flag::kHideInUI)) { continue; }
                const std::string name = Text(base);
                if (name.empty() || !named.insert(name).second) { continue; }
                row.effects += (row.effects.empty() ? "" : ", ") + name;
                const char* text = base->magicItemDescription.c_str();
                const auto line = SpellCatalog::Describe(text ? text : "", std::abs(effect->magnitude), static_cast<std::uint32_t>(std::clamp(effect->duration, 0.0f, 4.0e9f)),
                    effect->effect ? effect->effect->GetArea() : 0);
                if (!line.empty() && row.description.size() < 600) { row.description += (row.description.empty() ? "" : " ") + line; }
            }
            if (row.caster.empty() && !own) { row.caster = "unknown"; }
            if (row.name.empty()) { row.name = row.effects.empty() ? Hex(id) : row.effects; }
            rows.push_back(std::move(row));
        }
        std::stable_sort(rows.begin(), rows.end(), [](const EffectRow& a, const EffectRow& b) { return a.name < b.name; });
        return rows;
    }

    std::string ClearEffects(int slot, std::uint32_t formID)
    {
        auto* actor = SlotActor(slot);
        if (!actor) { return "NPC unavailable. Nothing removed."; }
        const auto who = Name(actor);
        const auto rows = EffectRows(slot);
        // Collected before the first one ends: ending an effect may change the game's list.
        const auto running = Running(actor);
        int spells = 0, count = 0;
        std::string label;
        std::vector<RE::ActiveEffect*> ending;
        for (const auto& [id, effects] : running) {
            if (formID && id != formID) { continue; }
            ++spells;
            for (const auto& row : rows) { if (row.formID == id) { label = row.name; } }
            ending.insert(ending.end(), effects.begin(), effects.end());
        }
        if (!spells) { return formID ? "That effect is not running on " + who + " any more. Nothing removed." : "Nothing that runs out is on " + who + ". Nothing removed."; }
        for (auto* effect : ending) {
            if (effect->flags.none(RE::ActiveEffect::Flag::kDispelled)) { effect->Dispel(true); ++count; }
        }
        Log(std::format("Active effects slot {}: ended {} effects of {} spells ({}).", slot + 1, count, spells, formID ? Hex(formID) + " " + label : std::string("all")));
        if (spells == 1) { return "Removed " + label + " from " + who + ". It ends when you close the menu."; }
        return std::format("Removed {} active effects from {}. They end when you close the menu.", spells, who);
    }

    std::string SlotJson(int slot)
    {
        auto* actor = SlotActor(slot);
        if (!actor) { return "{\"known\":[],\"skills\":[],\"effects\":[]}"; }
        std::string json = "{\"known\":[";
        bool first = true;
        std::unordered_set<RE::FormID> seen;
        auto add = [&](RE::SpellItem* spell, bool removable) {
            if (!spell) { return; }
            // 1.1.0-test27: powers too. One from the record or the race without a name or a visible effect is another mod's
            // switch, not something to show.
            const auto type = spell->GetSpellType();
            const bool power = type == RE::MagicSystem::SpellType::kPower || type == RE::MagicSystem::SpellType::kLesserPower;
            if (type != RE::MagicSystem::SpellType::kSpell && !power) { return; }
            if (power && !removable) {
                const char* shown = spell->GetName();
                if (!shown || !*shown || std::none_of(spell->effects.begin(), spell->effects.end(), [](const RE::Effect* e) { return Visible(e); })) { return; }
            }
            if (!seen.insert(spell->GetFormID()).second) { return; }
            const auto npc = npcByID.find(spell->GetFormID());
            const int kind = type == RE::MagicSystem::SpellType::kPower ? 2 : power ? 3 : npc != npcByID.end() ? 1 : 0;
            const auto hand = kind == 1 ? npcCatalog[npc->second.first].versions[npc->second.second].hand : SpellCatalog::Hand::kNone;
            // 0.7.95 (user 2026-11-26): the vampire extras (Vampiric Drain) come and go with the race: not listed, so
            // "Unlearn all" leaves them alone.
            if (VampireExtras::IsExtra(spell)) { return; }
            const char* name = spell->GetName();
            if (!first) { json += ','; }
            first = false;
            // 0.7.131 (item 95, user 0827: "The spells state their name, their school, their tier, and how much magicka they
            // cost. Can we get those separated into columns"): school and tier for every known spell, catalog or not (same
            // rule as the catalog: the costliest effect's school and minimum skill), and whether it is a concentration spell.
            auto* costliest = spell->GetCostliestEffectItem();
            auto* mgef = costliest ? costliest->baseEffect : nullptr;
            const int school = mgef ? static_cast<int>(mgef->GetMagickSkill()) : -1;
            const int minimum = mgef ? mgef->GetMinimumSkillLevel() : 0;
            json += "[" + Prisma::Protocol::Quote(Hex(spell->GetFormID())) + ',' + Prisma::Protocol::Quote(name && *name ? name : Hex(spell->GetFormID())) +
                ',' + (removable ? "1" : "0") + ',' + (InAnyCatalog(spell->GetFormID()) ? "1" : "0") +
                ',' + Prisma::Protocol::Quote(std::string(SpellCatalog::SchoolName(school))) + ',' + Prisma::Protocol::Quote(std::string(SpellCatalog::LevelName(minimum))) +
                ',' + (spell->GetCastingType() == RE::MagicSystem::CastingType::kConcentration ? "1" : "0") + ',' + std::to_string(kind) +
                ',' + Prisma::Protocol::Quote(std::string(SpellCatalog::HandCode(hand))) + ']';
        };
        for (auto* spell : actor->GetActorRuntimeData().addedSpells) { add(spell, true); }
        if (auto* base = actor->GetActorBase(); base && base->actorEffects && base->actorEffects->spells) {
            for (std::uint32_t i = 0; i < base->actorEffects->numSpells && i < 512; ++i) { add(base->actorEffects->spells[i], false); }
        }
        // 1.1.0-test27: a power the Actor's race gives is known (the race's spells stay unlisted, as before).
        if (const auto* race = actor->GetRace(); race && race->actorEffects && race->actorEffects->spells) {
            for (std::uint32_t i = 0; i < race->actorEffects->numSpells && i < 512; ++i) {
                auto* spell = race->actorEffects->spells[i];
                if (spell && spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell) { add(spell, false); }
            }
        }
        json += "],\"skills\":[";
        auto* values = actor->AsActorValueOwner();
        for (int av = 18; av <= 22; ++av) {
            if (av > 18) { json += ','; }
            json += std::to_string(static_cast<int>(values ? values->GetActorValue(static_cast<RE::ActorValue>(av)) : 0.0f));
        }
        json += "],\"effects\":["; // 1.1.0-test29
        first = true;
        for (const auto& row : EffectRows(slot)) {
            json += std::string(first ? "" : ",") + '[' + Prisma::Protocol::Quote(Hex(row.formID)) + ',' + Prisma::Protocol::Quote(row.name) + ',' +
                Prisma::Protocol::Quote(row.effects) + ',' + std::to_string(row.secondsLeft) + ',' + Prisma::Protocol::Quote(row.caster) + ',' +
                (row.inactive ? "1" : "0") + ',' + Prisma::Protocol::Quote(row.plugin) + ',' + Prisma::Protocol::Quote(row.description) + ']';
            first = false;
        }
        return json + "]}";
    }

    std::string Teach(int slot, std::uint32_t formID)
    {
        auto* actor = SlotActor(slot);
        const auto found = byID.find(formID);
        const auto npc = npcByID.find(formID);
        if (!actor) { return "NPC unavailable. Nothing taught."; }
        if (found == byID.end() && npc == npcByID.end()) { return "That spell is in none of Actor Builder's spell lists. Nothing taught."; }
        Entry entry{};
        bool power = false;
        if (found != byID.end()) {
            entry = catalog[found->second];
        } else { // 1.1.0-test27: the NPC spell or power itself, in the version (hand) that was picked
            const auto& row = npcCatalog[npc->second.first];
            entry = row.facts;
            entry.spell = row.records[npc->second.second];
            power = row.kind != 1;
            if (row.offer.left >= 0) { entry.name += " (" + std::string(SpellCatalog::HandLabel(row.versions[npc->second.second].hand)) + ")"; }
        }
        const auto name = Name(actor);
        if (actor->IsDead()) { return name + " is dead. Nothing taught."; }
        if (actor->HasSpell(entry.spell)) { return name + " already knows " + entry.name + "."; }
        actor->AddSpell(entry.spell);
        if (!actor->HasSpell(entry.spell)) {
            Log(std::format("Teach slot {} {:08X} {}: AddSpell did not take.", slot + 1, formID, entry.name));
            return "The game refused to add " + entry.name + ". Nothing taught.";
        }
        Log(std::format("Taught slot {} {:08X} {} ({} {}).", slot + 1, formID, entry.name, entry.school, entry.minimumSkill));
        std::string result = "Taught " + entry.name + " to " + name + ".";
        if (!power && entry.schoolValue >= 18 && entry.schoolValue <= 22) {
            auto* values = actor->AsActorValueOwner();
            const int skill = values ? static_cast<int>(values->GetActorValue(static_cast<RE::ActorValue>(entry.schoolValue))) : 0;
            if (skill < entry.minimumSkill) {
                result += std::format(" {} needs {} {} to cast it in combat (now {}); it will start using it once the skill gets there.",
                    name, entry.school, entry.minimumSkill, skill);
            }
        }
        if (entry.aiUnlikely && !power) { result += " Note: NPCs rarely or never cast this kind of spell in combat."; }
        return result;
    }

    std::string Remove(int slot, std::uint32_t formID)
    {
        auto* actor = SlotActor(slot);
        if (!actor) { return "NPC unavailable. Nothing removed."; }
        auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(formID);
        const auto name = Name(actor);
        if (!spell || !Added(actor, spell)) {
            return "That spell comes from the NPC's record or another mod and cannot be removed here. Nothing removed.";
        }
        if (VampireExtras::IsExtra(spell)) { return "That spell comes with the NPC's vampire race and goes with it. Nothing removed."; } // 0.7.95
        const char* spellName = spell->GetName();
        const std::string label = spellName && *spellName ? spellName : Hex(formID);
        actor->RemoveSpell(spell);
        if (Added(actor, spell)) {
            Log(std::format("Remove slot {} {:08X} {}: RemoveSpell did not take.", slot + 1, formID, label));
            return "The game refused to remove " + label + ".";
        }
        Log(std::format("Removed slot {} {:08X} {}.", slot + 1, formID, label));
        return "Removed " + label + " from " + name + ".";
    }

    std::vector<std::uint32_t> TaughtSpellIDs(int slot)
    {
        std::vector<std::uint32_t> ids;
        for (auto* spell : CatalogSpellsKnown(nullptr, SlotActor(slot))) {
            if (spell && InAnyCatalog(spell->GetFormID())) { ids.push_back(spell->GetFormID()); }
        }
        return ids;
    }
    // 0.7.43 Copy NPC: the tome spell a source NPC's spell corresponds to (user 2026-11-10: close variants count):
    // the same spell, else a catalog spell with the same name (FastHealingLeftHand -> the tome's Fast Healing).
    RE::SpellItem* CatalogMatch(const RE::SpellItem* spell)
    {
        if (!spell) { return nullptr; }
        if (const auto it = byID.find(spell->GetFormID()); it != byID.end()) { return catalog[it->second].spell; }
        // 1.1.0-test27 (design section 6): an NPC spell or a power is copied as it is, not swapped for its tome.
        if (const auto it = npcByID.find(spell->GetFormID()); it != npcByID.end()) { return npcCatalog[it->second.first].records[it->second.second]; }
        if (spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell) { return nullptr; }
        const char* name = spell->GetName();
        if (!name || !*name) { return nullptr; }
        for (const auto& entry : catalog) {
            if (entry.spell && CopyNpc::SameSpellName(entry.name, name)) { return entry.spell; }
        }
        return nullptr;
    }
}
