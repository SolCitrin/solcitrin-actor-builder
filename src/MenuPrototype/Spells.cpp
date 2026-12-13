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
                if (spell && byID.contains(spell->GetFormID())) { result.push_back(spell); }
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
    }

    void Initialize()
    {
        if (const auto* papyrus = SKSE::GetPapyrusInterface()) { papyrus->Register(Register); }
    }

    void DataLoaded()
    {
        catalog.clear();
        byID.clear();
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
            if (spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell) { ++skippedType; continue; }
            const char* bookName = book->GetName();
            const char* spellName = spell->GetName();
            if (!bookName || !*bookName || !spellName || !*spellName) { ++skippedName; continue; }
            if (Excluded(exclusions, book) || Excluded(exclusions, spell)) { ++skippedExcluded; continue; }
            if (byID.contains(spell->GetFormID())) { ++duplicates; continue; }
            std::string description;
            bool visible = false, aiUnlikely = false;
            std::vector<SpellCatalog::EffectFacts> facts; // 0.7.79: every effect, hidden ones for their keywords
            for (auto* effect : spell->effects) {
                if (!effect || !effect->baseEffect) { continue; }
                const auto* base = effect->baseEffect;
                facts.push_back({TypesOf(base), static_cast<int>(base->GetArchetype()), static_cast<int>(base->data.primaryAV),
                    static_cast<int>(base->data.resistVariable), base->IsHostile(), !Visible(effect), KeywordMask(base)});
            }
            for (auto* effect : spell->effects) {
                if (!Visible(effect)) { continue; }
                visible = true;
                aiUnlikely = aiUnlikely || SpellCatalog::AiUnlikely(static_cast<int>(effect->baseEffect->GetArchetype()));
                const char* text = effect->baseEffect->magicItemDescription.c_str();
                const auto line = SpellCatalog::Describe(text ? text : "", effect->GetMagnitude(), effect->GetDuration(), effect->GetArea());
                if (!line.empty() && description.size() < 900) { description += (description.empty() ? "" : " ") + line; }
            }
            if (!visible) { ++skippedHidden; continue; }
            auto* costliest = spell->GetCostliestEffectItem();
            auto* mgef = costliest ? costliest->baseEffect : nullptr;
            const int school = mgef ? static_cast<int>(mgef->GetMagickSkill()) : -1;
            const int minimum = mgef ? mgef->GetMinimumSkillLevel() : 0;
            byID.emplace(spell->GetFormID(), catalog.size());
            catalog.push_back(Entry{spell, spellName, std::string(SpellCatalog::SchoolName(school)),
                std::string(SpellCatalog::LevelName(minimum)), description, PluginOf(spell), bookName, school, minimum, aiUnlikely,
                BaseCost(spell), spell->GetCastingType() == RE::MagicSystem::CastingType::kConcentration,
                SpellCatalog::SpellTypes(facts), static_cast<int>(spell->GetDelivery())});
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
            json += "{\"id\":" + Prisma::Protocol::Quote(Hex(e.spell->GetFormID())) + ",\"name\":" + Prisma::Protocol::Quote(e.name) +
                ",\"school\":" + Prisma::Protocol::Quote(e.school) + ",\"av\":" + std::to_string(e.schoolValue) +
                ",\"level\":" + Prisma::Protocol::Quote(e.level) + ",\"skill\":" + std::to_string(e.minimumSkill) +
                ",\"desc\":" + Prisma::Protocol::Quote(e.description) + ",\"ai\":" + (e.aiUnlikely ? "1" : "0") +
                ",\"cost\":" + std::to_string(e.baseCost) + ",\"conc\":" + (e.concentration ? "1" : "0") +
                ",\"plugin\":" + Prisma::Protocol::Quote(e.plugin) + ",\"tome\":" + Prisma::Protocol::Quote(e.tome) +
                ",\"types\":" + std::to_string(e.types) + ",\"del\":" + std::to_string(e.delivery) + '}';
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
    }

    const std::string& CatalogJson() { return catalogJson; }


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

    std::string SlotJson(int slot)
    {
        auto* actor = SlotActor(slot);
        if (!actor) { return "{\"known\":[],\"skills\":[]}"; }
        std::string json = "{\"known\":[";
        bool first = true;
        std::unordered_set<RE::FormID> seen;
        auto add = [&](RE::SpellItem* spell, bool removable) {
            if (!spell || spell->GetSpellType() != RE::MagicSystem::SpellType::kSpell || !seen.insert(spell->GetFormID()).second) { return; }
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
                ',' + (removable ? "1" : "0") + ',' + (byID.contains(spell->GetFormID()) ? "1" : "0") +
                ',' + Prisma::Protocol::Quote(std::string(SpellCatalog::SchoolName(school))) + ',' + Prisma::Protocol::Quote(std::string(SpellCatalog::LevelName(minimum))) +
                ',' + (spell->GetCastingType() == RE::MagicSystem::CastingType::kConcentration ? "1" : "0") + ']';
        };
        for (auto* spell : actor->GetActorRuntimeData().addedSpells) { add(spell, true); }
        if (auto* base = actor->GetActorBase(); base && base->actorEffects && base->actorEffects->spells) {
            for (std::uint32_t i = 0; i < base->actorEffects->numSpells && i < 512; ++i) { add(base->actorEffects->spells[i], false); }
        }
        json += "],\"skills\":[";
        auto* values = actor->AsActorValueOwner();
        for (int av = 18; av <= 22; ++av) {
            if (av > 18) { json += ','; }
            json += std::to_string(static_cast<int>(values ? values->GetActorValue(static_cast<RE::ActorValue>(av)) : 0.0f));
        }
        return json + "]}";
    }

    std::string Teach(int slot, std::uint32_t formID)
    {
        auto* actor = SlotActor(slot);
        const auto found = byID.find(formID);
        if (!actor) { return "NPC unavailable. Nothing taught."; }
        if (found == byID.end()) { return "That spell is not in the spell tome catalog. Nothing taught."; }
        const auto& entry = catalog[found->second];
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
        if (entry.schoolValue >= 18 && entry.schoolValue <= 22) {
            auto* values = actor->AsActorValueOwner();
            const int skill = values ? static_cast<int>(values->GetActorValue(static_cast<RE::ActorValue>(entry.schoolValue))) : 0;
            if (skill < entry.minimumSkill) {
                result += std::format(" {} needs {} {} to cast it in combat (now {}); it will start using it once the skill gets there.",
                    name, entry.school, entry.minimumSkill, skill);
            }
        }
        if (entry.aiUnlikely) { result += " Note: NPCs rarely or never cast this kind of spell in combat."; }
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
            if (spell) { ids.push_back(spell->GetFormID()); }
        }
        return ids;
    }
    // 0.7.43 Copy NPC: the tome spell a source NPC's spell corresponds to (user 2026-11-10: close variants count):
    // the same spell, else a catalog spell with the same name (FastHealingLeftHand -> the tome's Fast Healing).
    RE::SpellItem* CatalogMatch(const RE::SpellItem* spell)
    {
        if (!spell) { return nullptr; }
        if (const auto it = byID.find(spell->GetFormID()); it != byID.end()) { return catalog[it->second].spell; }
        const char* name = spell->GetName();
        if (!name || !*name) { return nullptr; }
        for (const auto& entry : catalog) {
            if (entry.spell && CopyNpc::SameSpellName(entry.name, name)) { return entry.spell; }
        }
        return nullptr;
    }
}
