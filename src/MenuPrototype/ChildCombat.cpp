#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "ChildCombat.h"
#include "ChildSize.h" // 1.1.0-test15: the size rules, tested without the game
#include "SolCitrinInput.h"
#include "RaceTable.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <vector>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>
#include <format>

// 1.0.1-test7 child Actors, route C. Spot list (Address Library IDs for 1.6.1170 and 1.7.104, offsets) and hook shapes
// adapted from powerofthree's Slayable Offspring SKSE 2.2.0 (src/Hooks.cpp) and Savage Offspring SKSE 2.2.0 (src/Hooks.cpp),
// GPL-3.0. Where po3 writes "call [rax+830h]" (always false, for every child) Actor Builder writes a call to its own check,
// which answers false only for its own child Actors and asks the real IsChild for everyone else.
namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::ChildCombat
{
    namespace
    {
        void Log(const std::string& text) { Startup::LogBridge(("ChildCombat: " + text).c_str()); }

        std::array<const RE::TESNPC*, 20> bases{};
        std::array<const RE::TESRace*, 4> races{};
        std::atomic<std::uint32_t> noFight{0}; // bit set = "Child can fight" off
        // 1.0.2-test13 (item 120): the patches go in at kPostPostLoad, the forms above are cached at kDataLoaded. Until
        // DataLoaded() opens this, no Actor counts as an Actor Builder child (every hook gives the game's own answer).
        SolCitrinInput::Gate dataReady;
        constexpr std::uint32_t kRecord = 'CHLD', kVersion = 1;
        // 1.1.0-test15 (item 124): each child's own reference scale (percent, 0 = none seen yet). Without it a child that is
        // too big right after a load could only go back to 100%, not to its own height.
        constexpr std::uint32_t kSizeRecord = 'CHSZ', kSizeVersion = 1;
        std::array<ChildSize::State, 20> sizeStates{}; // SizeCheck (main thread)

        int SlotOf(const RE::Actor* actor) noexcept
        {
            const auto* base = actor ? actor->GetActorBase() : nullptr;
            if (!base) { return -1; }
            for (int i = 0; i < 20; ++i) { if (bases[static_cast<std::size_t>(i)] == base) { return i; } }
            return -1;
        }

        // The game's own IsChild (TESObjectREFR vtable 0x5E): the vanilla answer for everyone else.
        bool RealIsChild(RE::TESObjectREFR* ref) { return ref && ref->IsChild(); }

        RE::Actor* AsActor(RE::TESObjectREFR* ref) noexcept
        {
            if (!ref) { return nullptr; }
            const auto type = ref->GetFormType();
            return type == RE::FormType::ActorCharacter ? static_cast<RE::Actor*>(ref) : nullptr;
        }

        // Damage spots: an Actor Builder child is always hurtable (whether it can die is its Protection setting).
        bool DamageIsChild(RE::TESObjectREFR* ref)
        {
            if (auto* actor = AsActor(ref); actor && IsScabChild(actor)) { return false; }
            return RealIsChild(ref);
        }
        // Combat spots: an Actor Builder child with "Child can fight" on is no child to the combat AI.
        bool CombatIsChild(RE::TESObjectREFR* ref)
        {
            if (auto* actor = AsActor(ref); actor && IsScabChild(actor) && CanFight(SlotOf(actor))) { return false; }
            return RealIsChild(ref);
        }

        struct Spot
        {
            const char* name;
            std::uint64_t id;
            std::size_t offset;
            bool damage;
        };

        constexpr std::array<std::uint8_t, 6> kOriginal{0xFF, 0x90, 0xF0, 0x02, 0x00, 0x00}; // call [rax+2F0h] (IsChild)
        constexpr std::array<std::uint8_t, 6> kPo3{0xFF, 0x90, 0x30, 0x08, 0x00, 0x00};      // call [rax+830h] (po3's patch)

        // A 14-byte absolute jump to `target` in SKSE's trampoline (within 2 GB of the game), for a rel32 call.
        std::uintptr_t JumpTo(std::uintptr_t target)
        {
            auto* code = static_cast<std::uint8_t*>(SKSE::GetTrampoline().allocate(14));
            code[0] = 0xFF; code[1] = 0x25; // jmp [rip+0]
            std::memset(code + 2, 0, 4);
            std::memcpy(code + 6, &target, 8);
            return reinterpret_cast<std::uintptr_t>(code);
        }

        void PatchSpot(const Spot& s, std::uintptr_t damageJump, std::uintptr_t combatJump, int& patched, int& skipped)
        {
            const REL::Relocation<std::uintptr_t> where{REL::ID(s.id), static_cast<std::ptrdiff_t>(s.offset)};
            const auto address = where.address();
            std::array<std::uint8_t, 6> now{};
            std::memcpy(now.data(), reinterpret_cast<const void*>(address), now.size());
            const auto at = address - REL::Module::get().base();
            if (now == kPo3) {
                Log(std::format("skipped {} (SkyrimSE+{:X}): Slayable/Savage Offspring already patches it (every child, Actor Builder's included).", s.name, at));
                ++skipped;
                return;
            }
            if (now != kOriginal) {
                Log(std::format("skipped {} (SkyrimSE+{:X}): unknown bytes {:02X} {:02X} {:02X} {:02X} {:02X} {:02X} (another mod changed it; Actor Builder never "
                    "writes over code it does not recognise).", s.name, at, now[0], now[1], now[2], now[3], now[4], now[5]));
                ++skipped;
                return;
            }
            const auto jump = s.damage ? damageJump : combatJump;
            const auto rel = static_cast<std::int64_t>(jump) - static_cast<std::int64_t>(address + 5);
            if (rel < INT32_MIN || rel > INT32_MAX) { Log(std::format("skipped {}: trampoline out of reach.", s.name)); ++skipped; return; }
            std::array<std::uint8_t, 6> code{0xE8, 0, 0, 0, 0, 0x90}; // call rel32; nop
            const auto rel32 = static_cast<std::int32_t>(rel);
            std::memcpy(code.data() + 1, &rel32, 4);
            REL::safe_write(address, code.data(), code.size());
            Log(std::format("patched {} (SkyrimSE+{:X}, {}).", s.name, at, s.damage ? "damage" : "combat"));
            ++patched;
        }

        // Quest-alias override packages (Savage Offspring's NoOverridePackage::Quest): no enter-combat / spectator override
        // package for an Actor Builder child that can fight. Chains: calls whatever was there before (po3's, or the game's).
        struct EnterCombatPackage
        {
            static RE::TESPackage* thunk(RE::ExtraAliasInstanceArray* a_this, RE::Actor* a_actor)
            {
                auto* package = func(a_this, a_actor);
                return a_actor && IsScabChild(a_actor) && CanFight(SlotOf(a_actor)) ? nullptr : package;
            }
            static inline REL::Relocation<decltype(thunk)> func;
        };
        struct SpectatorPackage
        {
            static RE::TESPackage* thunk(RE::ExtraAliasInstanceArray* a_this, RE::Actor* a_actor)
            {
                auto* package = func(a_this, a_actor);
                return a_actor && IsScabChild(a_actor) && CanFight(SlotOf(a_actor)) ? nullptr : package;
            }
            static inline REL::Relocation<decltype(thunk)> func;
        };

        // Slayable Offspring's MakeVunerable: MagicTarget::IsInvulnerable (Character vtable 4, function 4) is false for an
        // Actor Builder child. Chains: calls the previous function first.
        struct Invulnerable
        {
            static bool thunk(RE::MagicTarget* a_this)
            {
                const bool result = func(a_this);
                if (result && a_this) {
                    // MagicTarget sits at +0xA0 in an Actor on 1.6.629 and later (CommonLibSSE-NG Actor.h).
                    auto* actor = reinterpret_cast<RE::Actor*>(reinterpret_cast<std::uintptr_t>(a_this) - 0xA0);
                    if (IsScabChild(actor)) { return false; }
                }
                return result;
            }
            static inline REL::Relocation<decltype(thunk)> func;
        };

        template <class Hook>
        void CallHook(const char* name, std::uint64_t id, std::size_t offset)
        {
            const REL::Relocation<std::uintptr_t> where{REL::ID(id), static_cast<std::ptrdiff_t>(offset)};
            const auto at = where.address() - REL::Module::get().base();
            const auto opcode = *reinterpret_cast<const std::uint8_t*>(where.address());
            if (opcode != 0xE8) {
                Log(std::format("skipped {} package hook (SkyrimSE+{:X}): {:02X} is not a call.", name, at, opcode));
                return;
            }
            // 1.0.2-test13 (item 120): kPostPostLoad, with the shared WriteCall5 (previous target stored first, one atomic
            // store). Savage Offspring hooks this same call at kPostLoad; Actor Builder chains to it (or to the game's).
            const char* how = "";
            if (!SolCitrinInput::WriteCall5(where.address(), reinterpret_cast<const void*>(&Hook::thunk), SKSE::GetTrampoline().allocate(14),
                    [](std::uintptr_t previous) { Hook::func = previous; }, &how)) {
                Log(std::format("{} package hook NOT installed (SkyrimSE+{:X}): {}.", name, at, how));
                return;
            }
            // 1.0.2-test14 (item 122): the shared header's text for a plain copy says "safe only at kInputLoaded"; this hook
            // is written at kPostPostLoad, earlier still, before any game thread runs, so the log says that instead.
            const std::string_view done = how;
            Log(std::format("{} package hook installed (SkyrimSE+{:X}, {}).", name, at,
                done.starts_with("a plain copy") ? std::string_view("a plain copy: the call target crosses an 8-byte boundary; safe at or before kInputLoaded, and "
                                                  "this is kPostPostLoad, before any game thread runs") : done));
        }
    }

    bool IsScabChildRace(const RE::TESRace* race) noexcept
    {
        if (!race || !dataReady.IsOpen()) { return false; }
        for (const auto* r : races) { if (r && r == race) { return true; } }
        return false;
    }

    std::string_view ChildPeopleOf(const RE::TESRace* race) noexcept
    {
        if (!IsScabChildRace(race)) { return {}; }
        for (const auto& [people, id] : RaceTable::childRaces) { if (race->GetLocalFormID() == id) { return people; } }
        return {};
    }

    bool IsScabChild(const RE::Actor* actor) noexcept
    {
        return actor && dataReady.IsOpen() && SlotOf(actor) >= 0 && IsScabChildRace(actor->GetRace());
    }

    bool IsChildSlot(int slot) noexcept
    {
        if (slot < 0 || slot >= 20) { return false; }
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* base = bases[static_cast<std::size_t>(slot)];
        if (!data || !base) { return false; }
        // The slot's placed Actor (NPCBuilder.esp 0x900 + slot), as Behaviour.cpp finds it.
        auto* actor = data->LookupForm<RE::Actor>(static_cast<RE::FormID>(0x900 + slot), "NPCBuilder.esp");
        return actor && actor->GetActorBase() == base && IsScabChildRace(actor->GetRace());
    }

    bool CanFight(int slot) noexcept { return slot >= 0 && slot < 20 && !((noFight.load() >> slot) & 1u); }

    void SetCanFight(int slot, bool on) noexcept
    {
        if (slot < 0 || slot >= 20) { return; }
        const std::uint32_t bit = 1u << slot;
        if (on) { noFight.fetch_and(~bit); } else { noFight.fetch_or(bit); }
    }

    void Save(SKSE::SerializationInterface* intfc)
    {
        const std::uint32_t mask = noFight.load();
        if (intfc->OpenRecord(kRecord, kVersion)) { intfc->WriteRecordData(mask); }
        if (intfc->OpenRecord(kSizeRecord, kSizeVersion)) { // 1.1.0-test15
            for (const auto& s : sizeStates) { intfc->WriteRecordData(s.goodRefScale); }
        }
    }

    bool LoadRecord(SKSE::SerializationInterface* intfc, std::uint32_t type, std::uint32_t version)
    {
        if (type == kSizeRecord) { // 1.1.0-test15
            if (version != kSizeVersion) { return true; }
            for (auto& s : sizeStates) {
                std::uint16_t percent = 0;
                if (intfc->ReadRecordData(percent) != sizeof(percent)) { break; }
                s.goodRefScale = ChildSize::OwnRange(percent) ? percent : std::uint16_t{0};
            }
            return true;
        }
        if (type != kRecord) { return false; }
        std::uint32_t mask = 0;
        if (version == kVersion && intfc->ReadRecordData(mask) == sizeof(mask)) { noFight.store(mask & 0xFFFFFu); }
        return true;
    }

    namespace { void ForgetSpots() noexcept; }
    void Revert() noexcept { noFight.store(0); ForgetSpots(); }

    namespace
    {
        // 1.0.1-test9 (item 111 follow-up, user test8 E): test8 stood children up from all furniture without RaceToScale,
        // and that was nearly all of it (benches 0A4AD6, chairs 06E7A8, the tanning rack 0727A1: the log showed them
        // stood up every 1.5 s). The user saw benches, chairs, eating and the tanning rack look right on a child; only the
        // lean spots grew it to adult size: the pole / wall (SoldierWallIdle 0BFB04, SoldierWallIdleSandbox 0F9AFF,
        // WallLeanMarker 052FF5) and the fence / rail (RailLeanMarker 070EA1, which HAS RaceToScale, so the keyword is not
        // the cause). So now only the lean family makes a child get up: those, plus the counter and table leans of the same
        // family (CounterLeanMarker 06CF36, CounterBarLeanMarker 0F507A, LeanTableMarker 0C4EF1), plus any other mod's
        // furniture built on one of their models (Furniture\IdleSoldierWall.nif, ...LeanMarker.nif). Records read from
        // Skyrim.esm 2026-12-09 (scratchpad research/allfurn.txt).
        constexpr std::array<RE::FormID, 7> kLeanSpots{0x0BFB04, 0x0F9AFF, 0x052FF5, 0x070EA1, 0x06CF36, 0x0F507A, 0x0C4EF1};

        bool IsLeanSpot(RE::TESBoundObject* base)
        {
            if (!base) { return false; }
            const auto id = base->GetFormID();
            if (id < 0x01000000) { // Skyrim.esm (load index 00)
                for (const auto spot : kLeanSpots) { if (id == spot) { return true; } }
            }
            // 1.1.0-test15: any furniture with the RaceToScale keyword (Skyrim.esm 0FD0E1). The game code shows its user at
            // size 1.0 for exactly that keyword (ChildSize.h), so this also covers spots other mods add.
            if (const auto* keywords = base->As<RE::BGSKeywordForm>(); keywords && keywords->HasKeywordID(0x0FD0E1)) { return true; }
            const auto* model = base->As<RE::TESModel>();
            if (!model || !model->GetModel()) { return false; }
            std::string path = model->GetModel();
            for (auto& c : path) { c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
            return path.find("idlesoldierwall") != std::string::npos || path.find("leanmarker") != std::string::npos ||
                path.find("leantablemarker") != std::string::npos;
        }

        // 1.0.1-test11 (item 111, user test10 D2: "using work benches like an armor bench. That causes them to grow in
        // size"): the smithing stations stand a child up too (armour table, grindstone, forge, Skyforge, smelter, anvil).
        // The tanning rack, cooking pot, alchemy and enchanting stay allowed (user test8: tanning rack looked right).
        bool IsSmithingSpot(RE::TESBoundObject* base)
        {
            auto* furniture = base ? base->As<RE::TESFurniture>() : nullptr;
            if (!furniture) { return false; }
            const auto type = furniture->workBenchData.benchType.get();
            if (type == RE::TESFurniture::WorkBenchData::BenchType::kSmithingArmor || type == RE::TESFurniture::WorkBenchData::BenchType::kSmithingWeapon) {
                return true;
            }
            for (const auto* keyword : {"CraftingSmithingForge", "CraftingSmithingSkyforge", "CraftingSmithingArmorTable",
                     "CraftingSmithingSharpeningWheel", "CraftingSmelter", "isBlacksmithAnvil", "isBlacksmithForge"}) {
                if (furniture->HasKeywordString(keyword)) { return true; }
            }
            return false;
        }

        // 1.0.1-test11 (item 111, user test10 D3: M1 "keeps leaning on a pole, then stepping back, then leaning on it again";
        // the log stood slot 7 up 155 times from RailLeanMarker ref 0008B830, every ~2.5 s): getting up is not enough, the
        // sandbox picks the same spot again. So the spot a child got up from is marked "ignored by sandbox" (the engine's
        // own per-reference flag, ExtraIgnoredBySandbox, as the Creation Kit's "Ignored by Sandbox" box sets) for 5 minutes;
        // no sandboxing Actor picks it meanwhile. Only flags Actor Builder added are removed again, and all of them before
        // every save, so a save never keeps one.
        struct Block { RE::ObjectRefHandle ref; std::chrono::steady_clock::time_point until; RE::FormID id; };
        std::mutex blockMutex; // main thread only in practice; the lock keeps Revert (load thread) safe
        std::vector<Block> blocks;

        void BlockSpot(RE::TESObjectREFR* ref) // main thread
        {
            if (!ref) { return; }
            std::scoped_lock lock(blockMutex);
            for (auto& b : blocks) {
                if (b.id == ref->GetFormID()) { b.until = std::chrono::steady_clock::now() + std::chrono::minutes(5); return; }
            }
            if (ref->extraList.HasType<RE::ExtraIgnoredBySandbox>()) { return; } // the plugin's own flag: never touched
            auto* flag = RE::BSExtraData::Create<RE::ExtraIgnoredBySandbox>();
            if (!flag) { return; }
            ref->extraList.Add(flag);
            blocks.push_back({ref->GetHandle(), std::chrono::steady_clock::now() + std::chrono::minutes(5), ref->GetFormID()});
            Log(std::format("spot ref {:08X} ignored by sandbox for 5 minutes, so the child does not pick it again.", ref->GetFormID()));
        }

        void UnblockSpots(bool all, const char* why) // main thread
        {
            std::scoped_lock lock(blockMutex);
            const auto now = std::chrono::steady_clock::now();
            int freed = 0;
            for (auto it = blocks.begin(); it != blocks.end();) {
                if (!all && it->until > now) { ++it; continue; }
                if (auto ref = it->ref.get()) { ref->extraList.RemoveByType(RE::ExtraDataType::kIgnoredBySandbox); ++freed; }
                it = blocks.erase(it);
            }
            if (freed > 0) { Log(std::format("{} spot(s) usable by sandbox again ({}).", freed, why)); }
        }

        // 1.0.1-test12 (item 111, user test11 C3 + D1: "The ones that were stuck large are still stuck large too", after
        // Recall, save, quit and relaunch; Reset to default clears it). test11's 3D rebuild after getting up did not help:
        // the log showed root scale 1.000 on a 0.800 child race (slots 3, 6, 10) and the size survived a relaunch, so it
        // is saved state, not a passing furniture effect. Actor Builder never sets a reference scale itself, so a child's
        // right size is the race height times the base NPC's height (TESNPC::GetHeight). Every 3 s each loaded, standing
        // Actor Builder child is measured; a wrong size seen on TWO checks in a row (so a race change in progress is never
        // touched) is corrected: (1) a reference scale other than 100 % goes back to 100 % (SetScale 1.0, saved, so the
        // correction survives a save); (2) else the cached scale is dropped and the 3D rebuilt; (3) if still wrong on the
        // next check, the root node gets the right scale directly. Covers load, deploy and getting up. Each step is logged
        // with the numbers (root, reference scale, cached scale, GetScale), so the next test names the real cause.
        // 1.0.2-test14 (item 122, test13 log 20:41:55): that check called ANY child not at exactly the race size wrong
        // and set its reference scale to 100%: it "fixed" slots at 97% and 103% (their own small height variation) as
        // well as the one really stuck big (125% = 1 / 0.8: adult size on the child race). Now it acts only when the
        // child shows more than kSizeTolerance (10%) away from race height x base height: the variation seen is 3%,
        // stuck big is 25%, so 10% sits well between them. When it acts, it puts back the Actor's OWN reference scale:
        // the last one this slot had while it showed the right size (remembered on each good check since the game
        // load), else 100% (the base NPC's scale: Actor Builder's base NPCs have height 1 and Actor Builder never sets a
        // reference scale). Steps 2 and 3 aim at that same size. "The wrong size keeps coming back" stays.
        // 1.1.0-test15 (item 124, user test14 A5 "No shrink."): the rules moved to ChildSize.h (tested without the game) and
        // now look at the reference scale in every posture: test14 skipped a child in furniture, and one only heading for
        // furniture too (GetOccupiedFurniture is already set then). The own height is kept in the co-save ('CHSZ').
        float ExpectedSize(RE::Actor* actor)
        {
            const auto* base = actor ? actor->GetActorBase() : nullptr;
            return base ? base->GetHeight() : 0.0f;
        }

        bool Standing(RE::Actor* actor)
        {
            const auto* state = actor->AsActorState();
            return !actor->GetOccupiedFurniture() && (!state || state->GetSitSleepState() == RE::SIT_SLEEP_STATE::kNormal) && !actor->IsOnMount();
        }

        ChildSize::Seen Measure(RE::Actor* actor, RE::NiAVObject* root)
        {
            ChildSize::Seen seen;
            seen.shown = root->local.scale;
            seen.expected = ExpectedSize(actor);
            seen.refScale = actor->GetReferenceRuntimeData().refScale;
            const auto* cached = actor->extraList.GetByType<RE::ExtraCachedScale>();
            seen.cachedRef = cached ? static_cast<std::uint16_t>(std::clamp(std::lround(cached->refScale * 100.0f), 0L, 1000L)) : std::uint16_t{0};
            seen.standing = Standing(actor);
            return seen;
        }

        void SizeCheck() // main thread
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            const auto now = ChildSize::Clock::now();
            for (int slot = 0; slot < 20; ++slot) {
                auto& s = sizeStates[static_cast<std::size_t>(slot)];
                auto* actor = data->LookupForm<RE::Actor>(static_cast<RE::FormID>(0x900 + slot), "NPCBuilder.esp");
                if (!actor || SlotOf(actor) != slot) { continue; }
                if (!IsScabChild(actor)) { s = ChildSize::State{}; continue; } // an adult: its next child race starts fresh
                if (!actor->Is3DLoaded() || actor->IsDead() || actor->IsDisabled()) { s.scaleChecks = s.sizeChecks = 0; continue; }
                auto* root = actor->Get3D(false);
                if (!root) { continue; }
                const auto seen = Measure(actor, root);
                const auto own = ChildSize::Own(s, seen);
                const bool remembered = ChildSize::OwnRange(s.goodRefScale);
                const auto act = ChildSize::Next(s, seen, now);
                if (act == ChildSize::Act::None || act == ChildSize::Act::Right) { continue; }
                if (act == ChildSize::Act::RightAgain) {
                    Log(std::format("slot {} (child): child size shows again (root scale {:.3f}, reference scale {}%).", slot + 1, seen.shown, seen.refScale));
                    continue;
                }
                if (act == ChildSize::Act::GiveUp) {
                    Log(std::format("slot {} (child): the wrong size keeps coming back; no more tries for 2 minutes.", slot + 1));
                    continue;
                }
                const auto furniture = actor->GetOccupiedFurniture().get();
                const auto* spot = furniture ? furniture->GetBaseObject() : nullptr;
                const auto* state = actor->AsActorState();
                const auto where = seen.standing ? std::string("standing") : std::format("furniture {:08X}, sit state {}{}", spot ? spot->GetFormID() : 0,
                    state ? static_cast<int>(state->GetSitSleepState()) : -1, actor->IsOnMount() ? ", mounted" : "");
                const auto* cached = actor->extraList.GetByType<RE::ExtraCachedScale>();
                const auto numbers = std::format("root scale {:.3f}, child size {:.3f}; reference scale {}%, its own {}%{}, cached scale {}, GetScale {:.3f}; {}",
                    seen.shown, seen.expected, seen.refScale, own, remembered ? "" : " (none remembered)",
                    cached ? std::format("{:.3f}/{:.3f}", cached->scale3D, cached->refScale) : std::string("none"), actor->GetScale(), where);
                if (act == ChildSize::Act::Waits) {
                    Log(std::format("slot {} (child) shows at the wrong size ({}): its reference scale is right, so the rest waits until it stands.", slot + 1, numbers));
                } else if (act == ChildSize::Act::ReferenceScale) {
                    actor->SetScale(static_cast<float>(own) / 100.0f);
                    Log(std::format("slot {} (child) shows at the wrong size ({}): reference scale set back to its own {}%.", slot + 1, numbers, own));
                } else if (act == ChildSize::Act::Rebuild) {
                    actor->extraList.RemoveByType(RE::ExtraDataType::kCachedScale);
                    actor->DoReset3D(false);
                    Log(std::format("slot {} (child) shows at the wrong size ({}): cached scale dropped, 3D built again.", slot + 1, numbers));
                } else {
                    const float target = seen.expected * static_cast<float>(own) / 100.0f;
                    root->local.scale = target;
                    RE::NiUpdateData update{};
                    root->Update(update);
                    Log(std::format("slot {} (child) shows at the wrong size ({}): root scale set to {:.3f} directly.", slot + 1, numbers, target));
                }
            }
        }

        // 1.1.0-test15: when an Actor leaves a RaceToScale spot, the game slides it to the size it had when it went in. After a
        // race change in the spot (or a quick second visit while it was still sliding) that is the wrong size: adult size on a
        // new child, child size on an adult again. So the stored size follows the race it has now, just before it gets up.
        void RefreshStoredSize(RE::Actor* actor) // main thread
        {
            auto* cached = actor->extraList.GetByType<RE::ExtraCachedScale>();
            const float size = cached ? ExpectedSize(actor) * cached->refScale : 0.0f;
            if (size <= 0.1f || std::abs(size - cached->scale3D) < 0.001f) { return; }
            Log(std::format("slot {}: the size the game gives back after this furniture was {:.3f}, now {:.3f} (the race it has now).", SlotOf(actor) + 1, cached->scale3D, size));
            cached->scale3D = size;
        }

        // 1.0.1-test12 (item 111, user test11 C3): children got up from the SAME spot 10-45 times (slot 6 from smithing ref
        // 000D6987 every ~0.3 s), though test11 marked it "ignored by sandbox". Those spots (CraftingBlackSmithForge 0CAE0B,
        // CraftingBlacksmithSharpeningWheel 06E9C2, RailLeanMarker 070EA1, WallLeanMarker 052FF5) all LACK the furniture
        // flag "Child Can Use" (0x20000000), which is how vanilla keeps children off adult furniture (with the race's Child
        // flag, which Actor Builder's child races keep): a child's furniture search never offers them. They were picked
        // while the Actors were still adults; the sandbox keeps the spot it already chose and walks back to it, and the
        // "ignored" mark only affects a NEW search. So getting up now also resets the AI (EvaluatePackage with reset): the
        // package starts over, searches again as a child, and vanilla's own rule keeps it off. Same on any race change of
        // an Actor Builder Actor to a child race, seated or walking, since a walking one may already be heading to a spot.
        struct Reentry { RE::FormID ref = 0; int count = 0; std::chrono::steady_clock::time_point first{}; };
        std::array<Reentry, 20> reentries{};

        void NoteReentry(int slot, RE::FormID ref) // event thread; logs only
        {
            if (slot < 0 || slot >= 20) { return; }
            auto& r = reentries[static_cast<std::size_t>(slot)];
            const auto now = std::chrono::steady_clock::now();
            if (r.ref != ref || now - r.first > std::chrono::minutes(2)) { r = Reentry{ref, 0, now}; }
            ++r.count;
            if (r.count == 3 || r.count == 10) {
                Log(std::format("slot {} (child) went back to ref {:08X} {} times in 2 minutes (the AI reset did not hold).", slot + 1, ref, r.count));
            }
        }

        void ResetAI(RE::Actor* actor)
        {
            actor->EvaluatePackage(true, true);
        }

        void GetUp(RE::Actor* actor, RE::TESObjectREFR* spot = nullptr, bool settle = false)
        {
            const auto handle = actor->GetHandle();
            const auto spotHandle = spot ? spot->GetHandle() : RE::ObjectRefHandle{};
            if (auto* tasks = SKSE::GetTaskInterface()) {
                tasks->AddTask([handle, spotHandle, settle] {
                    auto who = handle.get();
                    if (!who || SlotOf(who.get()) < 0) { return; }
                    if (auto ref = spotHandle.get()) { BlockSpot(ref.get()); }
                    RefreshStoredSize(who.get());
                    who->StopInteractingQuick(false);
                    if (IsScabChild(who.get())) { ResetAI(who.get()); } else { who->EvaluatePackage(false, false); }
                    if (settle) { who->NotifyAnimationGraph("IdleForceDefaultState"); }
                });
            }
        }

        // 1.0.1-test11 (item 114, user test10 C3 + D5: Child's Clothes "didn't get put back on" after Revive, and none of
        // the ten Actors turned into children in a group kept them): the controller's DressChild put them on (log "Child's
        // Clothes put on", inventory count 1) and the game took them off again moments later. Every 3 s, a loaded SCAB
        // child that wears nothing made for children in the body slot but carries Child's Clothes Skyrim.esm 0467BF puts
        // them on again. A line per time, at most 5 per slot per session (then one "keeps taking them off" line).
        constexpr RE::FormID kChildClothes = 0x0467BF;
        std::array<int, 20> dressLogs{};

        bool FitsChild(const RE::TESObjectARMO* armor)
        {
            if (!armor) { return false; }
            for (const auto* addon : armor->armorAddons) {
                if (!addon) { continue; }
                for (const auto* race : addon->additionalRaces) {
                    const auto id = race ? race->GetFormID() : 0;
                    if (id == 0x02C659 || id == 0x02C65A || id == 0x02C65B || id == 0x02C65C) { return true; }
                }
            }
            return false;
        }

        void DressCheck() // main thread
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* clothes = data ? data->LookupForm<RE::TESObjectARMO>(kChildClothes, "Skyrim.esm") : nullptr;
            auto* equip = RE::ActorEquipManager::GetSingleton();
            if (!clothes || !equip) { return; }
            for (int slot = 0; slot < 20; ++slot) {
                auto* actor = data->LookupForm<RE::Actor>(static_cast<RE::FormID>(0x900 + slot), "NPCBuilder.esp");
                if (!actor || SlotOf(actor) != slot || !IsScabChild(actor) || !actor->Is3DLoaded() || actor->IsDead() || actor->IsDisabled()) { continue; }
                if (FitsChild(actor->GetWornArmor(RE::BGSBipedObjectForm::BipedObjectSlot::kBody))) { continue; }
                const auto counts = actor->GetInventoryCounts([clothes](RE::TESBoundObject& item) { return &item == clothes; });
                const auto it = counts.find(clothes);
                if (it == counts.end() || it->second <= 0) { continue; }
                equip->EquipObject(actor, clothes, nullptr, 1, nullptr, false, false, false, true);
                auto& logged = dressLogs[static_cast<std::size_t>(slot)];
                if (logged < 5) {
                    Log(std::format("slot {} (child): Child's Clothes put on again (the game had taken them off).", slot + 1));
                } else if (logged == 5) {
                    Log(std::format("slot {} (child): the game keeps taking Child's Clothes off; still putting them back (no more lines).", slot + 1));
                }
                ++logged;
            }
        }

        std::atomic<bool> watching{false};
        void StartWatch()
        {
            if (watching.exchange(true)) { return; }
            std::thread([] {
                for (;;) {
                    std::this_thread::sleep_for(std::chrono::seconds(3));
                    auto* ui = RE::UI::GetSingleton();
                    if (ui && ui->GameIsPaused()) { continue; }
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([] { DressCheck(); SizeCheck(); UnblockSpots(false, "5 minutes over"); });
                    }
                }
            }).detach();
        }

        // A game load: the flags were not saved (all removed before each save) and the old game's references are gone.
        void ForgetSpots() noexcept
        {
            std::scoped_lock lock(blockMutex);
            blocks.clear();
            sizeStates = {};
            reentries = {};
        }

        class FurnitureEvents final : public RE::BSTEventSink<RE::TESFurnitureEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::TESFurnitureEvent* event, RE::BSTEventSource<RE::TESFurnitureEvent>*) override
            {
                if (!event || !event->type.all(RE::TESFurnitureEvent::FurnitureEventType::kEnter) || !event->actor || !event->targetFurniture) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                auto* actor = event->actor->As<RE::Actor>();
                if (!actor || !IsScabChild(actor)) { return RE::BSEventNotifyControl::kContinue; }
                auto* base = event->targetFurniture->GetBaseObject();
                const bool lean = IsLeanSpot(base);
                if (!lean && !IsSmithingSpot(base)) { return RE::BSEventNotifyControl::kContinue; }
                Log(std::format("slot {} (child) used {:08X} (ref {:08X}), a {} that shows a child at adult size: getting up.",
                    SlotOf(actor) + 1, base->GetFormID(), event->targetFurniture->GetFormID(), lean ? "lean spot" : "smithing station"));
                NoteReentry(SlotOf(actor), event->targetFurniture->GetFormID());
                GetUp(actor, event->targetFurniture.get(), true);
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        FurnitureEvents furnitureEvents;

        // 1.0.1-test9 (item 111 follow-up, user test8 E1): an Actor already sitting or leaning when its race changed kept
        // its old size until it got up. On any race change of an Actor Builder Actor (child or not) that is in furniture,
        // it gets up, so the new size shows at once.
        class RaceEvents final : public RE::BSTEventSink<RE::TESSwitchRaceCompleteEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::TESSwitchRaceCompleteEvent* event, RE::BSTEventSource<RE::TESSwitchRaceCompleteEvent>*) override
            {
                auto* actor = event && event->subject ? event->subject->As<RE::Actor>() : nullptr;
                if (!actor || SlotOf(actor) < 0) { return RE::BSEventNotifyControl::kContinue; }
                const auto furniture = actor->GetOccupiedFurniture();
                const auto* state = actor->AsActorState();
                const bool seated = furniture || (state && state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal);
                const bool child = IsScabChild(actor);
                if (!seated) {
                    // 1.0.1-test12 (item 111): a new child drops the spot its package chose while it was an adult.
                    if (child) {
                        const auto handle = actor->GetHandle();
                        if (auto* tasks = SKSE::GetTaskInterface()) {
                            tasks->AddTask([handle] { if (auto who = handle.get(); who && IsScabChild(who.get())) { ResetAI(who.get()); } });
                        }
                        Log(std::format("slot {} became a child: AI reset, so it picks only furniture children can use.", SlotOf(actor) + 1));
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }
                Log(std::format("slot {} changed race while in furniture: getting up so its new size shows{}.", SlotOf(actor) + 1,
                    child ? "; AI reset, and the spot is ignored by sandbox for 5 minutes" : ""));
                // A new child also marks the furniture it sat in (picked while adult) "ignored by sandbox" for 5 minutes.
                auto spot = child ? furniture.get() : RE::NiPointer<RE::TESObjectREFR>{};
                GetUp(actor, spot.get());
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        RaceEvents raceEvents;

        // 1.0.1-test9 (item 115, user test8): "make sure that child races inherit whatever these values are in Lorerim".
        // At data load each child race takes the loaded adult race's numbers (whatever plugin wins for NordRace etc.:
        // Requiem / LoreRim included) for regeneration, starting health / magicka / stamina, carry weight and unarmed
        // damage / reach. Size (Height, Weight), skeleton and flags stay the child race's own. Runtime only; the ESP's
        // numbers (vanilla adult 0.7 / 3 / 5 regen since test8) are the fallback when an adult race is missing.
        void InheritAdultNumbers()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            // NPCBuilder.esp 001510..001513 = Nord, Imperial, Redguard, Breton child; their Skyrim.esm adult races.
            constexpr std::array<RE::FormID, 4> adults{0x013746, 0x013744, 0x013748, 0x013741};
            constexpr std::array<const char*, 4> people{"Nord", "Imperial", "Redguard", "Breton"};
            for (std::size_t i = 0; i < 4; ++i) {
                auto* child = const_cast<RE::TESRace*>(races[i]);
                auto* adult = data->LookupForm<RE::TESRace>(adults[i], "Skyrim.esm");
                if (!child || !adult) { continue; }
                auto& c = child->data;
                const auto& a = adult->data;
                c.healthRegen = a.healthRegen;
                c.magickaRegen = a.magickaRegen;
                c.staminaRegen = a.staminaRegen;
                c.startingHealth = a.startingHealth;
                c.startingMagicka = a.startingMagicka;
                c.startingStamina = a.startingStamina;
                c.baseCarryWeight = a.baseCarryWeight;
                c.unarmedDamage = a.unarmedDamage;
                c.unarmedReach = a.unarmedReach;
                Log(std::format("{} child race takes the loaded adult race's numbers: regen H/M/S {}/{}/{}, start H/M/S {}/{}/{}, carry {}, unarmed {} reach {}.",
                    people[i], a.healthRegen, a.magickaRegen, a.staminaRegen,
                    a.startingHealth, a.startingMagicka, a.startingStamina, a.baseCarryWeight, a.unarmedDamage, a.unarmedReach));
            }
        }
    }


    void BeforeSave()
    {
        UnblockSpots(true, "before the save");
    }

    // 1.0.2-test13 (item 120, shared input rule R1 for every code patch): the code patches are written at kPostPostLoad,
    // before the game's threads run, and no longer at kDataLoaded. kPostPostLoad still comes after every plugin's own
    // kPostLoad, where Slayable Offspring and Savage Offspring write theirs, so the byte check still sees po3's patches.
    // No form is read here: until DataLoaded() has cached the forms, IsScabChild() answers false (dataReady, like rule R2),
    // so every patched spot and hook gives the game's own answer.
    void InstallPatches()
    {
        const bool v17 = REL::Module::get().version() >= REL::Version(1, 7, 0, 0);
        const std::array<Spot, 14> spots{{
            // Slayable Offspring (damage)
            {"canKillMe", 37229, 0x32, true},
            {"killImpl", 37896, 0x8F, true},
            {"applySkinBloodDecals", 37690, 0xD1, true},
            {"triggerMines", 44217, 0x165, true},
            {"applyBash", 38627, 0x22F, true},
            {"recoverArrows", 44031, static_cast<std::size_t>(v17 ? 0x1C7 : 0x1E8), true},
            {"damageActorValue_Script", 54660, 0x97, true},
            // Savage Offspring (combat)
            {"npcAggression", 37534, 0x165, false},
            {"targetLockHUD", 40713, 0x82, false},
            {"targetLockHUD2", 40834, 0xBE, false},
            {"targetLockActor", 40828, 0x31, false},
            {"lowCombatSelector", 46957, 0x8D, false},
            {"encounterZoneTargetResist", 47196, 0x5C, false},
            {"encounterZoneTargetResist2", 47195, 0x578, false},
        }};
        const auto damageJump = JumpTo(reinterpret_cast<std::uintptr_t>(&DamageIsChild));
        const auto combatJump = JumpTo(reinterpret_cast<std::uintptr_t>(&CombatIsChild));
        int patched = 0, skipped = 0;
        for (const auto& s : spots) { PatchSpot(s, damageJump, combatJump, patched, skipped); }

        CallHook<EnterCombatPackage>("enter-combat override", 24673, 0x24);
        CallHook<SpectatorPackage>("spectator override", 24670, 0x24);

        // Character vtable 4 (MagicTarget), function 4: IsInvulnerable. One atomic pointer swap, previous stored first.
        REL::Relocation<std::uintptr_t> vtable{RE::VTABLE_Character[4]};
        auto* slot = reinterpret_cast<std::uintptr_t*>(vtable.address()) + 4;
        if (SolCitrinInput::WriteVfunc(slot, reinterpret_cast<const void*>(&Invulnerable::thunk), [](std::uintptr_t previous) { Invulnerable::func = previous; })) {
            Log("invulnerability hook installed (Character MagicTarget::IsInvulnerable) at kPostPostLoad.");
        } else {
            Log("invulnerability hook NOT installed (could not unprotect the vtable slot).");
        }
        Log(std::format("{} spots patched, {} skipped at kPostPostLoad (runtime {}). Adapted from powerofthree's Slayable Offspring and Savage Offspring (GPL-3.0).",
            patched, skipped, REL::Module::get().version().string()));
    }

    // kDataLoaded: forms, event sinks and race numbers; no code is written here any more (1.0.2-test13, item 120).
    void DataLoaded()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) { Log("data handler missing; child Actors stay vanilla children (the patched spots give the game's own answer)."); return; }
        for (int i = 0; i < 20; ++i) { bases[static_cast<std::size_t>(i)] = data->LookupForm<RE::TESNPC>(static_cast<RE::FormID>(0x800 + i), "NPCBuilder.esp"); }
        int found = 0;
        for (int i = 0; i < 4; ++i) {
            races[static_cast<std::size_t>(i)] = data->LookupForm<RE::TESRace>(static_cast<RE::FormID>(0x1510 + i), "NPCBuilder.esp");
            found += races[static_cast<std::size_t>(i)] ? 1 : 0;
        }
        if (found != 4) {
            Log(std::format("only {} of Actor Builder's 4 child races found in NPCBuilder.esp (older plugin?); child Actors stay off "
                "(the patched spots give the game's own answer).", found));
            return;
        }
        if (auto* source = RE::ScriptEventSourceHolder::GetSingleton()) {
            source->AddEventSink<RE::TESFurnitureEvent>(&furnitureEvents);
            source->AddEventSink<RE::TESSwitchRaceCompleteEvent>(&raceEvents);
            StartWatch(); // 1.0.1-test11: Child's Clothes watch + lean-spot flags timing out
            Log("furniture watch installed (child Actors get up from lean spots only; any Actor gets up on a race change, item 111).");
        }
        InheritAdultNumbers();
        dataReady.Open(); // LAST: from here on the patched spots and hooks know Actor Builder's child Actors
        Log("child Actor forms cached; the patched spots and hooks now act for Actor Builder's child Actors.");
    }
}
