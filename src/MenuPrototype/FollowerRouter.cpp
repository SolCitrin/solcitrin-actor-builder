#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "FollowerRouter.h"
#include "NotificationLog.h"
#include "StartupState.h"
#include <array>
#include <chrono>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>
#include <Windows.h>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

// 0.7.88 front door, step 1 (docs/RESEARCH-ONE-PLACE-TO-RECRUIT.md option E). Every Recruit / Wait / Follow / Dismiss,
// from the menu or from one of Actor Builder's dialogue lines, comes here. Who leads the NPC is read afresh from the game
// on every call (never cached). Other mods are called by script and function name through the Papyrus VM, so nothing
// here needs their sources and a missing mod just means a fallback. Every answer is checked in the game right after the
// call and again about 1 s later before success is claimed.
namespace NPCB::FollowerRouter
{
    namespace
    {
        using namespace FollowerRoute;
        void Log(const std::string& message) { Startup::LogBridge(("[NPCB FOLLOW] " + message).c_str()); }

        constexpr RE::FormID kDialogueFollower = 0x750BA; // Skyrim.esm
        constexpr RE::FormID kNffController = 0x434F;     // nwsFollowerFramework.esp (step 3)

        class Then final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            explicit Then(std::function<void(RE::BSScript::Variable)> f) : f_(std::move(f)) {}
            void operator()(RE::BSScript::Variable value) override
            {
                if (!f_) { return; }
                auto f = std::move(f_);
                f_ = nullptr;
                // Answers may arrive on a Papyrus thread: read the game on the main thread.
                if (auto* task = SKSE::GetTaskInterface()) { task->AddTask([f, value] { f(value); }); }
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            std::function<void(RE::BSScript::Variable)> f_;
        };
        RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> After(std::function<void(RE::BSScript::Variable)> f)
        {
            return RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor>(new Then(std::move(f)));
        }

