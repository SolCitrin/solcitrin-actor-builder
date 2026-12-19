#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "StartupState.h"
#include "Settings.h"
#include "FrameworkAPI.h"
#include "RosterState.h"
#include "ActionState.h"
#include "PrismaUI.h"
#include "AppearancePersistence.h"
#include "Spells.h"
#include "Behaviour.h"
#include "PresetsGame.h"
#include "PendingChanges.h"
#include "NotificationLog.h"
#include "OpenTiming.h"
#include "BugReportGame.h"
#include "CasingGame.h"
#include "RequiemPerks.h"
#include "Looks.h"
#include "FollowerRouter.h"
#include "ChildCombat.h"
#include "RaceTable.h"
#include <array>
#include <format>
#include <memory>
#include <optional>
#include <thread>
#include <chrono>

namespace NPCB::Startup
{
    void LogBridge(const char* message) noexcept;
    namespace
    {
        bool PlayerAvailable()
        {
            auto* ui = RE::UI::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            return ui && player && player->GetParentCell() && player->Is3DLoaded() &&
                !ui->IsMenuOpen("Main Menu") && !ui->IsMenuOpen("Loading Menu");
        }
        // 0.7.132 (item 98): the second on-screen message of a set-up started with messages (AnnounceStart).
        void AnnounceResult(int code)
        {
            if (!announce.exchange(false)) { return; }
            const std::string text = SetupResultMessage(code);
            LogBridge(("Set-up finished (controller answer " + std::to_string(code) + "); on-screen message: " + text).c_str());
            if (auto* task = SKSE::GetTaskInterface()) {
                task->AddTask([text] {
                    RE::SendHUDMessage::ShowHUDMessage(text.c_str());
                    NotificationLog::Add(text);
                });
            }
        }

        class RosterResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            explicit RosterResult(std::uint64_t token) : token_(token) {}
            void operator()(RE::BSScript::Variable value) override
            {
                if (token_ != generation.load()) {
                    return;
                }
                std::vector<std::string> values;
                if (value.IsArray()) {
                    const auto array = value.GetArray();
                    if (array && array->size() == 100) {
                        for (const auto& item : *array) {
                            if (!item.IsString()) {
                                break;
                            }
                            values.emplace_back(item.GetString());
                        }
                    }
                }
                OpenTiming::Mark("Papyrus GetRosterV4 answered");
                LogBridge(Roster::Publish(values, token_) ? "Roster snapshot received: 20 slots (V4)." :
                    "Roster snapshot rejected: wrong array shape or stale save.");
                inFlight.store(false);
                Prisma::InspectionComplete(token_);
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            std::uint64_t token_;
        };

