#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "VampireExtras.h"
#include "RaceTable.h"
#include "StartupState.h"
#include "BaseAbilities.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <map>
#include <thread>
#include <format>
#include <mutex>
#include <string>
#include <vector>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::VampireExtras
{
    namespace
    {
        void Log(const std::string& message) { Startup::LogBridge(("[NPCB VAMPIRE] " + message).c_str()); }

        struct Record
        {
            const char* plugin;
            std::uint32_t local;
            const char* what;
        };
        // Order matters: 0-2 the stage-1 abilities, 3-10 the drain tiers 00-07, 11 Sun Affects NPC Vampires' sun for NPCs,
        // 12 its player version (never given since 0.7.105, only taken off). Sacrilege (LoreRim) overrides the vanilla
        // records, so they carry its effects there.
        // 0.7.105 (0.7.104 full-LoreRim test, 2026-11-30: Builder vampires lost ~1.3 health per few seconds inside Volkihar
        // Keep): 0.7.95-0.7.104 gave `_SunDamage` (0xD62, "SunDamageforPlayer"). Its last effect drains health whenever
        // the actor has VampireSunDamage01 (which Actor Builder also gives), with no daytime or outdoor check. Castle
        // vampires carry `_SunDamageNPC` (0x801, "SunDamageforNPC"): Vampire keyword, outdoors, 6-20 h (the -Hooded
        // plugin adds its hood checks). Old saves still hold 0xD62: it is in this list so every sync takes it off.
        constexpr std::array<Record, 13> kRecords{{
            {"Skyrim.esm", 0x0C1E8B, "sun weakness (VampireSunDamage01)"},
            {"Skyrim.esm", 0x02E1C3, "frost resistance (AbVampire01)"},
            {"Skyrim.esm", 0x10F1EB, "fire weakness (AbVampire01b)"},
            {"Skyrim.esm", 0x107AA1, "Vampiric Drain tier 0 (CrVampireDrain00)"},
            {"Skyrim.esm", 0x0F5B58, "Vampiric Drain tier 1 (CrVampireDrain01)"},
            {"Skyrim.esm", 0x0F5B59, "Vampiric Drain tier 2 (crVampireDrain02)"},
            {"Skyrim.esm", 0x0F5B5A, "Vampiric Drain tier 3 (crVampireDrain03)"},
            {"Skyrim.esm", 0x0F5B5B, "Vampiric Drain tier 4 (crVampireDrain04)"},
            {"Skyrim.esm", 0x08D5C3, "Vampiric Drain tier 5 (crVampireDrain05)"},
            {"Skyrim.esm", 0x08D5C7, "Vampiric Drain tier 6 (crVampireDrain06)"},
            {"Dawnguard.esm", 0x002838, "Vampiric Drain tier 7 (DLC1crVampireDrain07)"},
            {"SunAffectsNPCVampires.esp", 0x000801, "Sun Affects NPC Vampires sun for NPCs (_SunDamageNPC)"},
            {"SunAffectsNPCVampires.esp", 0x000D62, "Sun Affects NPC Vampires player sun (_SunDamage; removed only)"},
        }};
        constexpr std::size_t kFirstDrain = 3, kSunMod = 11, kOldSun = 12;

        std::once_flag resolveOnce;
        std::array<RE::SpellItem*, kRecords.size()> spells{};
        std::array<bool, 20> missingLogged{};
        // 0.7.96: Actor Builder gave this slot a sun ability in this save (co-saved; a 0.7.95 save: read from the NPC).
        std::mutex sunMutex;
        std::array<bool, 20> sunGiven{};
        std::array<std::chrono::steady_clock::time_point, 20> removedAt{};
        // 0.7.97 (0.7.96 test: the cleanup added +50 on every pass): corrections made this session per slot; past the cap
        // Actor Builder stops for that NPC and says so. A correction is kept only when the modifier really moved.
        constexpr int kMaxCorrections = 3;
        std::array<int, 20> corrections{};

        void Resolve()
        {
            std::call_once(resolveOnce, [] {
                auto* data = RE::TESDataHandler::GetSingleton();
                std::string missing;
                for (std::size_t i = 0; i < kRecords.size(); ++i) {
                    const auto& r = kRecords[i];
                    const bool pluginLoaded = data && data->LookupModByName(r.plugin);
                    spells[i] = pluginLoaded ? data->LookupForm<RE::SpellItem>(r.local, r.plugin) : nullptr;
                    if (!spells[i] && i < kSunMod) { missing += (missing.empty() ? "" : ", ") + std::string(r.what); }
                }
                Log(std::format("Vampire extras: {} of 11 vanilla records found{}; Sun Affects NPC Vampires' _SunDamageNPC {}.",
                    [] { int n = 0; for (std::size_t i = 0; i < kSunMod; ++i) { n += spells[i] ? 1 : 0; } return n; }(),
                    missing.empty() ? std::string() : " (missing: " + missing + ")", spells[kSunMod] ? "found (added too)" : "not loaded (skipped)"));
            });
        }

        RE::Actor* SlotActor(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* actor = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
            auto* base = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
            return actor && base && actor->GetActorBase() == base ? actor : nullptr;
        }

        // 0.7.108: Actor Builder's copy, on the base list (BaseAbilities.h) or an old AddSpell copy (0.7.95-0.7.107).
        bool Added(int slot, RE::Actor* actor, const RE::SpellItem* spell) { return BaseAbilities::Has(slot, actor, spell); }

        const char* What(const RE::SpellItem* spell)
        {
            for (std::size_t i = 0; i < kRecords.size(); ++i) { if (spells[i] == spell) { return kRecords[i].what; } }
            return "?";
        }
    }

    namespace
    {
        // 0.7.96 (0.7.95 test, 2026-11-26): the sun ability's effects are conditional "peak value modifiers" (daytime,
        // outdoors) on the health / magicka / stamina regeneration rates and maximums. The engine left part of that penalty
        // on Actor 2 after it went indoors, through a save and load, and after the ability was removed (Reset):
        // regeneration 50 / 50 / 25 instead of 100. This puts back only that leftover:
        //   - only on a slot Actor Builder gave a sun ability;
        //   - only while no sun effect should apply (the ability is gone, or all its effects are inactive), 3D loaded;
        //   - per actor value the sun abilities change: the modifiers now, minus what the actor's active value effects
        //     add up to; a value another kind of effect also changes (dual value modifiers) is left alone;
        //   - only a shortfall, and at most what the sun abilities could take away.
        void CleanSunLeftover(RE::Actor* actor, int slot, const char* reason)
        {
            auto* magic = actor->AsMagicTarget();
            auto* values = actor->AsActorValueOwner();
            auto* list = magic ? magic->GetActiveEffectList() : nullptr;
            if (!list || !values || !actor->Is3DLoaded()) { return; }
            using A = RE::EffectSetting::Archetype;
            std::map<RE::ActorValue, float> reach;
            bool sunOn = false, sunEffectsSeen = false;
            for (const std::size_t i : {std::size_t{0}, kSunMod, kOldSun}) {
                auto* sun = spells[i];
                if (!sun) { continue; }
                for (auto* effect : sun->effects) {
                    const auto* mgef = effect ? effect->baseEffect : nullptr;
                    if (mgef && (mgef->GetArchetype() == A::kValueModifier || mgef->GetArchetype() == A::kPeakValueModifier) && mgef->IsDetrimental()) {
                        reach[mgef->data.primaryAV] += std::abs(effect->effectItem.magnitude);
                    }
                }
                if (Added(slot, actor, sun)) {
                    for (auto* effect : *list) {
                        if (!effect || effect->spell != sun) { continue; }
                        sunEffectsSeen = true;
                        sunOn = sunOn || effect->flags.none(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled);
                    }
                    if (!sunEffectsSeen) { return; } // just added or just loaded: not settled yet
                }
            }
            if (sunOn) { return; } // daylight outdoors: the penalty is real now
            std::string text;
            for (const auto& [av, most] : reach) {
                float expected = 0.0F;
                bool unknown = false;
                for (auto* effect : *list) {
                    const auto* mgef = effect ? effect->GetBaseObject() : nullptr;
                    if (!mgef || effect->flags.any(RE::ActiveEffect::Flag::kInactive, RE::ActiveEffect::Flag::kDispelled)) { continue; }
                    const auto arch = mgef->GetArchetype();
                    if (arch == A::kDualValueModifier && (mgef->data.primaryAV == av || mgef->data.secondaryAV == av)) { unknown = true; }
                    if ((arch == A::kValueModifier || arch == A::kPeakValueModifier) && mgef->data.primaryAV == av) {
                        expected += (mgef->IsDetrimental() ? -1.0F : 1.0F) * std::abs(effect->magnitude);
                    }
                }
                if (unknown) { continue; }
                const auto modifiers = [&] {
                    return actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIERS::kPermanent, av) +
                        actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIERS::kTemporary, av);
                };
                const float actual = modifiers();
                const float fix = RaceTable::SunLeftoverFix(actual, expected, most);
                if (fix == 0.0F) { continue; }
                if (corrections[static_cast<std::size_t>(slot)] >= kMaxCorrections) {
                    Log(std::format("slot={}: a sun ability penalty seems left behind again ({} {:.0f}), but Actor Builder already corrected this NPC {} times this session: it stops here (no more changes).",
                        slot + 1, static_cast<int>(av), -fix, kMaxCorrections));
                    return;
                }
                // 0.7.97: the MODIFIER is corrected, never the base value (0.7.96 used ModActorValue, which changed the base,
                // so the same leftover was found and "corrected" again on every pass).
                const float before = values->GetActorValue(av);
                const float baseBefore = values->GetBaseActorValue(av);
                // 0.7.113: CommonLibSSE-NG v16 names vtable slot 06 (modifier, value, amount) ModActorValue; the b93280e pin
                // called it RestoreActorValue. Same engine function as 0.7.97-0.7.112. (The old 2-argument ModActorValue,
                // slot 05, which changes the base value, is ModBaseActorValue now.)
                values->ModActorValue(RE::ACTOR_VALUE_MODIFIERS::kPermanent, av, fix);
                if (std::abs(modifiers() - (actual + fix)) > 0.5F) {
                    // Not the modifier: put back whatever the call changed (the base value, or part of the modifier).
                    if (const float moved = modifiers() - actual; moved != 0.0F) { values->ModActorValue(RE::ACTOR_VALUE_MODIFIERS::kPermanent, av, -moved); }
                    if (values->GetBaseActorValue(av) != baseBefore) { values->SetBaseActorValue(av, baseBefore); }
                    corrections[static_cast<std::size_t>(slot)] = kMaxCorrections; // the game did not take it: never try again this session
                    Log(std::format("slot={}: the sun ability penalty on {} could not be corrected (the game did not take it); left as it is.", slot + 1, static_cast<int>(av)));
                    return;
                }
                if (values->GetBaseActorValue(av) != baseBefore) { values->SetBaseActorValue(av, baseBefore); } // the base never changes
                ++corrections[static_cast<std::size_t>(slot)];
                text += std::format("{}{} {:.0f} -> {:.0f}", text.empty() ? "" : ", ", static_cast<int>(av), before, values->GetActorValue(av));
            }
            if (!text.empty()) {
                Log(std::format("slot={}: sun ability penalty left behind by the game put back ({}; actor value numbers: {}).", slot + 1, reason, text));
            }
        }
    }

    void Sync(int slot, const char* reason)
    {
        auto* actor = SlotActor(slot);
        if (!actor || actor->IsDead()) { return; }
        Resolve();
        const auto index = static_cast<std::size_t>(slot);
        bool flagged = false;
        {
            std::scoped_lock lock(sunMutex);
            for (const std::size_t i : {std::size_t{0}, kSunMod, kOldSun}) { if (spells[i] && Added(slot, actor, spells[i])) { sunGiven[index] = true; } }
            flagged = sunGiven[index];
        }
        if (flagged) { CleanSunLeftover(actor, slot, reason); }
        const auto* race = actor->GetRace();
        const auto* file = race ? race->GetFile(0) : nullptr;
        const bool vampire = file && std::string_view(file->GetFilename()) == "Skyrim.esm" && RaceTable::IsVampire(race->GetLocalFormID());
        const int level = actor->GetLevel();
        const auto tier = static_cast<std::size_t>(RaceTable::DrainTier(level));
        std::vector<RaceTable::Extra> owned;
        for (auto* spell : spells) { owned.push_back({spell ? spell->GetFormID() : 0, spell && Added(slot, actor, spell)}); }
        std::vector<std::size_t> wanted;
        if (vampire) {
            wanted = {0, 1, 2, kFirstDrain + tier};
            if (spells[kSunMod]) { wanted.push_back(kSunMod); }
        }
        const auto plan = RaceTable::PlanExtras(owned, wanted);
        // 0.7.108 (BaseAbilities.h): every extra Actor Builder gives goes on the base list, as Spell Perk Item Distributor
        // gives spells; old AddSpell copies leave the reference. The plan above still names what to add and remove; each
        // record goes through BaseAbilities::Apply, which also moves a wanted old copy and never touches spells the
        // record, the race or another mod put on the NPC.
        auto* base = actor->GetActorBase();
        bool removedSun = false, cast = false;
        int migrated = 0;
        for (std::size_t i = 0; i < kRecords.size(); ++i) {
            auto* spell = spells[i];
            if (!spell) { continue; }
            const bool want = std::find(wanted.begin(), wanted.end(), i) != wanted.end();
            const auto change = BaseAbilities::Apply(slot, actor, base, spell, want);
            cast = cast || change.needsCast;
            if (want && change.droppedAdded) { ++migrated; }
            if (want && change.addedBase && !change.droppedAdded) { Log(std::format("slot={} added {} (level {}; {}).", slot + 1, What(spell), level, reason)); }
            if (!want && (change.removedBase || change.droppedAdded)) {
                Log(std::format("slot={} removed {} ({}{}).", slot + 1, What(spell), reason,
                    change.dispelled ? std::format("; {} running effect(s) ended", change.dispelled) : std::string()));
                removedSun = removedSun || i == 0 || i == kSunMod || i == kOldSun;
            }
        }
        if (migrated) {
            Log(std::format("slot={}: {} vampire extra(s) moved from the NPC reference (AddSpell, Actor Builder 0.7.107 and older) to the base spell list ({}).", slot + 1, migrated, reason));
        }
        if (cast) { BaseAbilities::Refresh(actor, slot, reason); }
        if (removedSun) {
            // The game takes the ability's effects off over the next frames: check for a left-behind penalty in 3 s.
            { std::scoped_lock lock(sunMutex); removedAt[index] = std::chrono::steady_clock::now(); }
            std::thread([slot, token = Startup::generation.load()] { // 1.1.0: never acts in a save loaded meanwhile
                std::this_thread::sleep_for(std::chrono::seconds(3));
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([slot, token] { if (token == Startup::generation.load()) { Sync(slot, "after the sun ability was removed"); } });
                }
            }).detach();
        } else if (!vampire) {
            // Settled on a normal race: no sun ability, nothing left behind (the check above ran): stop watching.
            std::scoped_lock lock(sunMutex);
            if (sunGiven[index] && std::chrono::steady_clock::now() - removedAt[index] > std::chrono::seconds(10) && actor->Is3DLoaded()) { sunGiven[index] = false; }
        }
        if (plan.skipped && !missingLogged[static_cast<std::size_t>(slot)]) {
            missingLogged[static_cast<std::size_t>(slot)] = true;
            Log(std::format("slot={}: {} vampire extra(s) skipped: the game has no such record.", slot + 1, plan.skipped));
        }
    }

    void Save(SKSE::SerializationInterface* intfc)
    {
        std::array<std::uint8_t, 20> flags{};
        {
            std::scoped_lock lock(sunMutex);
            for (std::size_t i = 0; i < 20; ++i) { flags[i] = sunGiven[i] ? 1 : 0; }
        }
        if (intfc->OpenRecord(kSunRecord, kSunVersion)) { intfc->WriteRecordData(flags.data(), static_cast<std::uint32_t>(flags.size())); }
    }

    void LoadRecord(SKSE::SerializationInterface* intfc, std::uint32_t version, std::uint32_t length)
    {
        if (version != kSunVersion || length != 20) { return; }
        std::array<std::uint8_t, 20> flags{};
        if (intfc->ReadRecordData(flags.data(), 20) != 20) { return; }
        std::scoped_lock lock(sunMutex);
        for (std::size_t i = 0; i < 20; ++i) { sunGiven[i] = flags[i] != 0; }
    }

    void Revert()
    {
        std::scoped_lock lock(sunMutex);
        sunGiven.fill(false);
        corrections.fill(0); // a new save / game starts its own count
    }

    bool IsExtra(const RE::SpellItem* spell)
    {
        if (!spell) { return false; }
        Resolve();
        for (auto* s : spells) { if (s == spell) { return true; } }
        return false;
    }
}