        RE::TESQuest* DialogueFollower()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data ? data->LookupForm<RE::TESQuest>(kDialogueFollower, "Skyrim.esm") : nullptr;
        }
        // 0.7.89: full OR light plugins (Simple Follower Framework.esp carries the ESL flag; 0.7.88 missed it).
        bool Loaded(std::string_view plugin)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && (data->LookupLoadedModByName(plugin) != nullptr || data->LookupLoadedLightModByName(plugin) != nullptr);
        }

        // The member function names of the DialogueFollowerScript the game loaded (SFF's replacement or vanilla's).
        std::vector<std::string> FollowerScriptFunctions()
        {
            std::vector<std::string> names;
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> info;
            if (!vm || !vm->GetScriptObjectType(RE::BSFixedString("DialogueFollowerScript"), info) || !info) { return names; }
            auto* it = info->GetMemberFuncIter();
            for (std::uint32_t i = 0; it && i < info->GetNumMemberFuncs(); ++i) {
                if (it[i].func) { names.emplace_back(it[i].func->GetName().c_str()); }
            }
            return names;
        }
        bool HasName(const std::vector<std::string>& names, std::string_view name)
        {
            for (const auto& n : names) { if (_stricmp(n.c_str(), std::string(name).c_str()) == 0) { return true; } }
            return false;
        }
        // Vanilla's DialogueFollowerScript (Skyrim's Source/Scripts): anything else means a framework replaced it.
        bool Replaced(const std::vector<std::string>& names)
        {
            static const char* vanilla[] = {"SetFollower", "SetAnimal", "FollowerWait", "AnimalWait", "FollowerFollow",
                "AnimalFollow", "DismissFollower", "DismissAnimal", "GetState", "GotoState", "onBeginState", "onEndState"};
            for (const auto& n : names) {
                bool known = false;
                for (auto* v : vanilla) { if (_stricmp(n.c_str(), v) == 0) { known = true; break; } }
                if (!known) { return true; }
            }
            return false;
        }

        // SeverActions' read-only C++ API (API/NATIVE_API.md): SAAPI_GetBusyReasons(formId) on the game thread; bit 1 =
        // it leads the NPC with its own package, 1024 = on its roster. Missing DLL or export = 0.
        std::uint32_t SeverActionsBusy(RE::FormID id)
        {
            using Fn = std::uint32_t (*)(std::uint32_t);
            static Fn busy = [] () -> Fn {
                const auto module = GetModuleHandleW(L"SeverActionsNative.dll");
                return module ? reinterpret_cast<Fn>(GetProcAddress(module, "SAAPI_GetBusyReasons")) : nullptr;
            }();
            return busy ? busy(id) : 0;
        }

        RE::Actor* Living(RE::ObjectRefHandle handle, const RE::Actor* not_)
        {
            auto ref = handle.get();
            auto* actor = ref ? ref->As<RE::Actor>() : nullptr;
            return actor && actor != not_ && !actor->IsDead() ? actor : nullptr;
        }

        struct Read
        {
            Facts facts;
            std::uint32_t saBusy = 0;
            int seatsFilled = 0; // DialogueFollower follower seats holding a living NPC (SFF's limit check)
            bool sffPlugin = false, sffSeats = false, sffFunctions = false; // 0.7.89: the three SFF signs, for the log
        };

        Read ReadFacts(RE::Actor* npc, SaMode mode = SaMode::Unknown)
        {
            Read r;
            auto& f = r.facts;
            f.saMode = mode;
            f.unavailable = !npc || npc->IsDead() || npc->IsDisabled() || !npc->Is3DLoaded();
            if (!npc) { return r; }
            auto* df = DialogueFollower();
            bool extraSeats = false;
            if (df) {
                for (auto* alias : df->aliases) { if (alias && alias->aliasID >= 2 && alias->aliasID <= 8) { extraSeats = true; break; } }
            }
            const auto functions = FollowerScriptFunctions();
            r.sffPlugin = Loaded("Simple Follower Framework.esp");
            r.sffSeats = extraSeats;
            r.sffFunctions = HasName(functions, "IsManagedFollower") && HasName(functions, "SFF_SetLastSpeaker");
            f.sffInstalled = SffPresent(r.sffPlugin, r.sffSeats, r.sffFunctions);
            f.scriptReplaced = Replaced(functions);
            RE::TESQuest* nff = nullptr;
            if (Loaded("nwsFollowerFramework.esp")) {
                if (auto* data = RE::TESDataHandler::GetSingleton()) { nff = data->LookupForm<RE::TESQuest>(kNffController, "nwsFollowerFramework.esp"); }
            }
            if (auto* aliases = npc->extraList.GetByType<RE::ExtraAliasInstanceArray>()) {
                RE::BSReadLockGuard lock(aliases->lock);
                for (auto* entry : aliases->aliases) {
                    if (!entry || !entry->quest || !entry->alias) { continue; }
                    if (entry->quest == df && IsFollowerSeat(static_cast<int>(entry->alias->aliasID))) { f.seat = static_cast<int>(entry->alias->aliasID); }
                    if (nff && entry->quest == nff) { f.nffSeat = true; }
                }
            }
            f.teammate = npc->IsPlayerTeammate();
            if (auto* av = npc->AsActorValueOwner()) { f.waiting = av->GetActorValue(RE::ActorValue::kWaitingForPlayer) != 0.0f; }
            r.saBusy = SeverActionsBusy(npc->GetFormID());
            f.saClaims = (r.saBusy & kSaLeads) != 0;
            if (df) {
                RE::BSReadLockGuard lock(df->aliasAccessLock);
                for (const auto& [id, handle] : df->refAliasMap) {
                    if (!IsFollowerSeat(static_cast<int>(id))) { continue; }
                    if (auto* other = Living(handle, nullptr)) {
                        ++r.seatsFilled;
                        if (id == 0 && other != npc) { f.vanillaSeatTaken = true; }
                    }
                }
            }
            if (auto* topics = RE::MenuTopicManager::GetSingleton(); topics && RE::UI::GetSingleton() &&
                RE::UI::GetSingleton()->IsMenuOpen(RE::DialogueMenu::MENU_NAME)) {
                auto speaker = topics->speaker.get();
                f.dialogueWithOther = speaker && speaker.get() != npc;
            }
            return r;
        }

        std::string Describe(const Read& r)
        {
            const auto& f = r.facts;
            return std::format("leader={}; seat={}; teammate={}; waiting={}; SFF={} (plugin={}, extra seats={}, its functions={}); follower script replaced={}; NFF seat={}; SeverActions bits={} (mode {}); seats filled={}; vanilla seat taken={}; dialogue with someone else={}",
                Name(WhoLeads(f)), f.seat, f.teammate, f.waiting, f.sffInstalled, r.sffPlugin, r.sffSeats, r.sffFunctions, f.scriptReplaced, f.nffSeat, r.saBusy, Name(f.saMode), r.seatsFilled, f.vanillaSeatTaken, f.dialogueWithOther);
        }

        enum class Source { Menu, Line, Sweep };
        const char* SourceName(Source s) { return s == Source::Menu ? "the menu" : s == Source::Line ? "a dialogue line" : "the follower check"; }

        struct Job
        {
            RE::FormID id = 0;
            Command command{};
            std::string name;
            Source source = Source::Line;
            bool fromMenu = false;
            bool syncSff = false; // 0.7.91: after a sweep's direct dismissal, let SFF recount its followers
            std::function<void(std::string)> done;
            const char* via = "";
            Leader led = Leader::Nobody; // 1.1.0: who led the NPC before this command
            bool endedAccompany = false; // 0.7.111: SkyrimNet's accompany package or SeverActions' casual follow was ended
        };

        RE::Actor* ActorOf(const Job& job) { return RE::TESForm::LookupByID<RE::Actor>(job.id); }

        // 0.7.91: router commands still running, by NPC (the sweep leaves those NPCs alone).
        std::mutex jobsMutex;
        std::multiset<RE::FormID> running;
        bool Running(RE::FormID id) { std::scoped_lock lock(jobsMutex); return running.contains(id); }

        void ScheduleSweep(std::string reason, int milliseconds);

        void Finish(const std::shared_ptr<Job>& job, std::string message, bool problem)
        {
            Log(std::format("{} {}: {}", Name(job->command), job->name, message));
            // From a dialogue line the NPC's own answer shows it worked; only problems are shown top left. The sweep
            // (0.7.91) acts without being asked: only the follower-limit message is shown, so a chat recruit that SFF
            // can't take is explained; everything else goes to the log.
            const bool show = problem && (job->source == Source::Line ||
                (job->source == Source::Sweep && message == CapMessage(job->name)));
            if (show) {
                RE::SendHUDMessage::ShowHUDMessage(message.c_str());
                NotificationLog::Add(message);
            }
            {
                std::scoped_lock lock(jobsMutex);
                if (auto it = running.find(job->id); it != running.end()) { running.erase(it); }
            }
            if (job->done) { job->done(std::move(message)); }
            // 0.7.91: after every command, a sweep catches what another mod left half done meanwhile.
            if (job->source != Source::Sweep) { ScheduleSweep("after a command", 3000); }
        }

        // Checks right away, then once more about 1 s (real time) later: some calls only take effect on the next frame.
        void Verify(const std::shared_ptr<Job>& job, bool second = false)
        {
            auto* npc = ActorOf(*job);
            const auto r = ReadFacts(npc);
            // 1.1.0 (review finding 6): the other framework may need a moment to let go, so its list is read ~1 s later.
            const bool stillListed = job->command == Command::Dismiss && StillListedBy(job->led, r.facts);
            if (npc && TookEffect(job->command, r.facts) && (second || !stillListed)) {
                Log(std::format("{} {} via {}: took effect ({}).", Name(job->command), job->name, job->via, Describe(r)));
                if (stillListed) {
                    Finish(job, StillListedMessage(job->led, job->name), true);
                    return;
                }
                Finish(job, DoneMessage(job->command, job->name), false);
                return;
            }
            if (!second) {
                std::thread([job] {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
                    if (auto* task = SKSE::GetTaskInterface()) { task->AddTask([job] { Verify(job, true); }); }
                }).detach();
                return;
            }
            Log(std::format("{} {} via {}: NO EFFECT after 1 s ({}).", Name(job->command), job->name, job->via, Describe(r)));
            Finish(job, NoResponseMessage(job->name), true);
        }

        bool CallQuest(RE::TESQuest* quest, const char* function, RE::BSScript::IFunctionArguments* args,
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            auto* policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
            if (!quest || !policy) { delete args; return false; }
            const auto handle = policy->GetHandleForObject(RE::TESQuest::FORMTYPE, quest);
            if (handle == policy->EmptyHandle()) { delete args; return false; }
            return vm->DispatchMethodCall(handle, "DialogueFollowerScript", function, args, callback);
        }

        void Failed(const std::shared_ptr<Job>& job, const char* what)
        {
            Log(std::format("{} {}: {} could not be called.", Name(job->command), job->name, what));
            Finish(job, NoResponseMessage(job->name), true);
        }

        // The command itself, on DialogueFollower's script (SFF's or vanilla's: same names). SetFollower takes the NPC;
        // the others act on the NPC the framework picks, so callers make sure that is this one.
        void CallCommand(const std::shared_ptr<Job>& job)
        {
            auto* npc = ActorOf(*job);
            auto check = After([job](RE::BSScript::Variable) { Verify(job); });
            bool sent = false;
            switch (job->command) {
            case Command::Recruit:
                sent = CallQuest(DialogueFollower(), "SetFollower", RE::MakeFunctionArguments(static_cast<RE::TESObjectREFR*>(npc)), check);
                break;
            case Command::Wait: sent = CallQuest(DialogueFollower(), "FollowerWait", RE::MakeFunctionArguments(), check); break;
            case Command::Follow: sent = CallQuest(DialogueFollower(), "FollowerFollow", RE::MakeFunctionArguments(), check); break;
            default: sent = CallQuest(DialogueFollower(), "DismissFollower", RE::MakeFunctionArguments(0, 0), check); break;
            }
            if (!sent) { Failed(job, "DialogueFollowerScript"); }
        }

        void SetDirect(const std::shared_ptr<Job>& job)
        {
            auto* npc = ActorOf(*job);
            if (!npc) { Failed(job, "the NPC"); return; }
            if (job->command == Command::Dismiss) {
                // Teammate flag and factions need Papyrus (NPCB_Router.DismissDirect, shipped with the plugin).
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                auto check = After([job](RE::BSScript::Variable) {
                    // 0.7.91: SFF counts its followers on its next command; after finishing a dismissal SeverActions
                    // started, recount now (SFF's own SyncSFFFollowerState) so its limit is right at once.
                    if (job->syncSff && HasName(FollowerScriptFunctions(), "SyncSFFFollowerState") &&
                        CallQuest(DialogueFollower(), "SyncSFFFollowerState", RE::MakeFunctionArguments(),
                            After([job](RE::BSScript::Variable) { Verify(job); }))) {
                        return;
                    }
                    Verify(job);
                });
                if (!vm || !vm->DispatchStaticCall("NPCB_Router", "DismissDirect", RE::MakeFunctionArguments(static_cast<RE::Actor*>(npc)), check)) {
                    Failed(job, "NPCB_Router.DismissDirect");
                }
                return;
            }
            if (auto* av = npc->AsActorValueOwner()) {
                av->SetActorValue(RE::ActorValue::kWaitingForPlayer, job->command == Command::Wait ? 1.0f : 0.0f);
            }
            npc->EvaluatePackage();
            Verify(job);
        }

        void RunSFFCommand(const std::shared_ptr<Job>& job)
        {
            auto* npc = ActorOf(*job);
            if (job->command == Command::Recruit) {
                // SFF's SetFollower returns silently at its limit: compare its limit (SFF_SKSE.GetMaxFollowers) with
                // the seats in use first, so the player gets the limit message instead of "didn't respond".
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                auto limit = After([job](RE::BSScript::Variable value) {
                    const auto r = ReadFacts(ActorOf(*job));
                    if (value.IsInt() && value.GetSInt() > 0 && r.seatsFilled >= value.GetSInt()) {
                        Log(std::format("recruit {}: Simple Follower Framework's limit {} reached ({}).", job->name, value.GetSInt(), Describe(r)));
                        Finish(job, CapMessage(job->name), true);
                        return;
                    }
                    CallCommand(job);
                });
                if (!vm || !vm->DispatchStaticCall("SFF_SKSE", "GetMaxFollowers", RE::MakeFunctionArguments(), limit)) {
                    Log("recruit: SFF_SKSE.GetMaxFollowers unavailable; calling SetFollower without the limit check.");
                    CallCommand(job);
                }
                return;
            }
            // Wrong-follower fix: name this NPC as SFF's last speaker first (SFF's commands pick the dialogue target if
            // SFF manages it, else the last speaker).
            auto then = After([job](RE::BSScript::Variable) { CallCommand(job); });
            if (!CallQuest(DialogueFollower(), "SFF_SetLastSpeaker", RE::MakeFunctionArguments(static_cast<RE::Actor*>(npc)), then)) {
                Failed(job, "SFF_SetLastSpeaker");
            }
        }

        void Start(RE::Actor* npc, Command command, std::string name, Source source, std::function<void(std::string)> done,
            bool syncSff = false, bool forceDirect = false);
        void ReadSaMode(std::function<void(SaMode)> then);
        void Plan_(const std::shared_ptr<Job>& job, SaMode mode, bool forceDirect);

        // 0.7.107 (user 2026-12-01): SkyrimNet's accompany package goes before any follower order (FollowerRoute.h).
        // SkyrimNet missing: skipped quietly. Then the order goes on whatever the answers were.
        bool SkyrimNetLoaded() { return GetModuleHandleW(L"SkyrimNet.dll") != nullptr; }
        // 0.7.110: SkyrimNet's follow package form (SkyrimNet.esp 0x8; SeverActions.esp ships one with the same editor ID,
        // and SkyrimNet uses whichever the load order puts last). True when the NPC runs either now.
        bool RunsAccompanyPackage(RE::Actor* npc)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* current = npc ? npc->GetCurrentPackage() : nullptr;
            if (!current || !data) { return false; }
            for (const char* plugin : {"SkyrimNet.esp", "SeverActions.esp"}) {
                if (data->LookupModByName(plugin) && data->LookupForm<RE::TESPackage>(0x8, plugin) == current) { return true; }
            }
            return false;
        }
        // The orphaned override (FollowerRoute::FlushOrphanAccompany): register FollowPlayer under the NPC's id now,
        // then unregister it; SkyrimNet removes its override for the form with the row.
        void FlushOrphan(const std::shared_ptr<Job>& job, std::function<void()> then)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            auto* npc = ActorOf(*job);
            auto registered = After([job, then](RE::BSScript::Variable) {
                auto* actor = ActorOf(*job);
                auto* machine = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                auto removed = After([job, then](RE::BSScript::Variable) {
                    auto* a = ActorOf(*job);
                    if (a) { a->EvaluatePackage(); }
                    job->endedAccompany = !RunsAccompanyPackage(a);
                    Log(std::format("{} {} (from {}): removed SkyrimNet's accompany package left behind by a rename ({}; now {}).", Name(job->command), job->name,
                        SourceName(job->source), kAccompanyPackage, RunsAccompanyPackage(a) ? "STILL running it" : "gone"));
                    then();
                });
                if (!actor || !machine || !machine->DispatchStaticCall("SkyrimNetApi", "UnregisterPackage",
                        RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor), RE::BSFixedString(kAccompanyPackage)), removed)) {
                    Log(std::format("{} {}: SkyrimNetApi.UnregisterPackage could not be called for the left-behind accompany package.", Name(job->command), job->name));
                    then();
                }
            });
            if (!npc || !vm || !vm->DispatchStaticCall("SkyrimNetApi", "RegisterPackage",
                    RE::MakeFunctionArguments(static_cast<RE::Actor*>(npc), RE::BSFixedString(kAccompanyPackage), static_cast<std::int32_t>(10),
                        static_cast<std::int32_t>(0), false), registered)) {
                Log(std::format("{} {}: SkyrimNet's accompany package was left behind by a rename, but SkyrimNetApi.RegisterPackage could not be called.", Name(job->command), job->name));
                then();
            }
        }

        void DropAccompanyPackage(const std::shared_ptr<Job>& job, std::function<void()> then)
        {
            auto* npc = ActorOf(*job);
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!npc || !vm || !SkyrimNetLoaded()) { then(); return; }
            auto answer = After([job, then](RE::BSScript::Variable value) {
                const int has = value.IsInt() ? value.GetSInt() : -1;
                if (FlushOrphanAccompany(true, has, RunsAccompanyPackage(ActorOf(*job)))) { FlushOrphan(job, then); return; }
                if (!DropAccompany(true, has)) { then(); return; }
                auto* actor = ActorOf(*job);
                auto* machine = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                auto removed = After([job, then](RE::BSScript::Variable) {
                    if (auto* a = ActorOf(*job)) { a->EvaluatePackage(); }
                    job->endedAccompany = true;
                    Log(std::format("{} {} (from {}): removed SkyrimNet's accompany package ({}).", Name(job->command), job->name, SourceName(job->source), kAccompanyPackage));
                    then();
                });
                if (!actor || !machine || !machine->DispatchStaticCall("SkyrimNetApi", "UnregisterPackage",
                        RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor), RE::BSFixedString(kAccompanyPackage)), removed)) {
                    Log(std::format("{} {}: SkyrimNet's accompany package is on them but SkyrimNetApi.UnregisterPackage could not be called.", Name(job->command), job->name));
                    then();
                }
            });
            if (!vm->DispatchStaticCall("SkyrimNetApi", "HasPackage",
                    RE::MakeFunctionArguments(static_cast<RE::Actor*>(npc), RE::BSFixedString(kAccompanyPackage)), answer)) {
                then(); // an older SkyrimNet without the call: nothing to do
            }
        }

        // 0.7.109: SeverActions' own casual follow (FollowerRoute::EndSaCasual). Its follow script sits on quest
        // SeverActions.esp 0xD62 (SeverActions_Follow.psc L2163). Without SeverActions: skipped quietly.
        constexpr RE::FormID kSaFollowQuest = 0xD62;
        bool CallSaFollow(const char* function, RE::BSScript::IFunctionArguments* args, RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* quest = data && data->LookupModByName("SeverActions.esp") ? data->LookupForm<RE::TESQuest>(kSaFollowQuest, "SeverActions.esp") : nullptr;
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            auto* policy = vm ? vm->GetObjectHandlePolicy() : nullptr;
            if (!quest || !policy) { delete args; return false; }
            const auto handle = policy->GetHandleForObject(RE::TESQuest::FORMTYPE, quest);
            if (handle == policy->EmptyHandle()) { delete args; return false; }
            return vm->DispatchMethodCall(handle, "SeverActions_Follow", function, args, callback);
        }
        void EndSaCasualFollow(const std::shared_ptr<Job>& job, std::function<void()> then)
        {
            auto* npc = ActorOf(*job);
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!npc || !vm || !SeverActionsInstalled() || !data || !data->LookupModByName("SeverActions.esp")) { then(); return; }
            auto companion = After([job, then](RE::BSScript::Variable value) {
                if (value.IsBool() && value.GetBool()) { then(); return; } // on SeverActions' roster: not a casual follow
                auto* actor = ActorOf(*job);
                auto seated = After([job, then](RE::BSScript::Variable inSlot) {
                    if (!EndSaCasual(true, false, inSlot.IsBool() && inSlot.GetBool())) { then(); return; }
                    auto* a = ActorOf(*job);
                    auto stopped = After([job, then](RE::BSScript::Variable) {
                        if (auto* b = ActorOf(*job)) { b->EvaluatePackage(); }
                        job->endedAccompany = true;
                        Log(std::format("{} {} (from {}): ended SeverActions' casual follow (SeverActions_Follow.StopFollowing).", Name(job->command), job->name, SourceName(job->source)));
                        then();
                    });
                    if (!a || !CallSaFollow("StopFollowing", RE::MakeFunctionArguments(static_cast<RE::Actor*>(a)), stopped)) {
                        Log(std::format("{} {}: SeverActions holds them as a casual follower but SeverActions_Follow.StopFollowing could not be called.", Name(job->command), job->name));
                        then();
                    }
                });
                if (!actor || !CallSaFollow("IsInFollowerSlot", RE::MakeFunctionArguments(static_cast<RE::Actor*>(actor)), seated)) { then(); }
            });
            if (!vm->DispatchStaticCall("SeverActionsNativeExt", "Native_GetIsFollower", RE::MakeFunctionArguments(static_cast<RE::Actor*>(npc)), companion)) {
                then();
            }
        }

        bool Command_(RE::StaticFunctionTag*, RE::Actor* npc, RE::BSFixedString text)
        {
            const auto command = Parse(text.c_str() ? std::string_view(text.c_str()) : std::string_view());
            if (!npc || !command) { return false; }
            const char* name = npc->GetDisplayFullName();
            Start(npc, *command, name ? name : "This NPC", Source::Line, nullptr);
            return true;
        }

        void Start(RE::Actor* npc, Command command, std::string name, Source source, std::function<void(std::string)> done,
            bool syncSff, bool forceDirect)
        {
            auto job = std::make_shared<Job>();
            job->id = npc ? npc->GetFormID() : 0;
            job->command = command;
            job->name = name.empty() ? std::string("This NPC") : std::move(name);
            job->source = source;
            job->fromMenu = source == Source::Menu;
            job->syncSff = syncSff;
            job->done = std::move(done);
            { std::scoped_lock lock(jobsMutex); running.insert(job->id); }
            // 0.7.104: SeverActions' mode decides whether its busy bit 1 means it leads (FollowerRoute::SaReallyLeads),
            // so it is read first (afresh, like everything else; answered at once without SeverActions).
            // 0.7.107: SkyrimNet's accompany package first, on every order (menu, dialogue, Group Edit, the follower check).
            DropAccompanyPackage(job, [job, forceDirect] {
                // 0.7.109: then SeverActions' own casual follow (after a load it holds chat-accompany NPCs itself).
                EndSaCasualFollow(job, [job, forceDirect] {
                    ReadSaMode([job, forceDirect](SaMode mode) { Plan_(job, mode, forceDirect); });
                });
            });
        }

        void Plan_(const std::shared_ptr<Job>& job, SaMode mode, bool forceDirect)
        {
            const auto command = job->command;
            const auto r = ReadFacts(ActorOf(*job), mode);
            job->led = WhoLeads(r.facts);
            const auto step = forceDirect && !r.facts.unavailable ? Step::SetDirect : Plan(command, r.facts);
            Log(std::format("{} {} (from {}): {}.", Name(command), job->name, SourceName(job->source), Describe(r)));
            switch (step) {
            case Step::Unavailable: Finish(job, UnavailableMessage(job->name), true); return;
            case Step::Already: Finish(job, AlreadyMessage(job->name), false); return;
            case Step::NotFollowing:
                // 0.7.111: an NPC who only accompanied you: the walk-along was ended before the plan, which is the answer.
                if (job->endedAccompany && (job->command == Command::Dismiss || job->command == Command::Wait)) {
                    const auto said = StoppedAccompanyMessage(job->name, job->command == Command::Wait);
                    NotificationLog::Add(said);
                    Finish(job, said, false);
                    return;
                }
                Finish(job, NotFollowingMessage(job->name), true);
                return;
            case Step::CapReached:
                Log(std::format("recruit {}: the vanilla follower seat holds someone else.", job->name));
                Finish(job, CapMessage(job->name), true);
                return;
            case Step::CallSFF: job->via = "Simple Follower Framework"; RunSFFCommand(job); return;
            case Step::CallVanilla: job->via = "the vanilla follower quest"; CallCommand(job); return;
            default:
                job->via = forceDirect ? "Actor Builder directly (finishing a dismissal SeverActions started)" : "Actor Builder directly";
                if (!forceDirect) {
                    Log(std::format("{} {}: no framework Actor Builder can call seats them ({} leads); setting it directly.", Name(command), job->name, Name(WhoLeads(r.facts))));
                }
                SetDirect(job);
                return;
            }
        }

        // ---- 0.7.91 front door, step 2 (docs/RESEARCH-ONE-PLACE-TO-RECRUIT.md option E): chat hand-over, orphan sweep,
        // SeverActions mode switches. The rules are FollowerRoute::SweepFix (native-tested); this part reads the game. ----

        constexpr RE::FormID kCurrentFollowerFaction = 0x5C84E; // Skyrim.esm
        const auto kChatWindow = std::chrono::seconds(20);

        RE::Actor* SlotActor(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && slot >= 0 && slot < 20 ? data->LookupForm<RE::Actor>(static_cast<RE::FormID>(0x900 + slot), "NPCBuilder.esp") : nullptr;
        }
        int SlotOf(const RE::Actor* actor)
        {
            for (int slot = 0; actor && slot < 20; ++slot) { if (SlotActor(slot) == actor) { return slot; } }
            return -1;
        }
        std::string NameOf(RE::Actor* npc)
        {
            const char* name = npc ? npc->GetDisplayFullName() : nullptr;
            return name && *name ? std::string(name) : std::string("This NPC");
        }

        // SeverActions' last recruit / dismiss / wait / follow event per Actor (SeverActions_FollowerCalledByPlayer,
        // forwarded by the controller: NPCBMenuBridge.FollowerChatEvent).
        struct ChatNote { std::string verb; std::chrono::steady_clock::time_point at; };
        std::mutex chatMutex;
        std::map<RE::FormID, ChatNote> chat;
        bool RecentChat(RE::FormID id, std::string_view verb)
        {
            std::scoped_lock lock(chatMutex);
            const auto it = chat.find(id);
            // 0.7.104: SeverActions sends the verbs capitalised ("Dismiss", "Follow" in the 2026-11-29 log), so 0.7.91-0.7.103
            // never matched them: compare ignoring case.
            return it != chat.end() && _stricmp(it->second.verb.c_str(), std::string(verb).c_str()) == 0 &&
                std::chrono::steady_clock::now() - it->second.at < kChatWindow;
        }

        const char* ModeName(SaMode m) { return Name(m); }

        // SeverActions' "frameworkMode", read live every time (the user may switch it whenever they like).
        void ReadSaMode(std::function<void(SaMode)> then)
        {
            if (!SeverActionsInstalled()) { then(SaMode::Unknown); return; }
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            auto answer = After([then](RE::BSScript::Variable value) {
                const int mode = value.IsInt() ? value.GetSInt() : -1;
                then(mode == 0 ? SaMode::Leads : mode == 1 ? SaMode::Tracking : SaMode::Unknown);
            });
            if (!vm || !vm->DispatchStaticCall("SeverActionsNativeExt2", "Settings_GetInt", RE::MakeFunctionArguments(RE::BSFixedString("frameworkMode")), answer)) {
                Log("SeverActions' mode could not be read (SeverActionsNativeExt2.Settings_GetInt).");
                then(SaMode::Unknown);
            }
        }

        SweepFacts ReadSweep(RE::Actor* npc, SaMode mode, Read& read)
        {
            read = ReadFacts(npc, mode);
            SweepFacts s;
            s.facts = read.facts;
            s.saInstalled = SeverActionsInstalled();
            s.saMode = mode;
            s.saBits = read.saBusy;
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* cff = data ? data->LookupForm<RE::TESFaction>(kCurrentFollowerFaction, "Skyrim.esm") : nullptr;
            s.currentFollower = npc && cff && npc->IsInFaction(cff);
            s.chatRecruitRecent = npc && RecentChat(npc->GetFormID(), "recruit");
            s.chatDismissRecent = npc && RecentChat(npc->GetFormID(), "dismiss");
            s.chatFollowRecent = npc && RecentChat(npc->GetFormID(), "follow");
            s.jobRunning = npc && Running(npc->GetFormID());
            return s;
        }

        void Later(int milliseconds, std::function<void()> f)
        {
            std::thread([milliseconds, f = std::move(f)] {
                std::this_thread::sleep_for(std::chrono::milliseconds(milliseconds));
                if (auto* task = SKSE::GetTaskInterface()) { task->AddTask(f); }
            }).detach();
        }

        std::atomic<bool> sweeping{false};
        std::atomic<bool> sweepAgain{false};
        std::atomic<std::int64_t> sweepStarted{0};
        std::int64_t NowSeconds()
        {
            return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        }
        void EndSweep()
        {
            sweeping.store(false);
            if (sweepAgain.exchange(false)) { ScheduleSweep("asked again while one ran", 500); }
        }

        // ---- 0.7.107: Actors out in the world that Actor Builder counts Backstage / Retired (FollowerRoute::AdoptStray).
        constexpr RE::FormID kBackstageRoom = 0xD62;  // NPCBBackstagecell.esp
        constexpr RE::FormID kHoldingCell = 0x1000;   // NPCBuilder.esp
        std::vector<int> OutsideSlots()
        {
            std::vector<int> slots;
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* room = data ? data->LookupForm<RE::TESObjectCELL>(kBackstageRoom, "NPCBBackstagecell.esp") : nullptr;
            auto* holding = data ? data->LookupForm<RE::TESObjectCELL>(kHoldingCell, "NPCBuilder.esp") : nullptr;
            for (int slot = 0; slot < 20; ++slot) {
                auto* npc = SlotActor(slot);
                if (!npc) { continue; }
                auto* cell = npc->GetParentCell();
                if (OutsideNpcbCells(npc->IsDisabled(), npc->IsDead(), cell != nullptr, cell && cell == room, cell && cell == holding)) {
                    slots.push_back(slot);
                }
            }
            return slots;
        }
        // NPCBMenuBridge.StraySlot(index, adopt) for each slot; the answers come back together (main thread).
        void AskStrays(const std::vector<int>& slots, bool adopt, std::function<void(std::map<int, std::string>)> then)
        {
            struct Gather { std::map<int, std::string> answers; std::size_t left = 0; std::function<void(std::map<int, std::string>)> then; };
            auto gather = std::make_shared<Gather>();
            gather->left = slots.size();
            gather->then = std::move(then);
            if (slots.empty()) { gather->then({}); return; }
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            const auto note = [gather](int slot, std::string answer) {
                gather->answers[slot] = std::move(answer);
                if (--gather->left == 0) { gather->then(gather->answers); }
            };
            for (const int slot : slots) {
                auto callback = After([note, slot](RE::BSScript::Variable value) {
                    note(slot, value.IsString() ? std::string(value.GetString()) : std::string());
                });
                if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "StraySlot", RE::MakeFunctionArguments(static_cast<std::int32_t>(slot), static_cast<bool>(adopt)), callback)) {
                    note(slot, std::string());
                }
            }
        }

        void Act(RE::Actor* npc, Fix fix)
        {
            switch (fix) {
            case Fix::Seat: Start(npc, Command::Recruit, NameOf(npc), Source::Sweep, nullptr); break;
            case Fix::ClearSeat: Start(npc, Command::Dismiss, NameOf(npc), Source::Sweep, nullptr); break;
            case Fix::FinishDismiss: Start(npc, Command::Dismiss, NameOf(npc), Source::Sweep, nullptr, true, true); break;
            default: break;
            }
        }

        // Main thread. Reads the 20 Actors; whatever needs a fix is read again about 4 s later and fixed only if
        // the second read gives the same answer.
        void SweepNow(std::string reason)
        {
            if (!Startup::gameLoaded.load()) { return; }
            if (sweeping.exchange(true)) {
                if (NowSeconds() - sweepStarted.load() < 60) { sweepAgain.store(true); return; }
                Log("the previous follower check never finished (over 60 s); starting a new one.");
            }
            sweepStarted.store(NowSeconds());
            const auto token = Startup::generation.load();
            ReadSaMode([reason, token](SaMode mode) {
              if (token != Startup::generation.load()) { EndSweep(); return; }
              AskStrays(OutsideSlots(), false, [reason, token, mode](std::map<int, std::string> strays) {
                if (token != Startup::generation.load()) { EndSweep(); return; }
                std::array<Fix, 20> first{};
                std::array<std::string, 20> firstStray{};
                int candidates = 0;
                for (const auto& [slot, state] : strays) {
                    if (state.empty() || slot < 0 || slot >= 20) { continue; }
                    firstStray[slot] = state;
                    ++candidates;
                    Log(std::format("check ({}): NPC {} {} is out in the world but counted {}: counted deployed if still so in 4 s.", reason, slot + 1, NameOf(SlotActor(slot)), state));
                }
                for (int slot = 0; slot < 20; ++slot) {
                    auto* npc = SlotActor(slot);
                    if (!npc) { continue; }
                    Read read;
                    const auto s = ReadSweep(npc, mode, read);
                    first[slot] = SweepFix(s);
                    if (first[slot] != Fix::None) {
                        ++candidates;
                        Log(std::format("check ({}): NPC {} {}: {} if still so in 4 s ({}; CurrentFollowerFaction={}; SeverActions recruit/dismiss/follow event in the last 20 s={}/{}/{}).",
                            reason, slot + 1, NameOf(npc), Name(first[slot]), Describe(read), s.currentFollower, s.chatRecruitRecent, s.chatDismissRecent, s.chatFollowRecent));
                    }
                }
                if (candidates == 0) {
                    Log(std::format("check ({}): every Actor is in order (SeverActions mode: {}).", reason, ModeName(mode)));
                    EndSweep();
                    return;
                }
                Later(4000, [first, firstStray, token, reason] {
                    if (token != Startup::generation.load()) { EndSweep(); return; }
                    std::vector<int> again;
                    for (int slot = 0; slot < 20; ++slot) { if (!firstStray[slot].empty()) { again.push_back(slot); } }
                    AskStrays(again, false, [first, firstStray, token, reason](std::map<int, std::string> second) {
                      if (token != Startup::generation.load()) { EndSweep(); return; }
                      std::vector<int> adopt;
                      for (int slot = 0; slot < 20; ++slot) {
                          if (firstStray[slot].empty()) { continue; }
                          if (AdoptStray(firstStray[slot], second[slot])) { adopt.push_back(slot); }
                          else { Log(std::format("check ({}): NPC {} {} changed meanwhile (now: '{}'); left alone.", reason, slot + 1, NameOf(SlotActor(slot)), second[slot])); }
                      }
                      AskStrays(adopt, true, [first, token, reason](std::map<int, std::string> adopted) {
                        if (token != Startup::generation.load()) { EndSweep(); return; }
                        for (const auto& [slot, result] : adopted) {
                            auto* npc = SlotActor(slot);
                            Log(std::format("check ({}): NPC {} {}: {}.", reason, slot + 1, NameOf(npc), result.empty() ? "nothing to do any more" : result));
                            if (StrayAdopted(result)) { NotificationLog::Add(StrayMessage(NameOf(npc))); }
                        }
                    ReadSaMode([first, token, reason](SaMode mode) {
                        if (token != Startup::generation.load()) { EndSweep(); return; }
                        int fixed = 0;
                        bool changed = false;
                        for (int slot = 0; slot < 20; ++slot) {
                            if (first[slot] == Fix::None) { continue; }
                            auto* npc = SlotActor(slot);
                            if (!npc) { continue; }
                            Read read;
                            const auto now = SweepFix(ReadSweep(npc, mode, read));
                            if (now != first[slot]) {
                                Log(std::format("check ({}): NPC {} {} changed meanwhile ({}); left alone.", reason, slot + 1, NameOf(npc), Describe(read)));
                                changed = changed || now != Fix::None;
                                continue;
                            }
                            Log(std::format("check ({}): NPC {} {}: {}.", reason, slot + 1, NameOf(npc), Name(now)));
                            Act(npc, now);
                            ++fixed;
                        }
                        Log(std::format("check ({}): {} fix(es) started (SeverActions mode: {}).", reason, fixed, ModeName(mode)));
                        EndSweep();
                        // 0.7.92: an NPC that moved on to another half-done state (e.g. SeverActions drops an NPC SFF
                        // dismissed about 5 s later) is looked at once more; never more than once in a row.
                        if (changed && reason.rfind("again", 0) != 0) { ScheduleSweep("again: " + reason, 6000); }
                    });
                      });
                    });
                });
              });
            });
        }

        void ScheduleSweep(std::string reason, int milliseconds)
        {
            const auto token = Startup::generation.load();
            Later(milliseconds, [reason = std::move(reason), token] {
                if (token == Startup::generation.load()) { SweepNow(reason); }
            });
        }

        // NPCBMenuBridge.FollowerChatEvent(akActor, asVerb), called by the controller's handler of SeverActions'
        // SeverActions_FollowerCalledByPlayer event (sent BEFORE SeverActions changes anything, hence the delay).
        void ChatEvent_(RE::StaticFunctionTag*, RE::TESForm* form, RE::BSFixedString verb)
        {
            const RE::FormID id = form ? form->GetFormID() : 0;
            std::string text = verb.c_str() ? verb.c_str() : "";
            if (!id) { return; }
            if (auto* task = SKSE::GetTaskInterface()) {
                task->AddTask([id, text] {
                    auto* npc = RE::TESForm::LookupByID<RE::Actor>(id);
                    const int slot = SlotOf(npc);
                    if (slot < 0) { return; } // not an Actor
                    { std::scoped_lock lock(chatMutex); chat[id] = ChatNote{text, std::chrono::steady_clock::now()}; }
                    Log(std::format("SeverActions sent \"{}\" for NPC {} {}; checking in 2 s.", text, slot + 1, NameOf(npc)));
                    ScheduleSweep(std::format("SeverActions {} of {}", text, NameOf(npc)), 2000);
                });
            }
        }

        // 0.7.91: the player reached new cells (a location change loads cells too): at most one check per 10 s.
        class CellEvents final : public RE::BSTEventSink<RE::TESCellFullyLoadedEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::TESCellFullyLoadedEvent*, RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*) override
            {
                static std::atomic<std::int64_t> last{0};
                const auto now = NowSeconds();
                if (now - last.load() >= 10) {
                    last.store(now);
                    ScheduleSweep("new cells loaded", 1500);
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Run(RE::Actor* npc, Command command, std::string name, bool fromMenu, std::function<void(std::string)> done)
    {
        Start(npc, command, std::move(name), fromMenu ? Source::Menu : Source::Line, std::move(done));
    }

    bool SeverActionsInstalled() { return GetModuleHandleW(L"SeverActionsNative.dll") != nullptr; }

    // 0.7.111: walks along on SkyrimNet's follow package (chat accompany; SeverActions' casual follow uses its copy).
    // 0.7.112: or SkyrimNet holds "FollowPlayer" for them (HasPackage = 1) while another package still runs (vanilla test 0807
    // step 19). HasPackage is asked asynchronously; the answer counts for 5 s. Main thread (the menu's publish).
    namespace
    {
        struct HeldAnswer
        {
            int value = -1;
            std::chrono::steady_clock::time_point asked{}, answered{};
        };
        std::mutex heldLock;
        std::array<HeldAnswer, 20> held{};
        std::array<int, 20> lastShown{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};

        void AskHeld(int slot, RE::Actor* npc)
        {
            const auto now = std::chrono::steady_clock::now();
            {
                std::lock_guard lock(heldLock);
                if (now - held[slot].asked < std::chrono::seconds(2)) { return; }
                held[slot].asked = now;
            }
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (!vm || !SkyrimNetLoaded()) { return; }
            auto answer = After([slot](RE::BSScript::Variable value) {
                std::lock_guard lock(heldLock);
                held[slot].value = value.IsInt() ? value.GetSInt() : -1;
                held[slot].answered = std::chrono::steady_clock::now();
            });
            vm->DispatchStaticCall("SkyrimNetApi", "HasPackage",
                RE::MakeFunctionArguments(static_cast<RE::Actor*>(npc), RE::BSFixedString(kAccompanyPackage)), answer);
        }
    }

    bool Accompanying(int slot)
    {
        if (slot < 0 || slot >= 20) { return false; }
        auto* npc = SlotActor(slot);
        if (!npc || npc->IsDead() || !npc->Is3DLoaded()) { return false; }
        const bool runs = RunsAccompanyPackage(npc);
        AskHeld(slot, npc);
        int value = -1;
        bool fresh = false;
        {
            std::lock_guard lock(heldLock);
            value = held[slot].value;
            fresh = held[slot].answered.time_since_epoch().count() != 0 &&
                std::chrono::steady_clock::now() - held[slot].answered < std::chrono::seconds(5);
        }
        const bool along = AccompanyingNow(runs, value, fresh);
        if (static_cast<int>(along) != lastShown[slot]) { // one line per change, for the test logs
            lastShown[slot] = along ? 1 : 0;
            Log(std::format("menu: NPC {} {} accompanying = {} (runs SkyrimNet's follow package: {}; HasPackage FollowPlayer: {}).",
                slot + 1, NameOf(npc), along ? "yes" : "no", runs ? "yes" : "no", fresh ? std::to_string(value) : std::string("not known yet")));
        }
        return along;
    }

    void Loaded()
    {
        { std::scoped_lock lock(jobsMutex); running.clear(); }
        { std::scoped_lock lock(chatMutex); chat.clear(); }
        sweeping.store(false);
        sweepAgain.store(false);
        static CellEvents cells;
        static bool sinkAdded = false;
        if (!sinkAdded) {
            if (auto* source = RE::ScriptEventSourceHolder::GetSingleton()) {
                source->AddEventSink<RE::TESCellFullyLoadedEvent>(&cells);
                sinkAdded = true;
            }
        }
        if (SeverActionsInstalled()) {
            // The controller (0.3.54) registers for SeverActions' event; registrations live in the save, so this runs
            // on every load and new game (registering twice is harmless).
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            auto answer = After([](RE::BSScript::Variable value) {
                Log(value.IsBool() && value.GetBool() ? "listening for SeverActions' recruit / dismiss events." :
                    "SeverActions' events could not be registered (Actor Builder not set up in this save yet?); the follower checks still run.");
            });
            if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "ListenToFollowerChat", RE::MakeFunctionArguments(), answer)) {
                Log("NPCBMenuBridge.ListenToFollowerChat unavailable (older controller scripts?).");
            }
        }
        // After SeverActions' deferred maintenance (about 20-30 s after a load in the logs), which may let go of
        // followers when its mode was switched.
        ScheduleSweep("after loading", 35000);
    }

    void MenuOpened() { ScheduleSweep("menu opened", 200); }

    void Register()
    {
        if (const auto* papyrus = SKSE::GetPapyrusInterface()) {
            papyrus->Register([](RE::BSScript::IVirtualMachine* vm) {
                if (!vm) { return false; }
                vm->RegisterFunction("Command", "NPCB_Router", Command_);
                vm->RegisterFunction("FollowerChatEvent", "NPCBMenuBridge", ChatEvent_); // 0.7.91
                return true;
            });
        }
    }
}
