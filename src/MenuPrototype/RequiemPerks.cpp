#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "RequiemPerks.h"
#include "RequiemRules.h"
#include "PathText.h"
#include "PrismaProtocol.h"
#include "Settings.h"
#include "RaceTable.h"
#include "VampireExtras.h"
#include "BaseAbilities.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::RequiemPerks
{
    namespace
    {
        namespace R = RequiemRules;
        void Log(const std::string& message) { Startup::LogBridge(("[NPCB REQUIEM PERKS] " + message).c_str()); }

        // The keyword Requiem Auto NPC Patcher writes onto every NPC it balances; its class/race rules start from it.
        constexpr const char* kForced = "ActorRebalancedForRequiem";
        // 0.7.132 (item 99, test 0825): the patcher's own opt-out keywords. Its SPID rules for the per-level Health/Magicka/
        // Stamina abilities (and the negative health offsets) all read "-reqRebalanceIgnoreHealth" or
        // "-reqRebalanceIgnoreNegativeOffset". LoreRim's Synthesis rule file lists CLASSES (CombatMageNecro, Brelyna's class,
        // ...) as Battle mages, so an Actor given such a class by Load NPC got those abilities from SPID on every load.
        // Actor Builder puts both keywords on the 20 Actor records at data load, so SPID never gives them.
        constexpr std::array<const char*, 2> kOptOut{"reqRebalanceIgnoreHealth", "reqRebalanceIgnoreNegativeOffset"};
        static_assert(sizeof(RE::CLASS_DATA::SkillWeights) == 18); // read as 18 bytes by RequiemRules::GuessFromSkills
        // 0.7.127: the codes RequiemRules::IsStatAbility compares against.
        static_assert(static_cast<int>(RE::EffectSetting::Archetype::kValueModifier) == R::kArchetypeValueModifier);
        static_assert(static_cast<int>(RE::EffectSetting::Archetype::kPeakValueModifier) == R::kArchetypePeakValueModifier);
        static_assert(static_cast<int>(RE::ActorValue::kHealth) == R::kAvHealth && static_cast<int>(RE::ActorValue::kMagicka) == R::kAvMagicka &&
            static_cast<int>(RE::ActorValue::kStamina) == R::kAvStamina);

        std::vector<R::Rule> rules;
        std::vector<std::string> files;
        std::unordered_map<std::string, RE::TESForm*> formCache; // FormID tokens of form filters and rule forms
        std::set<RE::BGSPerk*> rulePerks;
        std::vector<RE::SpellItem*> ruleSpells;                  // every spell these rules can give (NPCB owns them on Actors)
        // 0.7.127 (RequiemRules::IsStatAbility): the rule spells that are Health/Magicka/Stamina abilities. Never given to
        // Actors; still in ruleSpells so every sync takes old copies off (and ends their saved running effects).
        std::set<RE::SpellItem*> statSpells;
        std::atomic<bool> available{false};
        std::string status = "Requiem Auto NPC Patcher's rule files were not looked for yet.";

        std::array<std::set<RE::BGSPerk*>, 20> addedPerks{};   // base perks NPCB added this session (base data is not saved)
        std::array<std::set<RE::BGSPerk*>, 20> recordPerks{};  // on the base when the game finished loading data
        std::array<std::set<RE::SpellItem*>, 20> recordSpells{};
        std::array<std::string, 20> lastCategory{};
        std::array<bool, 20> lastGuessed{};                       // 0.7.76: the type was guessed from the class's skills
        std::array<std::string, 20> lastSummary{};
        // 0.7.78 (user 2026-11-22: counts that match everywhere): everything Requiem's rules give each NPC at the last sync,
        // including what was already on it (the record, or the same rule files applied by Spell Perk Item Distributor).
        std::array<std::set<RE::BGSPerk*>, 20> lastWantPerks{};
        std::array<std::set<RE::SpellItem*>, 20> lastWantSpells{};
        std::array<int, 20> lastAlready{};
        std::array<std::set<RE::SpellItem*>, 20> lastStatLeftOut{}; // 0.7.127: stat abilities the rules name, not given
        std::array<bool, 20> statLogged{};                          // 0.7.127: the per-Actor stat line was written this session

        RE::TESNPC* SlotBase(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            return slot >= 0 && slot < 20 && data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
        }
        RE::Actor* SlotActor(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* actor = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
            return actor && actor->GetActorBase() == SlotBase(slot) ? actor : nullptr;
        }
        int SlotOf(RE::Actor* actor)
        {
            for (int slot = 0; slot < 20 && actor; ++slot) {
                if (SlotActor(slot) == actor) { return slot; }
            }
            return -1;
        }

        RE::TESForm* Resolve(const std::string& token)
        {
            if (auto it = formCache.find(token); it != formCache.end()) { return it->second; }
            std::uint32_t id = 0;
            std::string plugin;
            RE::TESForm* form = nullptr;
            if (R::SplitFormID(token, id, plugin)) {
                if (auto* data = RE::TESDataHandler::GetSingleton()) { form = data->LookupForm(id, plugin); }
            } else {
                form = RE::TESForm::LookupByEditorID(token);
            }
            formCache.emplace(token, form);
            return form;
        }

        std::string EditorID(const RE::TESForm* form)
        {
            const char* id = form ? form->GetFormEditorID() : nullptr;
            return id && *id ? std::string(id) : std::string{};
        }

        void AddKeywords(std::set<std::string>& out, RE::BGSKeywordForm* form)
        {
            for (std::uint32_t i = 0; form && i < form->numKeywords; ++i) {
                if (auto* kw = form->keywords[i]) { if (const auto id = EditorID(kw); !id.empty()) { out.insert(R::Lower(id)); } }
            }
        }

        // 0.7.95 (user 2026-11-25/26: vampire Actors keep their class perks, without Requiem's 0x8A5): on a vampire
        // race the patcher's rules read the NORMAL race (its EditorID, keywords and FormID; no Vampire keyword), so the
        // class perks and attribute abilities match as on the normal race and 0x8A5 (which needs Vampire) never does.
        RE::TESRace* RuleRace(RE::TESRace* race)
        {
            const auto* file = race ? race->GetFile(0) : nullptr;
            if (!file || std::string_view(file->GetFilename()) != "Skyrim.esm" || !RaceTable::IsVampire(race->GetLocalFormID())) { return race; }
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* normal = data ? data->LookupForm<RE::TESRace>(RaceTable::NormalOf(race->GetLocalFormID()), "Skyrim.esm") : nullptr;
            return normal ? normal : race;
        }

        R::Result Evaluate(RE::Actor* actor, RE::TESNPC* base, const std::vector<std::string>& forced)
        {
            auto* race = RuleRace(actor ? actor->GetRace() : base->race);
            R::Npc npc;
            AddKeywords(npc.keywords, base);
            // 0.7.132: the opt-out keywords are Actor Builder's own (DataLoaded); its reading of the rules ignores them, so
            // the log still names the stat abilities the rules would give (they are left out anyway, 0.7.127).
            for (const char* id : kOptOut) { npc.keywords.erase(R::Lower(id)); }
            AddKeywords(npc.keywords, race);
            if (const auto id = EditorID(base); !id.empty()) { npc.names.insert(R::Lower(id)); }
            if (const char* name = base->GetFullName(); name && *name) { npc.names.insert(R::Lower(name)); }
            const auto raceID = R::Lower(EditorID(race));
            const auto* file = base->GetFile(0);
            const auto pluginName = R::Lower(file ? std::string(file->GetFilename()) : std::string{});
            npc.formMatches = [&](const std::string& token) {
                std::uint32_t id = 0;
                std::string plugin;
                if (!R::SplitFormID(token, id, plugin)) {
                    const auto lower = R::Lower(token);
                    if (lower == raceID || lower == pluginName) { return true; }
                    if (auto* f = Resolve(token)) {
                        if (f == race || f == base || f == base->npcClass) { return true; }
                    }
                    return false;
                }
                auto* form = Resolve(token);
                if (!form) { return false; }
                if (form == base || form == base->npcClass || form == race) { return true; }
                if (auto* kw = form->As<RE::BGSKeyword>()) { return base->HasKeyword(kw) || (race && race->HasKeyword(kw)); }
                if (auto* faction = form->As<RE::TESFaction>()) { return actor ? actor->IsInFaction(faction) : false; }
                return false;
            };
            return R::Evaluate(rules, npc, forced);
        }

        std::string Name(const RE::TESForm* form)
        {
            const auto* full = form ? form->As<RE::TESFullName>() : nullptr;
            const char* name = full ? full->GetFullName() : nullptr;
            if (name && *name) { return name; }
            // 0.7.78 (user 2026-11-22: a Requiem spell was shown as a bare code): say that the form has no name.
            const auto id = EditorID(form);
            return !form ? std::string("(none)") : "(no name) " + (!id.empty() ? id : std::format("{:08X}", form->GetFormID()));
        }
        // 0.7.132: log lines name the Actor as the game shows it ("Penny"), not the blank record name ("Actor F7").
        std::string ActorName(RE::Actor* actor)
        {
            const char* shown = actor ? actor->GetDisplayFullName() : nullptr;
            return shown && *shown ? std::string(shown) : Name(actor ? actor->GetActorBase() : nullptr);
        }
        std::string Plugin(const RE::TESForm* form)
        {
            const auto* file = form ? form->GetFile(0) : nullptr;
            return file ? std::string(file->GetFilename()) : std::string{};
        }

        void SyncNow(int slot, const char* reason)
        {
            auto* base = SlotBase(slot);
            auto* actor = SlotActor(slot);
            // Not available or dead: keep what it has (the next sync after it loads / is revived fixes it).
            if (!base || !actor || actor->IsDead()) { return; }
            VampireExtras::Sync(slot, reason); // 0.7.95: the vampire extras follow the race and level, Requiem or not
            const bool on = available.load() && Settings::requiemPerks.load();
            std::set<RE::BGSPerk*> wantPerks;
            std::set<RE::SpellItem*> wantSpells;
            std::string category;
            bool guessed = false;
            if (on) {
                auto result = Evaluate(actor, base, {kForced});
                category = R::Category(result);
                // 0.7.76 (user 2026-11-19, "Guess from skills"): a class the patcher's lists don't name gets its type from
                // its skill weights; Requiem's other rules then apply as they would to that type. Listed classes unchanged.
                if (category.empty() && base->npcClass) {
                    if (const auto guess = R::GuessFromSkills(reinterpret_cast<const std::uint8_t(&)[18]>(base->npcClass->data.skillWeights));
                        !guess.keyword.empty()) {
                        result = Evaluate(actor, base, {kForced, guess.keyword});
                        category = R::Category(result);
                        guessed = !category.empty();
                    }
                }
                for (const auto& token : result.perks) { if (auto* p = Resolve(token); p && p->Is(RE::FormType::Perk)) { wantPerks.insert(p->As<RE::BGSPerk>()); } }
                for (const auto& token : result.spells) { if (auto* s = Resolve(token); s && s->Is(RE::FormType::Spell)) { wantSpells.insert(s->As<RE::SpellItem>()); } }
            }
            // 0.7.127: the patcher's Health/Magicka/Stamina abilities are left out (RequiemRules::IsStatAbility).
            std::set<RE::SpellItem*> statLeftOut;
            for (auto it = wantSpells.begin(); it != wantSpells.end();) {
                if (statSpells.contains(*it)) { statLeftOut.insert(*it); it = wantSpells.erase(it); } else { ++it; }
            }
            // 1.0.1 (item 99): a perk whose entry is one of those abilities is left out too. Requiem's "Fortitude"
            // (RequiemPatcherKeyword.esp 0x8A8, given to Warriors and Battle mages) has a single Ability entry,
            // Fortify Health Per Level Warrior (0x88C): the game re-applied it each time the Actor loaded, and the spell
            // loop below removed it again. Not given, nothing comes back; the mine loop takes it off Actors that have it.
            std::vector<std::string> statPerksLeftOut;
            for (auto it = wantPerks.begin(); it != wantPerks.end();) {
                bool stat = false;
                for (auto* entry : (*it)->perkEntries) {
                    if (entry && entry->GetType() == RE::PERK_ENTRY_TYPE::kAbility) {
                        auto* ability = static_cast<RE::BGSAbilityPerkEntry*>(entry)->ability;
                        if (ability && statSpells.contains(ability)) {
                            stat = true;
                            statPerksLeftOut.push_back(std::format("perk {} {:08X} (its ability: {} {:08X})", Name(*it), (*it)->GetFormID(),
                                Name(ability), ability->GetFormID()));
                            break;
                        }
                    }
                }
                if (stat) { it = wantPerks.erase(it); } else { ++it; }
            }
            const bool loaded3D = actor->Is3DLoaded();
            int added = 0, removed = 0, spellsAdded = 0, spellsRemoved = 0;
            auto& mine = addedPerks[slot];
            for (auto it = mine.begin(); it != mine.end();) {
                if (wantPerks.contains(*it)) { ++it; continue; }
                auto* perk = *it;
                if (base->RemovePerk(perk)) {
                    // As Papyrus Extender's RemoveBasePerk: take the perk's entries off the live actor too.
                    if (loaded3D) { for (auto* entry : perk->perkEntries) { if (entry) { entry->RemovePerkEntry(actor); } } }
                    ++removed;
                }
                it = mine.erase(it);
            }
            for (auto* perk : wantPerks) {
                if (mine.contains(perk) || base->GetPerkIndex(perk)) { continue; } // already there (record, SPID, another mod): not ours
                if (base->AddPerk(perk, 1)) {
                    // Not loaded: the game applies base perks itself when the actor loads.
                    if (loaded3D) { for (auto* entry : perk->perkEntries) { if (entry) { entry->ApplyPerkEntry(actor); } } }
                    mine.insert(perk);
                    ++added;
                }
            }
            // 0.7.108 (BaseAbilities.h): the abilities go on the base list, as Spell Perk Item Distributor gives them; old
            // AddSpell copies (0.7.60-0.7.107) are taken off the reference. Record, race and other mods' spells untouched.
            int migrated = 0, statEnded = 0;
            bool cast = false;
            std::vector<std::string> statRemoved;
            for (auto* spell : ruleSpells) {
                const bool want = wantSpells.contains(spell);
                const auto change = BaseAbilities::Apply(slot, actor, base, spell, want);
                if (statSpells.contains(spell)) {
                    // 0.7.127: also the effects an older build's copy left running (saved with the NPC, on no list now).
                    const int ended = BaseAbilities::EndLeftoverEffects(actor, base, spell);
                    statEnded += ended + change.dispelled;
                    if (change.droppedAdded || change.removedBase || ended > 0) {
                        statRemoved.push_back(std::format("{} {:08X}", Name(spell), spell->GetFormID()));
                    }
                }
                spellsAdded += change.addedBase ? 1 : 0;
                spellsRemoved += change.removedBase || (!want && change.droppedAdded) ? 1 : 0;
                migrated += want && change.droppedAdded ? 1 : 0;
                cast = cast || change.needsCast;
            }
            if (cast) { BaseAbilities::Refresh(actor, slot, reason); }
            if (migrated) {
                Log(std::format("Slot {} ({}): {} Requiem abilit{} moved from the NPC reference (AddSpell, Actor Builder 0.7.107 and older) to the base spell list.",
                    slot + 1, reason, migrated, migrated == 1 ? "y" : "ies"));
            }
            // 0.7.78: perks the rules give that the NPC already had (skipped above, not Actor Builder's) count too.
            int already = 0;
            for (auto* perk : wantPerks) { if (!mine.contains(perk) && base->GetPerkIndex(perk)) { ++already; } }
            for (auto* spell : wantSpells) { if (BaseAbilities::OnRecordOrRace(slot, actor, base, spell)) { ++already; } }
            lastCategory[slot] = category;
            lastGuessed[slot] = guessed;
            lastWantPerks[slot] = wantPerks;
            lastWantSpells[slot] = wantSpells;
            lastAlready[slot] = already;
            lastStatLeftOut[slot] = statLeftOut;
            if (!statRemoved.empty() || (!statLogged[slot] && !statLeftOut.empty())) {
                std::string left, removedText;
                for (auto* spell : statLeftOut) { left += (left.empty() ? "" : ", ") + std::format("{} {:08X}", Name(spell), spell->GetFormID()); }
                for (const auto& text : statPerksLeftOut) { left += (left.empty() ? "" : ", ") + text; }
                for (const auto& text : statRemoved) { removedText += (removedText.empty() ? "" : ", ") + text; }
                Log(std::format("Slot {} ({}): {}: Requiem stat abilities (Health/Magicka/Stamina) not given: {}. Removed from this NPC now: {}{}.",
                    slot + 1, reason, ActorName(actor), left.empty() ? std::string("none for its type") : left,
                    removedText.empty() ? std::string("none (it had none)") : removedText,
                    statEnded ? std::format(" ({} running effect{} ended)", statEnded, statEnded == 1 ? "" : "s") : std::string{}));
                statLogged[slot] = true;
            }
            const auto summary = std::format("{} perk{} and {} abilit{} from Requiem's rules ({} of them already on the NPC; Actor Builder gave {} perk{})",
                wantPerks.size(), wantPerks.size() == 1 ? "" : "s", wantSpells.size(), wantSpells.size() == 1 ? "y" : "ies", already,
                mine.size(), mine.size() == 1 ? "" : "s");
            if (added || removed || spellsAdded || spellsRemoved || summary != lastSummary[slot]) {
                Log(std::format("Slot {} ({}): {}{} -> {} (+{} -{} perks, +{} -{} abilities){}.", slot + 1, reason,
                    ActorName(actor),
                    category.empty() ? std::string{} : " as Requiem " + category + (guessed ? " (guessed from the class's skills)" : ""), summary, added, removed, spellsAdded, spellsRemoved,
                    on ? "" : available.load() ? " [switched off in Settings]" : " [no Requiem rule files]"));
            }
            lastSummary[slot] = summary;
        }

        // Papyrus (controller, end of ApplyClassStats: every class change, race change, Reset, preset load, level sync).
        void SyncRequiemPerks(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            const auto id = actor ? actor->GetFormID() : 0;
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([id] {
                    auto* a = RE::TESForm::LookupByID<RE::Actor>(id);
                    if (const int slot = SlotOf(a); slot >= 0) { SyncNow(slot, "class/race stats"); }
                });
            }
        }
        bool Register(RE::BSScript::IVirtualMachine* vm)
        {
            if (!vm) { return false; }
            vm->RegisterFunction("SyncRequiemPerks", "NPCBAppearance", SyncRequiemPerks);
            return true;
        }
    }

    void Initialize()
    {
        if (const auto* papyrus = SKSE::GetPapyrusInterface()) { papyrus->Register(Register); }
    }

    void DataLoaded()
    {
        namespace fs = std::filesystem;
        std::vector<fs::path> found;
        std::error_code error;
        for (fs::directory_iterator it("Data", error), end; !error && it != end; it.increment(error)) {
            const auto name = R::Lower(PathText(it->path().filename()));
            std::error_code fileError; // 1.1.0-test19: its own, so one unreadable entry no longer ends the search
            if (it->is_regular_file(fileError) && name.ends_with("_distr.ini") && name.find("requiemautopatcher") != std::string::npos) {
                found.push_back(it->path());
            }
        }
        std::sort(found.begin(), found.end(), [](const fs::path& a, const fs::path& b) { return R::Lower(PathText(a.filename())) < R::Lower(PathText(b.filename())); });
        int unsupported = 0, perkRules = 0, spellRules = 0, keywordRules = 0, missing = 0;
        for (const auto& path : found) {
            std::ifstream in(path, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            auto parsed = R::Parse(text.str());
            unsupported += parsed.unsupported;
            files.push_back(PathText(path.filename()));
            for (auto& rule : parsed.rules) { rules.push_back(std::move(rule)); }
        }
        for (const auto& rule : rules) {
            if (rule.kind == R::Kind::Keyword) { ++keywordRules; continue; }
            auto* form = Resolve(rule.form);
            if (rule.kind == R::Kind::Perk) {
                ++perkRules;
                if (form && form->Is(RE::FormType::Perk)) { rulePerks.insert(form->As<RE::BGSPerk>()); } else { ++missing; }
            } else {
                ++spellRules;
                auto* spell = form ? form->As<RE::SpellItem>() : nullptr;
                if (spell && std::find(ruleSpells.begin(), ruleSpells.end(), spell) == ruleSpells.end()) { ruleSpells.push_back(spell); }
                if (!spell) { ++missing; }
            }
        }
        // 0.7.127: which rule spells are stat abilities, from the winning records' effect data.
        std::string statNames;
        for (auto* spell : ruleSpells) {
            std::vector<R::EffectFacts> facts;
            for (const auto* effect : spell->effects) {
                const auto* mgef = effect ? effect->baseEffect : nullptr;
                R::EffectFacts f;
                if (mgef) { f.archetype = static_cast<int>(mgef->GetArchetype()); f.actorValue = static_cast<int>(mgef->data.primaryAV); }
                facts.push_back(f);
            }
            if (R::IsStatAbility(spell->GetSpellType() == RE::MagicSystem::SpellType::kAbility, facts)) {
                statSpells.insert(spell);
                statNames += (statNames.empty() ? "" : ", ") + std::format("{} {:08X}", Name(spell), spell->GetFormID());
            }
        }
        available.store(!files.empty() && !rulePerks.empty());
        status = files.empty() ? std::string("Requiem Auto NPC Patcher's rule files are not in this load order: nothing to apply.") :
            std::format("Read {} rule file(s) of Requiem Auto NPC Patcher: {} perk, {} ability and {} keyword rules ({} distinct perks, {} abilities{}{}). "
                "Actors get the perks and {} of the abilities; the {} health/magicka/stamina per-level abilities are left out (Actor Builder's classes already grow those).",
                files.size(), perkRules, spellRules, keywordRules, rulePerks.size(), ruleSpells.size(),
                missing ? std::format("; {} rule form(s) not in the load order", missing) : std::string{},
                unsupported ? std::format("; {} rule(s) with level/trait/chance filters skipped", unsupported) : std::string{},
                ruleSpells.size() - statSpells.size(), statSpells.size());
        Log(status + (files.empty() ? std::string{} : " Files: " + [&] { std::string s; for (const auto& f : files) { s += (s.empty() ? "" : ", ") + f; } return s; }()));
        if (!statNames.empty()) { Log("Stat abilities left out for Actors (0.7.127): " + statNames + "."); }
        for (int slot = 0; slot < 20; ++slot) {
            auto* base = SlotBase(slot);
            if (!base) { continue; }
            for (std::uint32_t i = 0; i < base->perkCount; ++i) { if (base->perks[i].perk) { recordPerks[slot].insert(base->perks[i].perk); } }
            if (const auto* effects = base->actorEffects) {
                for (std::uint32_t i = 0; effects->spells && i < effects->numSpells; ++i) { if (effects->spells[i]) { recordSpells[slot].insert(effects->spells[i]); } }
            }
        }
        // 0.7.132 (item 99): Requiem's own opt-out keywords on the 20 Actor records (base data, not saved: done at every
        // game start, before any save loads). Spell Perk Item Distributor reads them when it hands out an NPC's spells.
        std::string optOut;
        int marked = 0;
        for (const char* id : kOptOut) {
            auto* keyword = RE::TESForm::LookupByEditorID<RE::BGSKeyword>(id);
            if (!keyword) { continue; }
            optOut += (optOut.empty() ? "" : ", ") + std::string(id);
            for (int slot = 0; slot < 20; ++slot) {
                if (auto* base = SlotBase(slot); base && !base->HasKeyword(keyword) && base->AddKeyword(keyword)) { ++marked; }
            }
        }
        if (!optOut.empty()) {
            Log(std::format("Requiem's opt-out keywords {} put on the Actor records ({} added): Spell Perk Item Distributor does not give "
                "Actors Requiem's per-level Health/Magicka/Stamina abilities, whatever their class.", optOut, marked));
        }
    }

    void Sync(int slot) { SyncNow(slot, "menu class change"); }

    void SyncAll(const char* reason)
    {
        for (int slot = 0; slot < 20; ++slot) { SyncNow(slot, reason); }
    }

    void QueueSyncAll(const char* reason)
    {
        if (auto* tasks = SKSE::GetTaskInterface()) { tasks->AddTask([reason] { SyncAll(reason); }); }
    }

    bool Available() { return available.load(); }
    std::string StatusText() { return status; }

    std::string PerksInfoJson(int slot)
    {
        using Prisma::Protocol::Quote;
        auto* actor = SlotActor(slot);
        auto* base = SlotBase(slot);
        std::string json = "{\"slot\":" + std::to_string(slot) + ",\"available\":" + (available.load() ? "true" : "false") +
            ",\"enabled\":" + (Settings::requiemPerks.load() ? "true" : "false") + ",\"status\":" + Quote(status) +
            ",\"category\":" + Quote(slot >= 0 && slot < 20 ? lastCategory[slot] : std::string{}) +
            ",\"guessed\":" + (slot >= 0 && slot < 20 && lastGuessed[slot] ? "true" : "false");
        if (!actor || !base) { return json + ",\"perks\":[],\"spells\":[],\"effects\":[]}"; }
        // 0.7.78: what the rules give, the same numbers as the log ("rule" marks each such row below).
        json += std::format(",\"ruleCount\":{{\"perks\":{},\"abilities\":{},\"already\":{},\"statLeftOut\":{}}}", lastWantPerks[slot].size(), lastWantSpells[slot].size(), lastAlready[slot],
            lastStatLeftOut[slot].size());
        auto describe = [](RE::TESDescription* description, RE::TESForm* parent) {
            if (!description) { return std::string{}; }
            RE::BSString text;
            description->GetDescription(text, parent);
            return std::string(text.c_str() ? text.c_str() : "");
        };
        auto number = [](float value) { return std::format("{:.4g}", value); };
        // Perks on the base record now (the true state, whoever added them).
        std::string perks;
        for (std::uint32_t i = 0; i < base->perkCount; ++i) {
            auto* perk = base->perks[i].perk;
            if (!perk) { continue; }
            const char* source = addedPerks[slot].contains(perk) ? "requiem" : recordPerks[slot].contains(perk) ? "record" : "game";
            perks += (perks.empty() ? "" : ",") + std::string("{\"id\":\"") + std::format("{:08X}", perk->GetFormID()) + "\",\"name\":" + Quote(Name(perk)) +
                ",\"plugin\":" + Quote(Plugin(perk)) + ",\"rank\":" + std::to_string(base->perks[i].currentRank) + ",\"source\":\"" + source + "\"" +
                ",\"rule\":" + (lastWantPerks[slot].contains(perk) ? "true" : "false") +
                ",\"hidden\":" + (perk->data.hidden ? "true" : "false") + ",\"playable\":" + (perk->data.playable ? "true" : "false") +
                ",\"desc\":" + Quote(describe(perk, perk)) + "}";
        }
        // Spells: on the record (base list), added to the reference, and the race's.
        std::string spells;
        std::set<RE::SpellItem*> seen;
        auto addSpell = [&](RE::SpellItem* spell, const char* source) {
            if (!spell || !seen.insert(spell).second) { return; }
            const auto type = spell->GetSpellType();
            using T = RE::MagicSystem::SpellType;
            const char* kind = type == T::kAbility ? "ability" : type == T::kPower ? "power" : type == T::kLesserPower ? "lesser" :
                type == T::kSpell ? "spell" : type == T::kVoicePower ? "voice" : type == T::kDisease ? "disease" : "other";
            std::string lines;
            for (const auto* effect : spell->effects) {
                const auto* mgef = effect ? effect->baseEffect : nullptr;
                if (!mgef) { continue; }
                const auto mag = number(effect->effectItem.magnitude), dur = std::to_string(effect->effectItem.duration);
                lines += (lines.empty() ? "" : ",") + std::string("{\"name\":") + Quote(Name(mgef)) + ",\"magnitude\":" + mag +
                    ",\"duration\":" + dur + ",\"desc\":" + Quote(R::FillPlaceholders(mgef->magicItemDescription.c_str() ? mgef->magicItemDescription.c_str() : "", mag, dur)) + "}";
            }
            // 0.7.108: Actor Builder's Requiem abilities are on the base list now (old saves: still added until the next sync).
            const bool requiem = std::find(ruleSpells.begin(), ruleSpells.end(), spell) != ruleSpells.end() &&
                (std::string_view(source) == "added" || BaseAbilities::Ours(slot, spell));
            spells += (spells.empty() ? "" : ",") + std::string("{\"id\":\"") + std::format("{:08X}", spell->GetFormID()) + "\",\"name\":" + Quote(Name(spell)) +
                ",\"plugin\":" + Quote(Plugin(spell)) + ",\"type\":\"" + kind + "\",\"source\":\"" + (requiem ? "requiem" : source) + "\"" +
                ",\"rule\":" + (lastWantSpells[slot].contains(spell) ? "true" : "false") +
                ",\"desc\":" + Quote(describe(spell, spell)) + ",\"effects\":[" + lines + "]}";
        };
        if (const auto* effects = base->actorEffects) {
            for (std::uint32_t i = 0; effects->spells && i < effects->numSpells; ++i) {
                addSpell(effects->spells[i], recordSpells[slot].contains(effects->spells[i]) ? "record" : "game");
            }
        }
        for (auto* spell : actor->GetActorRuntimeData().addedSpells) { addSpell(spell, "added"); }
        if (auto* race = actor->GetRace(); race && race->actorEffects) {
            for (std::uint32_t i = 0; race->actorEffects->spells && i < race->actorEffects->numSpells; ++i) { addSpell(race->actorEffects->spells[i], "race"); }
        }
        // Active effects now (racial and perk abilities run this way too).
        std::string effects;
        auto* magic = actor->AsMagicTarget();
        if (auto* list = magic ? magic->GetActiveEffectList() : nullptr) {
            for (auto* effect : *list) {
                if (!effect) { continue; }
                const auto* mgef = effect->GetBaseObject();
                const auto mag = number(effect->magnitude), dur = number(effect->duration);
                std::string caster;
                if (auto ref = effect->caster.get(); ref && ref.get() != actor) { caster = Name(ref->GetActorBase()); }
                const bool inactive = effect->flags.any(RE::ActiveEffect::Flag::kInactive);
                effects += (effects.empty() ? "" : ",") + std::string("{\"name\":") + Quote(Name(mgef)) + ",\"plugin\":" + Quote(Plugin(mgef)) +
                    ",\"spell\":" + Quote(effect->spell ? Name(effect->spell) : std::string{}) + ",\"spellPlugin\":" + Quote(Plugin(effect->spell)) +
                    ",\"magnitude\":" + mag + ",\"duration\":" + dur + ",\"elapsed\":" + number(effect->elapsedSeconds) +
                    ",\"inactive\":" + (inactive ? "true" : "false") + ",\"caster\":" + Quote(caster) +
                    ",\"desc\":" + Quote(R::FillPlaceholders(mgef && mgef->magicItemDescription.c_str() ? mgef->magicItemDescription.c_str() : "", mag, dur)) + "}";
            }
        }
        return json + ",\"perks\":[" + perks + "],\"spells\":[" + spells + "],\"effects\":[" + effects + "]}";
    }
}