        // 0.7.51: the slow GetRosterV4 (about 240 frame-waiting game calls, 3.3 s, measured with 0.7.50) is only the
        // fallback for old controller scripts.
        bool DispatchRosterV4(std::uint64_t token)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new RosterResult(token));
            return vm && vm->DispatchStaticCall("NPCBMenuBridge", "GetRosterV4", RE::MakeFunctionArguments(), callback);
        }

        // 0.7.51 (menu opening speed): names, races, relationship rank, teammate and marriage read in C++ on the main
        // thread (microseconds); NPCBMenuBridge.GetRosterV5 adds the controller's own fields in one cheap call.
        std::array<Roster::Live, 20> ReadLive()
        {
            std::array<Roster::Live, 20> live{};
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* playerBase = player ? player->GetActorBase() : nullptr;
            auto* married = data ? data->LookupForm<RE::TESFaction>(0xC6472, "Skyrim.esm") : nullptr; // PlayerMarriedFaction
            for (std::uint32_t slot = 0; slot < 20 && data; ++slot) {
                auto* actor = data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp");
                if (!actor) { continue; }
                auto& l = live[slot];
                l.present = true;
                const char* name = actor->GetDisplayFullName();
                l.name = name ? name : "";
                auto* race = actor->GetRace();
                const char* raceName = race ? race->GetFullName() : nullptr;
                l.race = raceName ? raceName : "";
                // 0.7.95: a vampire race reads "Nord vampire" (the record's in-game name is the normal race's).
                if (const auto* raceFile = race ? race->GetFile(0) : nullptr; raceFile && std::string_view(raceFile->GetFilename()) == "Skyrim.esm" &&
                    RaceTable::IsVampire(race->GetLocalFormID())) { l.race = RaceTable::Label(race->GetLocalFormID(), l.race); }
                // 1.1.0-test19 (item 134): a child race reads "Nord Child" (its record is named just "Nord").
                if (const auto people = ChildCombat::ChildPeopleOf(race); !people.empty()) { l.race = RaceTable::ChildLabel(people); }
                auto* base = actor->GetActorBase();
                auto* relationship = base && playerBase ? RE::BGSRelationship::GetRelationship(base, playerBase) : nullptr;
                // Lover 0 .. Archnemesis 8 -> Papyrus GetRelationshipRank 4 .. -4 (as CopyNpc::RankFromLevel); none = 0.
                const int level = relationship ? static_cast<int>(relationship->level.get()) : 4;
                l.rank = level < 0 || level > 8 ? 0 : 4 - level;
                l.teammate = actor->IsPlayerTeammate();
                l.married = married && actor->IsInFaction(married);
            }
            return live;
        }

        class RosterV5Result final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            explicit RosterV5Result(std::uint64_t token) : token_(token) {}
            void operator()(RE::BSScript::Variable value) override
            {
                if (token_ != generation.load()) {
                    return;
                }
                std::vector<std::string> core;
                if (value.IsArray()) {
                    if (const auto array = value.GetArray()) {
                        for (const auto& item : *array) { core.emplace_back(item.IsString() ? std::string(item.GetString()) : std::string{}); }
                    }
                }
                OpenTiming::Mark("Papyrus GetRosterV5 answered");
                // 0.7.56: controller 0.3.45+ adds its version as a 61st field (for the bug report's summary.txt).
                if (core.size() == 61) {
                    std::string looks; // 0.7.80's controller 0.3.51 added saved-look flags; 0.7.81 no longer uses them
                    BugReport::SetControllerVersion(Roster::SplitLooks(core.back(), looks));
                    core.pop_back();
                }
                else if (core.size() == 60) { BugReport::SetControllerVersion(""); }
                const auto token = token_;
                auto* task = SKSE::GetTaskInterface();
                if (!value.IsArray() || !task) {
                    LogBridge("GetRosterV5 unavailable (older controller scripts?); falling back to GetRosterV4.");
                    if (!DispatchRosterV4(token)) {
                        LogBridge("Roster dispatch rejected; existing snapshot retained.");
                        inFlight.store(false);
                        Prisma::InspectionComplete(token);
                    }
                    return;
                }
                task->AddTask([core = std::move(core), token] {
                    if (token != generation.load()) { inFlight.store(false); return; }
                    const auto values = Roster::ComposeV5(core, ReadLive());
                    LogBridge(Roster::Publish(values, token) ? "Roster snapshot received: 20 slots (V5: controller fields + C++ reads)." :
                        "Roster snapshot rejected: wrong array shape or stale save.");
                    OpenTiming::Mark("roster read in C++");
                    inFlight.store(false);
                    Prisma::InspectionComplete(token);
                });
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            std::uint64_t token_;
        };

        class Result final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            explicit Result(std::uint64_t token) : token_(token) {}
            void operator()(RE::BSScript::Variable value) override
            {
                if (token_ != generation.load()) {
                    return;
                }
                const int code = value.IsInt() ? value.GetSInt() : 8;
                OpenTiming::Mark("Papyrus GetStatus answered");
                status.store(code >= 0 && code <= 6 ? static_cast<Status>(code) : Status::Unavailable);
                const auto message = "Papyrus startup reply: " + std::to_string(code);
                LogBridge(message.c_str());
                AnnounceResult(code); // 0.7.132: only when this set-up was announced on screen
                // Same menu-close request chain, one bounded array result.
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new RosterV5Result(token_));
                if ((!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "GetRosterV5", RE::MakeFunctionArguments(), callback)) &&
                    !DispatchRosterV4(token_)) {
                    LogBridge("Roster dispatch rejected; existing snapshot retained.");
                    inFlight.store(false);
                    Prisma::InspectionComplete(token_);
                }
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            std::uint64_t token_;
        };

        void DispatchAction(Actions::Request request);

        class ActionResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            ActionResult(std::uint64_t token, std::string name, int slot, int action, std::string text) :
                token_(token), name_(std::move(name)), slot_(slot), action_(action), text_(std::move(text)) {}
            void operator()(RE::BSScript::Variable value) override
            {
                if (token_ != generation.load()) {
                    return;
                }
                const auto raw = value.IsString() ? std::string(value.GetString()) :
                    "Action result unavailable; check Papyrus log.";
                // 0.7.57: Load NPC sets the preset's in-game name: check the game kept its spelling; then the answer
                // gets the right spellings back (Papyrus strings take the game string table's casing).
                if (action_ == 10) { Casing::CheckName(slot_, Presets::NpcNameOf(text_)); }
                else if (action_ == 2) { Casing::CheckName(slot_, text_); }
                const auto message = Casing::FixNow(raw);
                LogBridge(message.c_str()); // 0.7.95: logged with the right spellings ("Imperial", not "IMPERIAL")
                // 0.7.47: the answer names the NPC and the DLL is the only place that logs it (NPCBMenuBridge.Notify
                // shows the top-left message but no longer logs it, controller 0.3.38).
                const auto line = NotificationLog::Named(name_, message);
                // 0.7.35 group edit: the next NPC's action starts as soon as this one answered.
                if (Actions::GroupActive()) {
                    NotificationLog::Add(line);
                    if (auto next = Actions::TakeGroupNext(token_, line)) {
                        inFlight.store(false);
                        DispatchAction(*next);
                        return;
                    }
                    RE::SendHUDMessage::ShowHUDMessage("Actor Builder: group action finished. Open the menu to see every NPC's result.");
                    NotificationLog::Add("Group action finished. Open the menu to see every NPC's result.");
                } else {
                    Actions::Complete(token_, line);
                }
                // Reuse the existing status -> roster result chain after action.
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new Result(token_));
                if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "GetStatus",
                        RE::MakeFunctionArguments(), callback)) {
                    inFlight.store(false);
                    status.store(Status::Unavailable);
                }
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            std::uint64_t token_;
            std::string name_;
            int slot_ = -1, action_ = -1;
            std::string text_;
        };

        // 1.1.0-test35 (item 163): every way an action can fail to start ends its group action too.
        void RefuseAction(const Actions::Request& request, const char* message)
        {
            LogBridge(std::format("Action not started (slot {}, action {}): {}", request.slot + 1, request.action, message).c_str());
            if (Actions::Refuse(request, message)) {
                RE::SendHUDMessage::ShowHUDMessage("Actor Builder: group action stopped. Open the menu to see who was not done.");
            }
        }

        void DispatchAction(Actions::Request request)
        {
            if (request.generation != generation.load()) { return; }
            if (inFlight.exchange(true)) {
                RefuseAction(request, "Action not started: Actor Builder was still busy. Try again.");
                return;
            }
            auto* task = SKSE::GetTaskInterface();
            if (!task) {
                RefuseAction(request, "Action bridge unavailable; no request sent.");
                inFlight.store(false);
                return;
            }
            task->AddTask([request] {
                if (request.generation != generation.load()) {
                    return;
                }
                auto* ui = RE::UI::GetSingleton();
                if (!PlayerAvailable() || !ui || ui->GameIsPaused()) {
                    RefuseAction(request, "Action blocked: return to normal gameplay and try again.");
                    inFlight.store(false);
                    return;
                }
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new ActionResult(request.generation, request.name, request.slot, request.action, request.newName));
                auto slot = request.slot;
                auto action = request.action;
                bool sent = false;
                // 1.1.0-test35 (item 164): Reset and Load NPC record their own behaviour; the menu's earlier choice is old now.
                if (action == 4 || action == 10) { Behaviour::Forget(slot); }
                if (action == 2) { Casing::Expect(slot, request.newName); } // 0.7.78
                else if (action == 10) { Casing::Expect(slot, Presets::NpcNameOf(request.newName)); }
                if (vm && action == 2) {
                    sent = vm->DispatchStaticCall("NPCBMenuBridge", "RenameSlot",
                        RE::MakeFunctionArguments(std::move(slot), RE::BSFixedString(request.newName)), callback);
            } else if (vm && action == 6) {
                bool follower = false, marriage = false;
                int rank = 0;
                if (Actions::ParseSocial(request.newName, follower, marriage, rank)) {
                    sent = vm->DispatchStaticCall("NPCBMenuBridge", "SetSocial",
                        RE::MakeFunctionArguments(std::move(slot), std::move(follower), std::move(marriage), std::move(rank)), callback);
                }
            } else if (vm && action == 10) {
                Looks::NoteOwnChange(slot, false); // 0.7.82
                // 0.7.101: the preset's Remove the vampire face, for a human, elf or orc vampire race (before its look load).
                if (const int face = Presets::VampireFaceOf(request.newName); face >= 0) { Appearance::SetVampireFace(slot, face == 1, "Load NPC"); }
                sent = vm->DispatchStaticCall("NPCBMenuBridge", "LoadPreset",
                    RE::MakeFunctionArguments(std::move(slot), RE::BSFixedString(request.newName)), callback);
            } else if (vm && action == 12) {
                // 0.7.88 front door: the follower router answers through the same result chain as the controller.
                const auto command = FollowerRoute::Parse(request.newName);
                auto* data = RE::TESDataHandler::GetSingleton();
                auto* npc = data && command ? data->LookupForm<RE::Actor>(static_cast<RE::FormID>(0x900 + slot), "NPCBuilder.esp") : nullptr;
                if (npc) {
                    FollowerRouter::Run(npc, *command, request.name, true, [callback](std::string message) mutable {
                        RE::BSScript::Variable value;
                        value.SetString(message);
                        RE::SendHUDMessage::ShowHUDMessage(message.c_str());
                        (*callback)(value);
                    });
                    sent = true;
                }
            } else if (vm && action == 13) {
                // 0.7.120: Settings > Prepare to uninstall (docs/PLAN-UNINSTALL-SAFETY.md); slot is unused.
                sent = vm->DispatchStaticCall("NPCBMenuBridge", "PrepareUninstall", RE::MakeFunctionArguments(), callback);
            } else if (vm && action == 14) {
                // 1.2.1-test1 (roadmap 167): the Follower page's Reset Clothes button.
                sent = vm->DispatchStaticCall("NPCBMenuBridge", "ResetChildClothes", RE::MakeFunctionArguments(std::move(slot)), callback);
            } else if (vm && action == 9) {
                sent = vm->DispatchStaticCall("NPCBMenuBridge", "ReviveSlot", RE::MakeFunctionArguments(std::move(slot)), callback);
            } else if (vm && action == 8) {
                sent = vm->DispatchStaticCall("NPCBMenuBridge", "ChangeClass",
                    RE::MakeFunctionArguments(std::move(slot), RE::BSFixedString(request.newName)), callback);
            } else if (vm && action == 7) {
                sent = vm->DispatchStaticCall("NPCBMenuBridge", "ChangeCombatStyle",
                    RE::MakeFunctionArguments(std::move(slot), RE::BSFixedString(request.newName)), callback);
            } else if (vm && action == 5) {
                sent = vm->DispatchStaticCall("NPCBMenuBridge", "ChangeVoice",
                    RE::MakeFunctionArguments(std::move(slot), RE::BSFixedString(request.newName)), callback);
            } else if (vm && action == 4) {
                Looks::NoteOwnChange(slot, true); // 0.7.82: Reset gives Actor Builder's original look
                Appearance::SetVampireFace(slot, false, "Reset"); // 0.7.101: off, the remembered head texture set back first
                sent = vm->DispatchStaticCall("NPCBMenuBridge", "ResetSlot",
                    RE::MakeFunctionArguments(std::move(slot)), callback);
            } else if (vm && action == 3) {
                Looks::NoteOwnChange(slot, false); // 0.7.82
                // 0.7.101: a human, elf or orc vampire race takes the race window's Remove the vampire face box (on or off);
                // any other race keeps the setting remembered (RaceLookKey puts the head texture set back on it).
                if (RaceTable::FaceOptionalKey(request.newName)) { Appearance::SetVampireFace(slot, request.noVampireFace, "race change"); }
                sent = vm->DispatchStaticCall("NPCBMenuBridge", request.keepFace ? "ChangeRaceKeepFace" : "ChangeRace",
                    RE::MakeFunctionArguments(std::move(slot), RE::BSFixedString(request.newName)), callback);
            } else if (vm) {
                    sent = vm->DispatchStaticCall("NPCBMenuBridge", "RunSlotAction",
                        RE::MakeFunctionArguments(std::move(slot), std::move(action)), callback);
                }
                if (!sent) {
                    RefuseAction(request, "Action dispatch failed; no success claimed. Check logs.");
                    inFlight.store(false);
                    return;
                }
                LogBridge("Confirmed slot action dispatched after menu close.");
            });
        }

        // ---- 0.7.28: what the menu left pending, one Papyrus call at a time (the controller refuses while busy, and
        // NPCBMenuBridge.AfterMenu waits and retries while it is), then the confirmed action, if any. ----
        struct Chain
        {
            std::vector<Pending::Item> items;
            std::optional<Actions::Request> after;
            std::uint64_t token = 0;
            std::size_t next = 0;
            std::string summary;
        };
        void RunChain(std::shared_ptr<Chain> chain);

        class ChainResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            ChainResult(std::shared_ptr<Chain> chain, Pending::Item item) : chain_(std::move(chain)), item_(std::move(item)) {}
            void operator()(RE::BSScript::Variable value) override
            {
                const auto raw = value.IsString() ? std::string(value.GetString()) : std::string("no result");
                if (item_.kind == Pending::kRename) { Casing::CheckName(item_.slot, item_.text); } // 0.7.57
                const auto message = Casing::FixNow(raw);
                // 0.7.95: logged after the spelling fix, so NPCBMenu.log reads "Imperial", not "IMPERIAL".
                LogBridge(std::format("After menu: slot {} change {} -> {}", item_.slot + 1, item_.kind, message).c_str());
                // The same answers NPCBMenuBridge.AfterMenu shows top left; 0.7.47: logged here, once, naming the NPC.
                if (item_.kind == Pending::kRename || item_.kind == Pending::kSocial || item_.kind == Pending::kSavePreset || !Pending::RecordSucceeded(item_.kind, message)) {
                    const auto roster = Roster::Read();
                    NotificationLog::Add(NotificationLog::Named(item_.slot >= 0 && item_.slot < 20 ? roster.names[static_cast<std::size_t>(item_.slot)] : std::string{}, message));
                    chain_->summary += (chain_->summary.empty() ? "" : " ") + message;
                }
                RunChain(chain_);
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            std::shared_ptr<Chain> chain_;
            Pending::Item item_;
        };

        void FinishChain(const std::shared_ptr<Chain>& chain)
        {
            if (!chain->summary.empty()) { Actions::Complete(chain->token, chain->summary, false); } // lines logged by ChainResult
            inFlight.store(false);
            if (chain->after && chain->token == generation.load()) { DispatchAction(*chain->after); }
        }

        void RunChain(std::shared_ptr<Chain> chain)
        {
            if (chain->token != generation.load()) { inFlight.store(false); return; }
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            while (chain->next < chain->items.size()) {
                const auto item = chain->items[chain->next++];
                bool follower = false, marriage = false;
                int rank = 0;
                if (item.kind == Pending::kSocial && !Actions::ParseSocial(item.text, follower, marriage, rank)) { continue; }
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new ChainResult(chain, item));
                if (item.kind == Pending::kRename) { Casing::Expect(item.slot, item.text); } // 0.7.78
                int kind = item.kind, slot = item.slot;
                if (vm && vm->DispatchStaticCall("NPCBMenuBridge", "AfterMenu",
                        RE::MakeFunctionArguments(std::move(kind), std::move(slot), RE::BSFixedString(item.text),
                            std::move(follower), std::move(marriage), std::move(rank)), callback)) {
                    return; // the callback continues the chain
                }
                LogBridge(std::format("After menu: dispatch FAILED for slot {} change {} ({}); check NPCBMenuBridge.pex.", item.slot + 1, item.kind, item.text).c_str());
                chain->summary += (chain->summary.empty() ? "" : " ") + std::string("A change made in the menu could not be saved (check the logs).");
            }
            FinishChain(chain);
        }

        // after: the confirmed action to run once the pending changes are in (none when the close was not confirmed).
        void DispatchPendingThen(std::optional<Actions::Request> after, int skipSlot)
        {
            const auto token = generation.load();
            auto items = Pending::Take(token, skipSlot);
            if (items.empty()) {
                if (after) { DispatchAction(*after); }
                return;
            }
            if (inFlight.exchange(true)) {
                LogBridge("After menu: another request is running; pending menu changes dropped (the NPC keeps what the menu set until the next load).");
                if (after) { RefuseAction(*after, "Action not started: Actor Builder was still busy. Try again."); } // 1.1.0-test35
                return;
            }
            auto chain = std::make_shared<Chain>();
            chain->items = std::move(items);
            chain->after = std::move(after);
            chain->token = token;
            LogBridge(std::format("After menu: {} pending change(s) to record.", chain->items.size()).c_str());
            if (auto* task = SKSE::GetTaskInterface()) {
                task->AddTask([chain] { RunChain(chain); });
            } else {
                inFlight.store(false);
                if (chain->after) { RefuseAction(*chain->after, "Action bridge unavailable; no request sent."); } // 1.1.0-test35
            }
        }

        void Dispatch(bool initialize)
        {
            if (inFlight.exchange(true)) {
                return;
            }
            LogBridge(initialize ? "Queued explicit initialization after menu close." :
                "Queued read-only status after menu close.");
            const auto token = generation.load();
            auto* task = SKSE::GetTaskInterface();
            if (!task) {
                inFlight.store(false);
                status.store(Status::Unavailable);
                if (!initialize) { Prisma::InspectionComplete(token); }
                if (initialize) { AnnounceResult(8); }
                return;
            }
            task->AddTask([initialize, token] {
                if (token != generation.load()) {
                    return;
                }
                auto* ui = RE::UI::GetSingleton();
                // Never start from a render callback or while game menus/loading
                // are active. Rejected requests are not retried automatically.
                if (!PlayerAvailable() || !ui || (initialize && ui->GameIsPaused())) {
                    inFlight.store(false);
                    status.store(Status::Unsafe);
                    LogBridge("Startup request declined: game unavailable or still paused.");
                    if (!initialize) { Prisma::InspectionComplete(token); }
                    if (initialize) { AnnounceResult(5); }
                    return;
                }
                if (!gameLoaded.exchange(true)) {
                    LogBridge("Loaded player verified on explicit menu request; lifecycle notification was absent.");
                }
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                if (!vm) {
                    inFlight.store(false);
                    status.store(Status::Unavailable);
                    if (!initialize) { Prisma::InspectionComplete(token); }
                    if (initialize) { AnnounceResult(8); }
                    return;
                }
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new Result(token));
                LogBridge(initialize ? "Dispatching NPCBMenuBridge.Initialize." : "Dispatching NPCBMenuBridge.GetStatus.");
                OpenTiming::Mark("Papyrus GetStatus sent");
                if (!vm->DispatchStaticCall("NPCBMenuBridge", initialize ? "Initialize" : "GetStatus",
                        RE::MakeFunctionArguments(), callback)) {
                    inFlight.store(false);
                    status.store(Status::Unavailable);
                    LogBridge("Papyrus dispatch rejected; check matching NPCBMenuBridge.pex.");
                    if (!initialize) { Prisma::InspectionComplete(token); }
                    if (initialize) { AnnounceResult(8); }
                }
            });
        }
    }

    // ---- 0.7.132 (item 98, user 2026-12-08): turning Actor Builder on gives feedback. The SKSE page closes itself on a
    // save that is not set up, set-up starts as soon as the game runs again, and two on-screen messages say
    // "initializing" and the result. The hotkey on such a save starts set-up the same way (it used to wait for the next
    // close of the SKSE page: the Actor Builder menu does not open while a set-up is queued). ----
    namespace
    {
        const char* StatusName(Status value) noexcept
        {
            switch (value) {
            case Status::Fresh: return "not set up";
            case Status::Initializing: return "initializing";
            case Status::Ready: return "ready";
            case Status::Partial: return "partial";
            case Status::Stopped: return "stopped";
            case Status::Unsafe: return "declined (not normal gameplay)";
            case Status::Missing: return "file missing";
            case Status::Queued: return "set-up queued";
            case Status::Unavailable: return "bridge unavailable";
            default: return "not checked yet";
            }
        }
        std::chrono::steady_clock::time_point lastPageFrame{};
        std::atomic<long long> lastPageDrawn{-100000}; // ms on the steady clock
        long long SteadyMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    }
    bool PageOnScreen() { return SteadyMs() - lastPageDrawn.load() <= 1000; }
    bool PageDrawn()
    {
        const auto now = SteadyMs();
        return now - lastPageDrawn.exchange(now) > 1000;
    }

    // 0.7.133 (test 0832 B1 failed: the page stayed open on a new character): read on the page's FIRST frame of each
    // opening (a frame after more than half a second without one), right in the render, not in a task after the open
    // event. 0.7.132 used CommonLib's TESQuest::IsRunning(), which is true for a quest that never started (it only tests
    // "not stopping" and "no promote task"), so a save that is not set up always read as set up, and nothing was logged.
    // Now: the controller quest is stopped (TESQuest::IsStopped: neither Enabled nor StageWait), the state the
    // controller's GetInitializationStatus reports as 0 (or 4, which Initialize answers with a message). Every opening
    // logs what was read and what the page does.
    bool PageFrame()
    {
        const auto now = std::chrono::steady_clock::now();
        const bool opened = now - lastPageFrame > std::chrono::milliseconds(500);
        lastPageFrame = now;
        if (!opened) { return false; }
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* quest = data ? data->LookupForm<RE::TESQuest>(0xA00, "NPCBuilder.esp") : nullptr;     // NPCBPoolController
        auto* access = data ? data->LookupForm<RE::SpellItem>(0x1300, "NPCBuilder.esp") : nullptr; // Backstage Access
        const bool loaded = PlayerAvailable();
        const bool stopped = quest && quest->IsStopped();
        const bool power = player && access && player->HasSpell(access); // logged only: a "coc" new game may keep it
        const bool fresh = loaded && stopped;
        const auto before = status.load();
        // A new game started with "coc" from the main menu sends SKSE no new-game message (test 0832 log): the status
        // of the save loaded before stays. A stopped quest cannot be "ready", so that stale answer is dropped.
        if (fresh && (before == Status::Ready || before == Status::Partial || before == Status::Initializing)) {
            status.store(Status::Unknown);
        }
        // Set up (or no game): a later not-set-up game in this session may close the page again.
        if (!fresh) { autoClosed.store(~0ULL); }
        nativeFresh.store(fresh ? 1 : 0);
        LogBridge(std::format("SKSE page opened. Read in C++: player loaded {}, controller quest {} (flags {:04X}), Backstage Access on the "
            "player {}, last status {}{} -> {}.",
            loaded ? "yes" : "no", !quest ? "missing" : stopped ? "stopped" : "started", quest ? static_cast<unsigned>(quest->data.flags.underlying()) : 0U,
            power ? "yes" : "no", StatusName(before), status.load() != before ? " (stale from the save loaded before: dropped)" : "",
            fresh ? "not set up" : "set up before, or no game: the page stays open").c_str());
        return true;
    }

    void AnnounceStart(const char* from)
    {
        announce.store(true);
        constexpr const char* text = "Actor Builder is initializing. This takes a few seconds; a message says when it is ready.";
        RE::SendHUDMessage::ShowHUDMessage(text);
        NotificationLog::Add(text);
        LogBridge(std::format("Set-up requested from {}: on-screen message shown (initializing).", from).c_str());
    }

    void BeginSetup(const char* from)
    {
        if (!pending.load() || inFlight.load()) { return; }
        AnnounceStart(from);
        HandleFrameworkEvent(2, Dispatch);
    }

    namespace
    {
        // The framework window was closed by its flag (no close event follows, PrismaHandoff.h): set-up starts once the
        // window is gone, the game is no longer paused and no other request runs. Checked every 100 ms on the main
        // thread for up to 60 s; after that the set-up stays queued and runs at the next close of the SKSE page.
        void TrySetupAfterClose(std::uint64_t token)
        {
            if (token != generation.load() || !closeForSetup.load()) { return; }
            auto* ui = RE::UI::GetSingleton();
            auto* main = SKSEMenuFramework::GetMainWindow();
            if ((main && main->IsOpen.load()) || !ui || ui->GameIsPaused() || !PlayerAvailable() || inFlight.load()) { return; }
            if (!closeForSetup.exchange(false)) { return; }
            BeginSetup("the SKSE page (closed by itself)");
        }

        void WaitThenSetup(std::uint64_t token)
        {
            std::thread([token] {
                for (int i = 0; i < 600; ++i) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    if (token != generation.load() || !closeForSetup.load()) { return; }
                    if (auto* task = SKSE::GetTaskInterface()) { task->AddTask([token] { TrySetupAfterClose(token); }); }
                }
                if (token == generation.load() && closeForSetup.exchange(false)) {
                    LogBridge("SKSE page closed for set-up, but the game stayed paused for 60 s: set-up waits for the next close of the SKSE page.");
                }
            }).detach();
        }
    }

    bool RequestCloseForSetup(bool logDecision)
    {
        if (!ShouldCloseForSetup()) {
            // 0.7.133: a not-set-up save whose page stays open says why (a miss is never silent again).
            if (logDecision && nativeFresh.load() == 1) {
                const char* why = !pending.load() ? "no set-up could be queued (status refuses it)" :
                    inFlight.load() ? "another request is running" : closeForSetup.load() ? "it is already closing for set-up" :
                    autoClosed.load() == generation.load() ? "it already closed itself once for this game (a refused set-up never loops)" : "unknown";
                LogBridge(std::format("SKSE page stays open on a save that is not set up: {} (last status {}).", why, StatusName(status.load())).c_str());
            }
            return false;
        }
        auto* main = SKSEMenuFramework::GetMainWindow();
        if (!main) { return false; }
        const auto token = generation.load();
        autoClosed.store(token);
        closeForSetup.store(true);
        main->IsOpen.store(false); // the official window flag, as the "Open Actor Builder menu" button uses it
        LogBridge("SKSE page opened on a save that is not set up: the page closes itself; set-up starts when the game runs again.");
        WaitThenSetup(token);
        return true;
    }

    void Inspect()
    {
        // Read saved controller state and live display names, never initialize.
        Dispatch(false);
    }

    void OnMenuClosed()
    {
        const int resetSlot = Actions::QueuedResetSlot();
        if (auto request = Actions::TakeOnClose()) {
            // 0.7.101: the NPC page's vampire face switches (a confirmed race change, Reset or Load NPC of that NPC wins).
            Appearance::ApplyPendingVampireFaces(request->action == 3 || request->action == 4 || request->action == 10 ? request->slot : resetSlot);
            pageSeen.store(false);
            refresh.store(false);
            DispatchPendingThen(std::move(request), resetSlot);
            return;
        }
        Appearance::ApplyPendingVampireFaces(-1); // 0.7.101
        if (Pending::Any(generation.load())) {
            // Only possible while NPCB is ready (no Enable request waiting); the roster is re-read at the next opening.
            pageSeen.store(false);
            refresh.store(false);
            DispatchPendingThen(std::nullopt, -1);
            return;
        }
        HandleFrameworkEvent(2, Dispatch);
    }

    void OnMenuClosedWithoutAction()
    {
        Appearance::ApplyPendingVampireFaces(-1); // 0.7.101
        DispatchPendingThen(std::nullopt, -1);
    }

    // Both interfaces use the same queue, callbacks and Papyrus controller.
    void __stdcall OnFrameworkEvent(SKSEMenuFramework::Model::EventType event)
    {
        if (event == SKSEMenuFramework::Model::kCloseMenu) { Settings::frameworkCapture.store(false); } // 0.7.79: page closed, stop waiting
        if (Prisma::FrameworkEvent(event)) { return; }
        // 0.7.132: the page closed itself for set-up; WaitThenSetup starts it once the game runs (not from this event).
        if (event == SKSEMenuFramework::Model::kCloseMenu && closeForSetup.load()) { return; }
        if (event == SKSEMenuFramework::Model::kCloseMenu) { OnMenuClosed(); return; }
        HandleFrameworkEvent(event, Dispatch);
    }

    void InitializeRuntime(const void* skse)
    {
        // 0.7.113: CommonLibSSE-NG v16 opens its own "<plugin name>.log" (= NPCBMenu.log, truncated) unless told not to;
        // Actor Builder writes that file itself (Plugin.cpp Log), so CommonLib's log stays off.
        SKSE::Init(static_cast<const SKSE::LoadInterface*>(skse), { .log = false });
        SKSE::AllocTrampoline(512); // input hook (kInputLoaded, 14 bytes); child combat (kPostPostLoad: 2 jumps + 2 package calls, 56) + room
        Appearance::Initialize();
        Spells::Initialize();
        Behaviour::Initialize();
        Presets::Initialize(); // 0.7.41 NPC presets
        RequiemPerks::Initialize(); // 0.7.60 NPCBAppearance.SyncRequiemPerks
        Casing::Initialize(); // 0.7.75 co-save: exact spelling of the names Actor Builder gave
    }
}