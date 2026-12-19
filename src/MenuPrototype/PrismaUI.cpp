#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "ChildCombat.h" // 1.0.1-test7
#include "FollowerRouter.h"
#include "PrismaUI.h"
#include "PrismaProtocol.h"
#include "PrismaHandoff.h"
#include "HeadDiagnostics.h"
#include "StartupState.h"
#include "RosterState.h"
#include "ActionState.h"
#include "FrameworkAPI.h"
#include "AppearancePersistence.h"
#include "Spells.h"
#include "SpellCatalog.h"
#include "ExtraRecords.h"
#include "VoicePreview.h"
#include "Behaviour.h"
#include "PendingChanges.h"
#include "NotificationLog.h"
#include "Presets.h"
#include "PresetsGame.h"
#include "CopyNpcGame.h"
#include "OpenTiming.h"
#include "BugReportGame.h"
#include "CasingGame.h"
#include "RequiemPerks.h"
#include "Looks.h"
#include "Hotkey.h"
#include "Settings.h"
#include <Windows.h>
#pragma warning(push, 0)
#include <PrismaUI_API.h>
#pragma warning(pop)
#include <atomic>
#include <functional>
#include <cstring>
#include <chrono>
#include <format>
#include <vector>
#include "SolCitrinInput.h"

namespace NPCB::Startup { void LogBridge(const char* message) noexcept; }

namespace NPCB::Prisma
{
    namespace
    {
        PRISMA_UI_API::IVPrismaUI1* api = nullptr;
        PrismaView view = 0;
        std::atomic<bool> ready{false};
        std::atomic<bool> handedOff{false};
        std::atomic<bool> ownsMenu{false};
        std::atomic<bool> inspecting{false};
        std::atomic<const char*> problem{nullptr}; // 1.1.0-test33: see Problem()
        std::uint64_t inspectionGeneration = 0;
        // The following fields are accessed only on SKSE's game-task thread.
        bool visible = false;
        bool closing = false;
        std::uint64_t session = 0;
        std::uint64_t visibleGeneration = 0;
        std::chrono::steady_clock::time_point focusDeadline;
        std::string notice;
        // 0.7.33: counts every command that can change something, so the menu can match each answer to its command
        // (the group-edit batch runner sends one command per NPC and must not read an older answer from a poll).
        std::uint64_t commandCount = 0;
        // 0.7.56: the one-time "a crash involved Actor Builder" notice, shown during the first opening after the crash.
        std::string crashNotice;
        // 0.7.128 (open item 80): QSNO's colour preset, read once per opening and sent with every state.
        std::string qsoTheme = "{\"found\":false,\"theme\":0,\"source\":\"\"}";

        // 0.7.37: a yellow result line in a menu window, also kept in the notification log.
        void Say(std::string text)
        {
            NotificationLog::Add(text);
            notice = std::move(text);
        }

        void Task(std::function<void()> task)
        {
            if (auto* tasks = SKSE::GetTaskInterface()) { tasks->AddTask(std::move(task)); }
        }

        bool GameAvailable()
        {
            auto* ui = RE::UI::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            return ui && player && player->GetParentCell() &&
                player->Is3DLoaded() && !ui->IsMenuOpen("Main Menu") && !ui->IsMenuOpen("Loading Menu");
        }

        bool FrameworkOpen()
        {
            auto* main = SKSEMenuFramework::GetMainWindow();
            return main && main->IsOpen.load();
        }

        void Publish()
        {
            if (!api || !view || !ready.load() || !visible || closing) { return; }
            const auto publishStart = OpenTiming::Clock::now();
            const auto roster = Roster::Read();
            const auto available = Actions::Available() && !Actions::Selected();
            std::string data = "{\"build\":" + Protocol::Quote(BugReport::menuBuild) + ",\"generation\":" + Protocol::Quote(std::to_string(visibleGeneration)) +
                ",\"session\":" + Protocol::Quote(std::to_string(session)) +
                ",\"status\":" + Protocol::Quote(Startup::Description()) +
                ",\"result\":" + Protocol::Quote(notice.empty() ? Actions::Result() : notice) +
                ",\"commandCount\":" + std::to_string(commandCount) +
                ",\"logSequence\":" + Protocol::Quote(std::to_string(NotificationLog::Sequence())) +
                ",\"settingUp\":" + (Startup::SettingUp() ? "true" : "false") + // 0.7.84 (A1): replaces canEnable

                ",\"busy\":" + (Startup::inFlight.load() || Actions::HasQueued() || Startup::pending.load() ? "true" : "false") +
                ",\"rosterAvailable\":" + (roster.available ? "true" : "false") +
                ",\"crashNotice\":" + Protocol::Quote(crashNotice) +
                ",\"qso\":" + qsoTheme + // 0.7.128 (open item 80)
                // 0.7.82: NPA.dll present (the Reset pop-ups may then mention its Revert).
                ",\"npaInstalled\":" + (Looks::NpaInstalled() ? "true" : "false") +
                // 0.7.88 front door: SeverActions present (the Follower window's chat hint names it only then).
                ",\"severActions\":" + (FollowerRouter::SeverActionsInstalled() ? "true" : "false") +
                // 1.1.0-test19 (item 130): OStim or SexLab installed: child voices only for child Actors.
                ",\"adultScenes\":" + (Appearance::AdultScenesInstalled() ? "true" : "false") +
                ",\"navKeys\":" + BugReport::NavKeysJson() + ",\"hiddenSpells\":" + BugReport::HiddenSpellsJson() + // 0.7.79 Hide spell
                // 0.7.78 previous / next NPC keys (the menu reads them)
                // 0.7.43 Copy NPC: the NPC last under the crosshair (or the console selection), null when none.
                ",\"copyTarget\":" + CopyNpc::TargetJson() + ",\"slots\":[";
            for (std::size_t i = 0; i < 20; ++i) {
                if (i) { data += ','; }
                data += "{\"index\":" + std::to_string(i) + ",\"name\":" + Protocol::Quote(roster.names[i]) +
                    ",\"state\":" + Protocol::Quote(roster.available ? roster.states[i] : "Unavailable") +
                    ",\"race\":" + Protocol::Quote(roster.races[i]) +
                    // 0.7.11: read live from the base form (main thread; Publish runs in SKSE tasks).
                    ",\"voice\":" + Protocol::Quote(Appearance::VoiceKey(static_cast<int>(i))) +
                    ",\"female\":" + (Appearance::IsFemale(static_cast<int>(i)) ? "true" : "false") +
                    // 0.7.14: current combat style key, live from the base form like the voice.
                    ",\"combatStyle\":" + Protocol::Quote(Appearance::CombatStyleKey(static_cast<int>(i))) +
                    // 0.7.15: class key from the base form; level for the class dialog.
                    ",\"class\":" + Protocol::Quote(Appearance::ClassKey(static_cast<int>(i))) +
                    ",\"canClass\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    // 0.7.19: spells the NPC knows (added = removable) and its five magic skills.
                    ",\"spells\":" + Spells::SlotJson(static_cast<int>(i)) +
                    // 0.7.20: stats page (level, health/magicka/stamina, 18 skills).
                    ",\"stats\":" + Spells::StatsJson(static_cast<int>(i)) +
                    ",\"canSpells\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    ",\"canCombatStyle\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    ",\"social\":" + Protocol::Quote(roster.socials[i]) +
                    // 0.7.28: rename / follower change waiting for the menu to close ("" = none).
                    ",\"pendingName\":" + Protocol::Quote(Pending::Get(Startup::generation.load(), Pending::kRename, static_cast<int>(i))) +
                    ",\"pendingSocial\":" + Protocol::Quote(Pending::Get(Startup::generation.load(), Pending::kSocial, static_cast<int>(i))) +
                    // 0.7.41: "Save NPC" waiting for the menu to close (the preset name, "" = none).
                    ",\"pendingSave\":" + Protocol::Quote(Pending::Get(Startup::generation.load(), Pending::kSavePreset, static_cast<int>(i))) +
                    // 0.7.22: live behaviour (engine flags, base flags, quest aliases, personality) and NPCB's own choice.
                    ",\"behaviour\":" + Behaviour::SlotJson(static_cast<int>(i)) +
                    // 0.7.23: incl. edits made since the menu opened; survival waits for the menu to close.
                    ",\"behaviourChoice\":" + Protocol::Quote(Behaviour::ChoiceText(static_cast<int>(i), roster.behaviours[i])) +
                    ",\"survivalPending\":" + std::to_string(Behaviour::PendingSurvival(static_cast<int>(i))) +
                    ",\"canBehaviour\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    ",\"canSocial\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    ",\"canVoice\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    ",\"canRace\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    ",\"canReset\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    // 0.7.82: this NPC's Reset pop-up mentions NPA's Revert (NPA installed, look not vouched for by Actor Builder).
                    ",\"resetNpaNote\":" + (Looks::ResetNpaNote(static_cast<int>(i)) ? "true" : "false") +
                    Appearance::VampireFaceJson(static_cast<int>(i)) + // 0.7.101 Remove the vampire face
                    ",\"canRename\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    ",\"canDeploy\":" + (available && roster.available && Protocol::CanMove(roster.states[i], false) ? "true" : "false") +
                    ",\"canRecall\":" + (available && roster.available && Protocol::CanMove(roster.states[i], true) ? "true" : "false") +
                    // 0.7.111: walks along on SkyrimNet's follow package (chat accompany) without being a follower.
                    ",\"accompanying\":" + (FollowerRouter::Accompanying(static_cast<int>(i)) ? "true" : "false") +
                    // 1.0.1-test7: one of Actor Builder's child Actors (no marriage, no Lover) and its "Child can fight" switch.
                    ",\"child\":" + (ChildCombat::IsChildSlot(static_cast<int>(i)) ? "true" : "false") +
                    ",\"childVoice\":" + (Appearance::HasChildVoice(static_cast<int>(i)) ? "true" : "false") + // 1.1.0-test19: no marriage, no Lover either
                    ",\"childFight\":" + (ChildCombat::CanFight(static_cast<int>(i)) ? "true" : "false") + '}';
            }
            data += "]}";
            // Pass data as an argument, never concatenate names into JS source.
            const auto built = OpenTiming::ElapsedMs(publishStart);
            api->InteropCall(view, "npcbReceive", data.c_str());
            OpenTiming::Mark(std::format("menu data sent ({} bytes, built in {} ms, handed to the page in {} ms)", data.size(), built, OpenTiming::ElapsedMs(publishStart) - built));
        }

        void RefreshShift(); // 1.1.0, below
        struct CloseToken
        {
            std::uint64_t generation, session;
            bool dispatch;
        };
        CloseToken closingToken{};
        std::chrono::steady_clock::time_point closeDeadline;

        void AcknowledgeClose(CloseToken token)
        {
            if (token.generation != Startup::generation.load() || token.session != session ||
                visibleGeneration != token.generation || !closing) { return; }
            if (api->IsHidden(view) && !api->HasFocus(view)) {
                // 0.7.23: behaviour edited in this opening goes to the controller now, however the menu closed.
                Behaviour::Flush(Actions::QueuedResetSlot(), Roster::Read().behaviours);
                closing = false;
                ownsMenu.store(false);
                if (token.dispatch) { Startup::OnMenuClosed(); }
                return;
            }
            if (std::chrono::steady_clock::now() < closeDeadline) { return; }
            // Do not run gameplay work if input/pause release is unconfirmed. Behaviour edits are already
            // on the actor; their record and survival still go to the controller (Papyrus waits for unpause).
            (void)Actions::TakeOnClose();
            Actions::DiscardGroup();
            Startup::OnMenuClosedWithoutAction();
            Behaviour::Flush(-1, Roster::Read().behaviours);
            Startup::pending.store(false);
            closing = false;
            ownsMenu.store(false);
            Startup::LogBridge("Prisma close not acknowledged; request discarded. Framework fallback retained.");
        }

        void Close(bool dispatch)
        {
            if (!visible || closing) { return; }
            Settings::hotkeyCapture.store(false); // 0.7.63
            BugReport::FlushPageSettings(); // 0.7.126: page settings changed in this opening reach Settings.json now
            VoicePreview::Stop(); // 0.7.73: a voice sample never outlives the menu
            visible = false;
            closing = true;
            RefreshShift(); // 1.1.0
            api->Unfocus(view);
            api->Hide(view);
            closingToken = {visibleGeneration, session, dispatch};
            closeDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            // Hide/Unfocus are asynchronous. Subsequent bounded web timer polls
            // observe completion without blocking or recursively enqueuing tasks.
        }

        void Receive(const char* value)
        {
            // Only copy/validate bounded text in a Prisma callback. All game/API
            // work runs through the already established SKSE task mechanism.
            if (!value || strnlen_s(value, 513) > 512) { return; }
            const auto command = Protocol::Parse(value);
            if (!command) { return; }
            Task([command = *command] {
                // 0.7.126 (review 0.7.125 row 6): page settings are written at most once per poll (every 500 ms), so a
                // batch ("Hide all", the one-time import) is one Settings.json save. Cheap when nothing changed.
                if (command.verb == "poll") { BugReport::FlushPageSettings(); }
                if (closing && command.verb == "poll" &&
                    Protocol::Matches(command, closingToken.generation, closingToken.session)) {
                    AcknowledgeClose(closingToken);
                    return;
                }
                if (!visible || closing || !Protocol::Matches(command, Startup::generation.load(), session) ||
                    visibleGeneration != Startup::generation.load()) { return; }
                if (!api->HasFocus(view) && std::chrono::steady_clock::now() < focusDeadline &&
                    !FrameworkOpen() && GameAvailable()) { return; }
                if (FrameworkOpen() || !GameAvailable() || !api->HasFocus(view)) {
                    Actions::Cancel();
                    Startup::pageSeen.store(false);
                    Startup::refresh.store(false);
                    Close(false);
                    return;
                }
                if (command.verb == "poll") {
                    OpenTiming::Mark("first poll from the page (menu running)", true);
                    Publish();
                    return;
                }
                // 0.7.20: read-only, so it is answered even while an action is queued or running.
                if (command.verb == "spellcosts") {
                    api->InteropCall(view, "npcbSpellCosts", Spells::CostsJson(command.slot).c_str());
                    return;
                }
                // 0.7.73 voice window: rows, preview Play / Stop (no game state changes; answered at any time).
                if (command.verb == "voiceinfo") {
                    api->InteropCall(view, "npcbVoiceInfo", VoicePreview::InfoJson(command.slot).c_str());
                    return;
                }
                if (command.verb == "voiceplay") {
                    api->InteropCall(view, "npcbVoicePlayed", VoicePreview::Play(command.slot, command.text).c_str());
                    return;
                }
                if (command.verb == "voicestop") { VoicePreview::Stop(); return; }
                // 1.1.0-test19: is the sample still sounding? The Stop button goes back to Play sample when it ended.
                if (command.verb == "voicestate") {
                    api->InteropCall(view, "npcbVoiceState", VoicePreview::Playing() ? "1" : "0");
                    return;
                }
                // 0.7.29: class window data, read-only like spell costs.
                if (command.verb == "classinfo") {
                    api->InteropCall(view, "npcbClassInfo", Appearance::ClassInfoJson(command.slot).c_str());
                    return;
                }
                // 0.7.41: the preset list for the Load NPC page / the Save dialog, read-only.
                if (command.verb == "presets") {
                    api->InteropCall(view, "npcbPresets", Presets::ListJson().c_str());
                    return;
                }
                // 0.7.43 Copy NPC page readout, read-only (the source NPC is never changed).
                if (command.verb == "copyinfo") {
                    api->InteropCall(view, "npcbCopyInfo", CopyNpc::InfoJson(command.text).c_str());
                    return;
                }
                // 0.7.37: the notification log page, read-only.
                if (command.verb == "notifications") {
                    api->InteropCall(view, "npcbNotifications", NotificationLog::Json().c_str());
                    return;
                }
                // 0.7.58: race window data, read-only.
                if (command.verb == "raceinfo") {
                    api->InteropCall(view, "npcbRaceInfo", Appearance::RaceInfoJson(command.slot).c_str());
                    return;
                }
                // 0.7.60: Perks & effects tab, read-only (the true live state).
                if (command.verb == "perksinfo") {
                    api->InteropCall(view, "npcbPerksInfo", RequiemPerks::PerksInfoJson(command.slot).c_str());
                    return;
                }
                // 0.7.31: combat style window data, read-only.
                if (command.verb == "styleinfo") {
                    api->InteropCall(view, "npcbStyleInfo", Appearance::CombatStyleInfoJson(command.slot).c_str());
                    return;
                }
                // 0.7.56 Options page: files only (Settings.json, the report folder, Explorer), so answered even while
                // an action is queued or running; the answer goes to npcbOptions, never to the game.
                if (command.verb == "options" || command.verb == "setoption" || command.verb == "openfolder" ||
                    command.verb == "hotkeycapture" || command.verb == "hotkeyclear") {
                    const auto message = command.verb == "setoption" ? BugReport::SetOption(command.text) :
                        command.verb == "openfolder" ? BugReport::OpenFolder(command.text) :
                        command.verb == "hotkeycapture" ? BugReport::StartHotkeyCapture() :
                        command.verb == "hotkeyclear" ? BugReport::ClearHotkey() : std::string{};
                    if (!message.empty()) { NotificationLog::Add(message); }
                    // 0.7.126 (review row 6): a quiet page option (text size, filters, hidden plugins) gets no answer: the
                    // page already shows the change, and a full options answer per plugin made "Hide all" repaint N times.
                    if (command.verb == "setoption" && message.empty()) { return; }
                    if (command.verb == "setoption" && command.text.starts_with("requiemPerks=")) { RequiemPerks::SyncAll("Settings switch"); }
                    api->InteropCall(view, "npcbOptions", BugReport::OptionsJson(message).c_str());
                    return;
                }
                if (command.verb == "bugreport") {
                    const auto opened = session;
                    BugReport::Create([opened](std::string result) {
                        Task([opened, result = std::move(result)] {
                            NotificationLog::Add(result);
                            if (visible && !closing && session == opened) { api->InteropCall(view, "npcbOptions", BugReport::OptionsJson(result).c_str()); }
                        });
                    });
                    api->InteropCall(view, "npcbOptions", BugReport::OptionsJson("Writing the bug report…").c_str());
                    return;
                }
                if (command.verb == "close") { Close(true); return; }
                ++commandCount;
                if (Startup::inFlight.load() || Actions::HasQueued() || Startup::pending.load()) {
                    Say("Actor Builder is busy with another request. Nothing changed.");
                    Publish();
                    return;
                }
                if (command.verb == "refresh") {
                    Startup::pageSeen.store(true);
                    Startup::refresh.store(true);
                    Close(true);
                    return;
                }
                if (command.verb == "enable") {
                    Startup::Queue();
                    if (Startup::pending.load()) { Startup::AnnounceStart("the Actor Builder menu"); } // 0.7.132 (item 98)
                    Close(true);
                    return;
                }
                // 0.7.120 (user 2026-12-04 "Build the button"): Settings > Prepare to uninstall runs after the menu closes.
                if (command.verb == "uninstall") {
                    if (!Actions::Available() || Actions::Selected()) {
                        Say("Actor Builder is busy with another request. Nothing changed.");
                        Publish();
                        return;
                    }
                    Actions::Select(0, 13, "Actor Builder");
                    if (!Actions::Confirm()) {
                        Actions::Cancel();
                        Say("Prepare to uninstall could not be queued. Nothing changed.");
                        Publish();
                        return;
                    }
                    Close(true);
                    return;
                }
                const auto roster = Roster::Read();
                // 0.7.35 group edit: deploy / recall / reset / revive for several NPCs, one after another after the close.
                if (command.verb == "groupaction") {
                    int code = -1;
                    std::vector<int> slots;
                    std::string race; // 0.7.58 group race change: the race key
                    bool noFace = false; // 0.7.101: "+noface", Remove the vampire face
                    if (!roster.available || !Actions::Available() || Actions::Selected() || !Actions::ParseGroup(command.text, code, slots, race, noFace)) {
                        Say("Group action unavailable right now. Nothing queued.");
                        Publish();
                        return;
                    }
                    std::vector<Actions::Request> requests;
                    for (int s : slots) {
                        const auto i = static_cast<std::size_t>(s);
                        if (code == 9 || code == 12 || Protocol::CanMove(roster.states[i], code == 1)) {
                            requests.push_back(Actions::Request{s, code, roster.names[i], 0, race, false, noFace});
                        }
                    }
                    if (requests.empty() || !Actions::QueueGroup(requests)) {
                        Say("None of the selected NPCs can do that right now. Nothing queued.");
                        Publish();
                        return;
                    }
                    Startup::LogBridge(std::format("Group action {} queued for {} NPC(s); runs after the menu closes.", code, requests.size()).c_str());
                    Close(true);
                    return;
                }
                // 0.7.41: deleting a preset only moves its folder (Presets/.deleted); no game change, menu stays open.
                if (command.verb == "deletepreset") {
                    Say(Presets::Delete(command.text));
                    Publish();
                    api->InteropCall(view, "npcbPresets", Presets::ListJson().c_str());
                    return;
                }
                // 0.7.43 Copy NPC capture and Rename preset write preset files only; no game change, menu stays open.
                if (command.verb == "capturenpc" || command.verb == "renamepreset") {
                    if (command.verb == "capturenpc") {
                        Say(CopyNpc::Capture(command.text));
                    } else {
                        const auto bar = command.text.find('|');
                        Say(bar == std::string::npos ? "Rename request was malformed. Nothing renamed." :
                            Presets::Rename(command.text.substr(0, bar), command.text.substr(bar + 1)));
                    }
                    Publish();
                    api->InteropCall(view, "npcbPresets", Presets::ListJson().c_str());
                    return;
                }
                const auto slot = static_cast<std::size_t>(command.slot);
                const bool recall = command.verb == "recall";
                if (!roster.available || !Protocol::CanMove(roster.states[slot], recall) ||
                    !Actions::Available() || Actions::Selected()) {
                    Say((roster.names[slot].empty() ? std::string("This NPC") : roster.names[slot]) + ": not available right now (dead, retired or not ready). Nothing changed.");
                    Publish();
                    return;
                }
                // 0.7.23: personality is one engine call (menu stays open); survival is kept until the menu closes.
                if (command.verb == "personality" || command.verb == "survival") {
                    char field = 0;
                    int value = 0;
                    Say(command.verb == "personality" ?
                        (Behaviour::ParsePersonality(command.text, field, value) ? Behaviour::SetPersonality(command.slot, field, value, roster.behaviours[slot]) : "Behaviour request was malformed. Nothing changed.") :
                        (Behaviour::ParseSurvival(command.text, value) ? Behaviour::SetSurvival(command.slot, value, roster.behaviours[slot]) : "Behaviour request was malformed. Nothing changed."));
                    Publish();
                    return;
                }
                // 0.7.101: the NPC page's Remove the vampire face switch, kept until the menu closes (the head is rebuilt then).
                // 1.0.1-test7 child Actors: "Child can fight" (Follower page), kept in the co-save; applies at once.
                if (command.verb == "childfight") {
                    if ((command.text != "0" && command.text != "1") || !ChildCombat::IsChildSlot(command.slot)) {
                        Say("Only Actor Builder's child Actors have \"Child can fight\". Nothing changed.");
                    } else {
                        ChildCombat::SetCanFight(command.slot, command.text == "1");
                        Say(command.text == "1" ? "Child can fight: on. This child Actor fights instead of fleeing." :
                            "Child can fight: off. This child Actor flees from fights like other children.");
                    }
                    Publish();
                    return;
                }
                if (command.verb == "vampireface") {
                    Say(command.text != "0" && command.text != "1" ? "Vampire face request was malformed. Nothing changed." :
                        Appearance::QueueVampireFace(command.slot, command.text == "1"));
                    Publish();
                    return;
                }
                // 0.7.19: teaching/removing a spell is one engine call on this (main) thread, so the
                // menu stays open and shows the result; no Papyrus and no queued action.
                if (command.verb == "teachspell" || command.verb == "removespell") {
                    std::uint32_t formID = 0;
                    Say(!SpellCatalog::ParseFormID(command.text, formID) ? "Spell request was malformed. Nothing changed." :
                        command.verb == "teachspell" ? Spells::Teach(command.slot, formID) : Spells::Remove(command.slot, formID));
                    Publish();
                    return;
                }
                // 1.1.0-test29 (roadmap 143): Active effects, one spell's or all that run out by themselves.
                if (command.verb == "cleareffect") {
                    std::uint32_t formID = 0;
                    Say(command.text != "all" && !SpellCatalog::ParseFormID(command.text, formID) ? "Effect request was malformed. Nothing removed." :
                        Spells::ClearEffects(command.slot, formID));
                    Publish();
                    return;
                }
                // 0.7.28 (user 2026-11-08): the menu stays open. Voice, combat style and class change at once (the DLL
                // sets them like the controller does); the controller records them when the menu closes.
                if (command.verb == "voice" || command.verb == "combatstyle" || command.verb == "class") {
                    const int kind = command.verb == "voice" ? Pending::kVoice : command.verb == "class" ? Pending::kClass : Pending::kCombatStyle;
                    const bool valid = kind == Pending::kVoice ? Voices::Valid(command.text) :
                        kind == Pending::kClass ? Classes::Valid(command.text) : CombatStyles::Valid(command.text);
                    if (!valid) {
                        Say(kind == Pending::kVoice ? "Choose one of the listed voices." : kind == Pending::kClass ?
                            "Choose one of the listed classes." : "Choose one of the listed combat styles.");
                    } else {
                        const auto applied = kind == Pending::kVoice ? Appearance::ApplyVoiceNow(command.slot, command.text) :
                            kind == Pending::kClass ? Appearance::ApplyClassNow(command.slot, command.text) :
                            Appearance::ApplyCombatStyleNow(command.slot, command.text);
                        if (applied.ok) { Pending::Set(Startup::generation.load(), kind, command.slot, command.text); }
                        Say(applied.message);
                    }
                    Publish();
                    return;
                }
                // 0.7.41: Save NPC waits for the menu to close (0.7.56: no face any more; it still waits so a rename or
                // follower change made in this opening, applied on close first, is in the preset).
                if (command.verb == "savepreset") {
                    const auto who = roster.names[slot].empty() ? std::string("This NPC") : roster.names[slot];
                    if (!Presets::ValidName(command.text)) {
                        Say("Preset name must contain 1–64 UTF-8 bytes, with no control characters or blank-only text. Nothing saved.");
                    } else {
                        Pending::Set(Startup::generation.load(), Pending::kSavePreset, command.slot, command.text);
                        Casing::Remember(command.text);
                        Say(who + " will be saved as preset \"" + command.text + "\" when you close the menu.");
                    }
                    Publish();
                    return;
                }
                // 0.7.41: Load NPC checks the preset and the sex here, then queues like a race change (menu closes).
                if (command.verb == "loadpreset") {
                    const auto sex = Presets::SexOf(command.text);
                    const auto who = roster.names[slot].empty() ? std::string("This NPC") : roster.names[slot];
                    if (sex.empty()) {
                        Say("That preset cannot be read (deleted or damaged?). Nothing loaded.");
                        Publish();
                        return;
                    }
                    if ((sex == "Female") != Appearance::IsFemale(command.slot)) {
                        Say(who + " is " + (Appearance::IsFemale(command.slot) ? "female" : "male") + " and that preset is " + (sex == "Female" ? "female" : "male") + ": presets only load onto an NPC of the same sex. Nothing loaded.");
                        Publish();
                        return;
                    }
                }
                // 0.7.28: rename and Follower & relationship stay on the controller and run when the menu closes.
                if (command.verb == "rename" || command.verb == "social") {
                    const auto token = Startup::generation.load();
                    const auto who = roster.names[slot].empty() ? std::string("This NPC") : roster.names[slot];
                    if (command.verb == "rename") {
                        if (!Actions::ValidName(command.text)) {
                            Say("Name must contain 1–64 UTF-8 bytes, with no control characters or blank-only text.");
                        } else if (command.text == roster.names[slot]) {
                            Pending::Clear(token, Pending::kRename, command.slot);
                            Say(who + " keeps that name; no rename pending.");
                        } else {
                            Pending::Set(token, Pending::kRename, command.slot, command.text);
                            Casing::Remember(command.text); // 0.7.57: the spelling the player typed
                            Say(who + " will be renamed " + command.text + " when you close the menu.");
                        }
                    } else {
                        bool follower = false, marriage = false;
                        int rank = 0;
                        if (!Actions::ParseSocial(command.text, follower, marriage, rank)) {
                            Say("Follower request was malformed. Nothing changed.");
                        } else if (roster.socials[slot].rfind(command.text, 0) == 0 && roster.socials[slot].size() == command.text.size() + 4) {
                            Pending::Clear(token, Pending::kSocial, command.slot);
                            Say(who + ": follower & relationship unchanged; nothing pending.");
                        } else {
                            Pending::Set(token, Pending::kSocial, command.slot, command.text);
                            Say(who + ": follower & relationship change saved; it applies when you close the menu.");
                        }
                    }
                    Publish();
                    return;
                }
                Actions::Select(command.slot, command.verb == "resetclothes" ? 14 : command.verb == "follower" ? 12 : command.verb == "loadpreset" ? 10 : command.verb == "revive" ? 9 : command.verb == "class" ? 8 : command.verb == "combatstyle" ? 7 : command.verb == "social" ? 6 : command.verb == "voice" ? 5 : command.verb == "reset" ? 4 : command.verb == "race" ? 3 : command.verb == "rename" ? 2 : recall ? 1 : 0, roster.names[slot]);
                if (!Actions::Confirm(command.text)) {
                    Actions::Cancel();
                    Say(command.verb == "follower" ? "Follower command was malformed. Nothing queued." :
                        command.verb == "loadpreset" ? "Preset request was malformed. Nothing loaded." :
                        command.verb == "revive" ? "Revive request was malformed. Nothing queued." :
                        command.verb == "resetclothes" ? "Reset Clothes request was malformed. Nothing queued." :
                        command.verb == "class" ? "Choose one of the listed classes." :
                        command.verb == "combatstyle" ? "Choose one of the listed combat styles." :
                        command.verb == "social" ? "Follower request was malformed. Nothing queued." :
                        command.verb == "voice" ? "Choose one of the listed voices." :
                        command.verb == "race" ? "Choose one of the twenty supported races." :
                        command.verb == "reset" ? "Reset request was malformed. Nothing queued." :
                        "Name must contain 1–64 UTF-8 bytes, with no control characters or blank-only text.");
                    Publish();
                    return;
                }
                Close(true);
            });
        }

        void Open()
        {
            if (!Available() || visible || closing || FrameworkOpen() || !GameAvailable() ||
                Actions::HasQueued() || Startup::pending.load()) {
                Startup::LogBridge("Prisma handoff declined: view/framework/player/request not ready.");
                return;
            }
            // Match the established bridge: a verified live player is sufficient
            // even if SKSE did not deliver a load-game notification.
            Startup::gameLoaded.store(true);
            if (api->HasAnyActiveFocus()) {
                Startup::LogBridge("Prisma open declined: another Prisma view owns focus.");
                return;
            }
            ++session;
            visibleGeneration = Startup::generation.load();
            visible = true;
            ownsMenu.store(true);
            RefreshShift(); // 1.1.0
            focusDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
            notice.clear();
            crashNotice = BugReport::TakeCrashNotice();
            if (!crashNotice.empty()) { NotificationLog::Add(crashNotice); }
            qsoTheme = BugReport::QsoThemeJson();
            Startup::LogBridge(("Menu colours at opening: QSNO preset " + qsoTheme).c_str());
            Startup::pageSeen.store(true);
            Startup::refresh.store(true);
            OpenTiming::Mark("opening the view");
            FollowerRouter::MenuOpened(); // 0.7.91: one follower check (orphan sweep)
            api->Show(view);
            if (!api->Focus(view, true, false)) {
                visible = false;
                ownsMenu.store(false);
                api->Hide(view);
                return;
            }
            OpenTiming::Mark("view shown and focus requested");
            Publish();
            // 0.7.19: the spell tome catalog (built once at data load) goes over once per opening.
            const auto catalogStart = OpenTiming::Clock::now();
            const auto catalog = Spells::CatalogJson();
            api->InteropCall(view, "npcbSpellCatalog", catalog.c_str());
            OpenTiming::Mark(std::format("spell catalog sent ({} bytes, {} ms)", catalog.size(), OpenTiming::ElapsedMs(catalogStart)));
            // 1.1.0-test27: the NPC spells and Powers lists, the same way.
            const auto npcStart = OpenTiming::Clock::now();
            const auto& npcCatalog = Spells::NpcCatalogJson();
            api->InteropCall(view, "npcbNpcCatalog", npcCatalog.c_str());
            OpenTiming::Mark(std::format("NPC spells and powers sent ({} bytes, {} ms)", npcCatalog.size(), OpenTiming::ElapsedMs(npcStart)));
            // 0.7.68: labels of the load order's other classes / combat styles / voices (Options -> Show all ...).
            const auto extras = Extras::MenuJson();
            api->InteropCall(view, "npcbExtras", extras.c_str());
            OpenTiming::Mark(std::format("extra classes, styles and voices sent ({} bytes)", extras.size()));
            Startup::LogBridge("Prisma handoff opened view; waiting for asynchronous focus.");
        }

        void DomReady(PrismaView)
        {
            // DOM callback may run under framework locks: defer all API calls.
            Task([] { ready.store(true); });
        }

        void HotkeyOpen();
        // 0.7.63: Ctrl/Shift/Alt held right now (left or right), as Windows sees the keyboard. 0.7.64 (user 2026-11-14:
        // Shift combos failed with a number-pad key): with Num Lock on, Windows reports Shift as released while a
        // number-pad key is pressed, so Shift is also taken from the game's own key events (left/right Shift down/up).
        // Only Shift: a missed key-up (Alt+Tab) would otherwise leave Ctrl/Alt stuck.
        std::atomic<int> shiftEvents{0}; // bit 1 left, bit 2 right
        int HeldModifiers()
        {
            auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
            const bool shift = down(VK_SHIFT) || shiftEvents.load() != 0;
            return (down(VK_CONTROL) ? Hotkey::kCtrl : 0) | (shift ? Hotkey::kShift : 0) | (down(VK_MENU) ? Hotkey::kAlt : 0);
        }
        void TrackShift(const RE::ButtonEvent* key)
        {
            const auto code = key->GetIDCode();
            const int bit = code == 0x2A ? 1 : code == 0x36 ? 2 : 0;
            if (!bit) { return; }
            if (key->IsPressed()) { shiftEvents.fetch_or(bit); } else { shiftEvents.fetch_and(~bit); }
        }
        // 1.1.0 (review finding 8): a Shift release the game never saw (Alt+Tab, the menu opening or closing) left Shift
        // "held", so a plain key counted as Shift + key. At those moments the note is set to what Windows sees now; the
        // events go on from there, so Shift with a number-pad key still works.
        void RefreshShift()
        {
            auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
            shiftEvents.store((down(VK_LSHIFT) ? 1 : 0) | (down(VK_RSHIFT) ? 2 : 0));
        }
        // Every input frame: the game window lost or got the focus, or no frame ran for a second (the game stops while
        // it is in the background).
        void WatchFocus()
        {
            static bool hadFocus = true;
            static auto last = std::chrono::steady_clock::now();
            DWORD process = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &process);
            const bool focus = process == GetCurrentProcessId();
            const auto now = std::chrono::steady_clock::now();
            if (focus != hadFocus || now - last > std::chrono::seconds(1)) { RefreshShift(); }
            hadFocus = focus;
            last = now;
        }
        class EscapeInput final : public RE::BSTEventSink<RE::InputEvent*>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* events,
                RE::BSTEventSource<RE::InputEvent*>*) override
            {
                if (!events) { return RE::BSEventNotifyControl::kContinue; }
                // 0.7.63 hotkey: capture for the Options page (menu open), or open the menu (menu closed). Observes only.
                for (auto* event = *events; event; event = event->next) {
                    const auto* key = event->AsButtonEvent();
                    if (!key || key->GetDevice() != RE::INPUT_DEVICE::kKeyboard) { continue; }
                    TrackShift(key);
                    if (!key->IsDown()) { continue; }
                    const auto code = key->GetIDCode();
                    if (Hotkey::ModifierOf(code)) { continue; }
                    if (Settings::hotkeyCapture.load() && ownsMenu.load()) {
                        const auto modifiers = HeldModifiers();
                        Task([code, modifiers] {
                            const auto message = code == 1 ? (Settings::hotkeyCapture.store(false), std::string("Hotkey unchanged.")) :
                                BugReport::SetHotkey(code, modifiers);
                            NotificationLog::Add(message);
                            if (api && view && visible) { api->InteropCall(view, "npcbOptions", BugReport::OptionsJson(message).c_str()); }
                        });
                        return RE::BSEventNotifyControl::kContinue;
                    }
                    const int wanted = Settings::hotkey.load();
                    if (!ownsMenu.load() && wanted && static_cast<int>(code) == wanted) {
                        const int held = HeldModifiers(), want = Settings::hotkeyModifiers.load();
                        if (held == want) { Task([] { HotkeyOpen(); }); }
                        else {
                            Startup::LogBridge(std::format("Hotkey key pressed as {} (the hotkey is {}): not opening.",
                                Hotkey::Text(code, held), Hotkey::Text(code, want)).c_str());
                        }
                    }
                    else if (ownsMenu.load() && wanted && static_cast<int>(code) == wanted && HeldModifiers() == Settings::hotkeyModifiers.load()) {
                        // 0.7.125 Stage L (gap list A9, style guide 3.6): the open key pressed again closes the menu. The page
                        // decides (npcbHotkey): it ignores the key while a text box has focus or a key is being picked.
                        Task([] {
                            if (visible && !closing && api->HasFocus(view)) { api->InteropCall(view, "npcbHotkey", ""); }
                        });
                    }
                }
                if (!ownsMenu.load()) { return RE::BSEventNotifyControl::kContinue; }
                for (auto* event = *events; event; event = event->next) {
                    const auto* button = event->AsButtonEvent();
                    if (button && button->GetDevice() == RE::INPUT_DEVICE::kKeyboard &&
                        button->GetIDCode() == 1 && button->IsDown() && !Settings::hotkeyCapture.load()) {
                        Task([] {
                            if (visible && !closing && api->HasFocus(view)) {
                                api->InteropCall(view, "npcbEscape", "");
                            }
                        });
                    }
                }
                // Observe Escape only for our focused view; don't consume other
                // mods' input or register/reassign a configurable global hotkey.
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        EscapeInput escapeInput;

        // ---- 0.7.78 (user 2026-11-22, Part 1 B: Q for "previous NPC" also opened Wheeler's wheel behind the menu). While
        // Actor Builder's menu is open, keyboard presses are kept from the game and from other mods. The page itself
        // still gets every key: PrismaUI hands it typing through its window hook, not through the game's input events.
        // Same method as the user's Quest Search Overlay (tested in full LoreRim): wrap the call where
        // BSInputDeviceManager hands each frame's input events to every listener (RELOCATION_ID(67315, 68617) + 0x7B,
        // the call Wheeler, SKSE Menu Framework and others hook). 1.0.2-test13: installed at kInputLoaded (see
        // InstallInputHook); Wheeler and SKSE Menu Framework hook at plugin load, so this still wraps theirs and runs
        // first. Actor Builder's own key handling (Esc, the Options hotkey box, Shift) reads the whole list before the
        // keyboard events are taken out; mouse and controller events pass (PrismaUI's cursor uses the mouse events). ----
        std::atomic<std::uint32_t> keysKept{0};
        std::atomic<bool> firstKeptLogged{false};

        // 0.7.79 (user 2026-11-22): the SKSE Menu Framework page's "Set hotkey". While that page waits, the first key
        // pressed (with the Ctrl / Shift / Alt held then) becomes the hotkey, Esc cancels. That key press is taken out of
        // the list, so SKSE Menu Framework neither types it nor closes on Esc. This hook runs before SKSE Menu
        // Framework's own (which hands the game an empty list while its window is open).
        void FrameworkCapture(RE::InputEvent** events)
        {
            RE::InputEvent* previous = nullptr;
            for (auto* event = *events; event;) {
                auto* const next = event->next;
                const auto* key = event->AsButtonEvent();
                bool taken = false;
                if (key && key->GetDevice() == RE::INPUT_DEVICE::kKeyboard) {
                    TrackShift(key);
                    const auto code = key->GetIDCode();
                    const auto step = Hotkey::CaptureStep(code);
                    if (key->IsDown() && step != Hotkey::Capture::Ignore && Settings::frameworkCapture.exchange(false)) {
                        const auto message = step == Hotkey::Capture::Cancel ? BugReport::CancelFrameworkCapture() : BugReport::SetHotkey(code, HeldModifiers());
                        BugReport::SetFrameworkMessage(message);
                        NotificationLog::Add(message);
                        Startup::LogBridge(("SKSE Menu Framework page: " + message).c_str());
                        taken = true;
                    }
                }
                if (taken) { if (previous) { previous->next = next; } else { *events = next; } }
                else { previous = event; }
                event = next;
            }
        }

        // 1.0.2-test13 (shared input rule R2): from kInputLoaded until the end of Actor Builder's kDataLoaded work the
        // hook hands every event on untouched; OpenInputGate() opens it.
        SolCitrinInput::Gate inputGate;

        struct DispatchInputEvent
        {
            static void thunk(RE::BSTEventSource<RE::InputEvent*>* dispatcher, RE::InputEvent** events)
            {
                if (!inputGate.IsOpen()) { func(dispatcher, events); return; }
                if (Settings::frameworkCapture.load() && !Startup::PageOnScreen()) {
                    // 1.1.0 (review finding 2): the page is gone (another mod's page, the Open button): stop waiting, so
                    // the next key typed somewhere else never becomes the hotkey.
                    Settings::frameworkCapture.store(false);
                    Startup::LogBridge("SKSE Menu Framework page: no longer on screen, so it stopped waiting for a hotkey. Hotkey unchanged.");
                }
                WatchFocus();
                if (events && *events && Settings::frameworkCapture.load()) { FrameworkCapture(events); }
                if (events && *events && ownsMenu.load()) {
                    escapeInput.ProcessEvent(events, nullptr); // our own handling sees every key first
                    RE::InputEvent* previous = nullptr;
                    for (auto* event = *events; event;) {
                        auto* const next = event->next;
                        const auto type = event->GetEventType();
                        const bool keyboard = type == RE::INPUT_EVENT_TYPE::kChar ||
                            (type == RE::INPUT_EVENT_TYPE::kButton && event->GetDevice() == RE::INPUT_DEVICE::kKeyboard);
                        if (keyboard) {
                            if (previous) { previous->next = next; } else { *events = next; }
                            keysKept.fetch_add(1);
                        } else {
                            previous = event;
                        }
                        event = next;
                    }
                    if (keysKept.load() && !firstKeptLogged.exchange(true)) {
                        Startup::LogBridge("Input: keys pressed while the menu is open are kept from the game and other mods (the menu page still gets them).");
                    }
                }
                func(dispatcher, events);
            }
            static inline REL::Relocation<decltype(thunk)> func;
        };
    }

    void InstallInputHook()
    {
        REL::Relocation<std::uintptr_t> target{ RELOCATION_ID(67315, 68617), REL::Relocate(0x7B, 0x7B) };
        const auto opcode = *reinterpret_cast<const std::uint8_t*>(target.address());
        if (opcode != 0xE8) {
            Startup::LogBridge(std::format("Input: dispatch site SkyrimSE+{:X} holds {:02X}, not a call; keys pressed in the menu still reach other mods.",
                target.address() - REL::Module::get().base(), opcode).c_str());
            return;
        }
        // 1.0.1-test12 (item 119, vanilla test launch crash 2026-12-10, EXCEPTION_BREAKPOINT near this site) wrote this hook at
        // kDataLoaded with its own atomic store. 1.0.2-test13 (item 120, shared input rules R1, R2, R5; same as public
        // 1.0.1): written at kInputLoaded, before the main menu and before input runs, with the shared
        // SolCitrinInput::WriteCall5 (previous target stored first, then one atomic store). "Hook last to run first"
        // (0.7.78) was never needed: Wheeler and SKSE Menu Framework hook at plugin load, so a hook written at
        // kInputLoaded still wraps theirs and runs first (Q with the menu open does not reach Wheeler). Until
        // OpenInputGate() the thunk only hands events on.
        const auto site = target.address();
        std::uintptr_t previous = 0;
        const char* how = "";
        const bool ok = SolCitrinInput::WriteCall5(site, reinterpret_cast<const void*>(&DispatchInputEvent::thunk),
            SKSE::GetTrampoline().allocate(14), [&previous](std::uintptr_t prev) { previous = prev; DispatchInputEvent::func = prev; }, &how);
        if (!ok) {
            Startup::LogBridge(std::format("Input: dispatch hook NOT installed ({}); keys pressed in the menu still reach other mods.", how).c_str());
            return;
        }
        Startup::LogBridge(std::format("Input: dispatch hook installed at SkyrimSE+{:X} ({}) at kInputLoaded; previous target SkyrimSE+{:X} "
            "(another value than the game's own means another mod hooked it earlier; Actor Builder runs before it).",
            site - REL::Module::get().base(), how, previous - REL::Module::get().base()).c_str());
    }

    void OpenInputGate()
    {
        inputGate.Open();
        Startup::LogBridge("Input: Actor Builder finished loading; the input hook now acts (until now it passed every key on untouched).");
    }

    bool Available() noexcept { return ready.load(); }
    bool Active() noexcept { return ownsMenu.load(); }
    const char* Problem() noexcept { return problem.load(); }

    void InspectionComplete(unsigned long long token)
    {
        Task([token] {
            if (!inspecting.load() || token != Startup::generation.load() || token != inspectionGeneration) { return; }
            inspecting.store(false);
            OpenTiming::Mark("status and roster answered");
            // 0.7.51: the read-only head diagnostics (about 200 log lines, 0.23 s) once per game load, not on every opening.
            // 1.0.0: development detail, written only while Settings -> Logging -> "Detailed log" is on.
            static std::uint64_t headsLogged = 0;
            if (headsLogged != token && Settings::detailedLog.load()) {
                headsLogged = token;
                Diagnostics::InspectHeads(token);
                OpenTiming::Mark("head diagnostics written to the log (once per game load)");
            }
            Startup::pageSeen.store(false);
            Startup::refresh.store(false);
            // 0.7.84 (A1): a save that is not set up yet sets itself up when this menu closes (no Enable button).
            if (!Actions::HasQueued() && Startup::QueueOnOpen(false)) {
                // 0.7.132 (item 98): the menu does not open while a set-up is queued (Open declines), so the set-up used to
                // wait silently for the next close of the SKSE page. It starts now, with on-screen messages.
                Startup::LogBridge("Menu requested on a save that is not set up: Actor Builder sets itself up now (A1, 0.7.132).");
                Startup::BeginSetup("the Actor Builder hotkey");
                return;
            }
            Open();
        });
    }

    void Initialize()
    {
        Task([] {
            if (api) { return; }
            api = PRISMA_UI_API::RequestPluginAPI<PRISMA_UI_API::IVPrismaUI1>();
            if (api) { view = api->CreateView("NPCBuilder/index.html", DomReady); }
            if (!api || !view) {
                // 1.1.0-test33: the hotkey used to do nothing at all here (its listener was only added below). It is added
                // now, so the key can say what is missing; HotkeyOpen stops at Problem() and never touches api or view.
                api = nullptr;
                view = 0;
                problem.store(GetModuleHandleW(L"PrismaUI.dll") ?
                    "Actor Builder's menu can't open: Prisma UI did not answer. Update or reinstall Prisma UI, then restart the game." :
                    "Actor Builder's menu needs Prisma UI, which is missing. Install Prisma UI, then restart the game.");
                Startup::LogBridge(problem.load());
                if (auto* input = RE::BSInputDeviceManager::GetSingleton()) { input->AddEventSink(&escapeInput); }
                return;
            }
            api->Hide(view);
            api->RegisterJSListener(view, "npcbCommand", Receive);
            if (auto* input = RE::BSInputDeviceManager::GetSingleton()) { input->AddEventSink(&escapeInput); }
            Startup::LogBridge("PrismaUI view requested using pinned 1.4.1 V1 API; no new hotkeys.");
        });
    }

    bool RequestOpen()
    {
        if (!Available() || inspecting.load() || Startup::inFlight.load() || Startup::pending.load() ||
            Actions::HasQueued() || Actions::Selected() || handedOff.exchange(true)) { return false; }
        // Official framework window flag: do not synthesize keystrokes or change binds.
        if (auto* main = SKSEMenuFramework::GetMainWindow()) {
            main->IsOpen.store(false);
            Settings::frameworkCapture.store(false); // 1.1.0 (review finding 2)
            Startup::LogBridge("Prisma handoff requested: framework flag closed; awaiting after-render.");
            OpenTiming::Start("menu requested (hotkey)");
            return true;
        }
        handedOff.store(false);
        return false;
    }

    namespace
    {
        // 0.7.63: the hotkey opens the menu the way the framework button does, without the framework window: the same
        // read-only inspection, then Open(). Quietly ignored while the player cannot act (a menu with a cursor, a
        // paused game, another mod taking typed text, another PrismaUI view with focus); reasons go to the log only.
        void HotkeyOpen()
        {
            if (visible || closing || ownsMenu.load()) { return; }
            std::string why;
            bool tell = false;
            auto* ui = RE::UI::GetSingleton();
            auto* controls = RE::ControlMap::GetSingleton();
            // 0.7.67: textEntryCount is only at the right offset with the AE layout (SKYRIM_SUPPORT_AE, CMakeLists).
            static_assert(sizeof(RE::ControlMap) == 0x130, "build must define SKYRIM_SUPPORT_AE (AE ControlMap layout)");
            static_assert(offsetof(RE::ControlMap, textEntryCount) == 0x128, "AE textEntryCount offset");
            if (const char* missing = Problem()) { // 1.1.0-test33
                const bool say = GameAvailable() && ui && !ui->GameIsPaused() && !(controls && controls->textEntryCount > 0);
                Startup::LogBridge((std::string("Hotkey pressed, no menu: ") + missing + (say ? "" : " (not shown: no game loaded, paused or typing)")).c_str());
                if (say) { RE::SendHUDMessage::ShowHUDMessage(missing); }
                return;
            }
            if (!api || !view || !Available()) { why = "the menu page is not ready yet"; tell = true; }
            else if (!GameAvailable()) { why = "no game loaded"; }
            else if (!ui || ui->GameIsPaused()) { why = "the game is paused or a menu is open"; }
            else if (controls && controls->textEntryCount > 0) { why = "another mod or menu is taking typed text"; }
            else if (FrameworkOpen()) { why = "SKSE Menu Framework's window is open"; }
            else if (api->HasAnyActiveFocus()) { why = "another PrismaUI view has focus"; }
            else if (inspecting.load() || handedOff.load() || Startup::inFlight.load() || Startup::pending.load() ||
                Actions::HasQueued() || Actions::Selected()) { why = "Actor Builder is still busy with the last change"; tell = true; }
            if (why.empty()) {
                for (auto& item : ui->menuMap) {
                    const auto& name = item.first;
                    auto* menu = item.second.menu.get();
                    if (!menu || !ui->IsMenuOpen(name.c_str())) { continue; }
                    if (menu->menuFlags.any(RE::UI_MENU_FLAGS::kUsesCursor, RE::UI_MENU_FLAGS::kPausesGame, RE::UI_MENU_FLAGS::kModal)) {
                        why = std::string("a menu is open (") + name.c_str() + ")";
                        break;
                    }
                }
            }
            if (!why.empty()) {
                Startup::LogBridge(("Hotkey ignored: " + why + ".").c_str());
                if (tell) { RE::SendHUDMessage::ShowHUDMessage(("Actor Builder: " + why + ".").c_str()); }
                return;
            }
            Startup::LogBridge("Hotkey pressed: opening the menu (no framework window).");
            OpenTiming::Start("menu requested (hotkey)");
            Startup::pageSeen.store(false);
            inspecting.store(true);
            inspectionGeneration = Startup::generation.load();
            Startup::Inspect();
        }
    }

    bool FrameworkEvent(int event)
    {
        if (TakeHandoff(handedOff, event)) {
            // No confirmed operation can be carried into another interface.
            Startup::LogBridge("Prisma handoff consumed once after framework close/render.");
            OpenTiming::Mark("framework window closed");
            // Read-only inspection completes before Focus pauses the Papyrus VM.
            // This recovers saved readiness and names without running Initialize.
            Startup::pageSeen.store(false);
            Task([] {
                if (!GameAvailable() || FrameworkOpen() || Startup::inFlight.load()) { return; }
                inspecting.store(true);
                inspectionGeneration = Startup::generation.load();
                Startup::Inspect();
            });
            return true;
        }
        // Event callbacks only schedule work; inspect local view state on task thread.
        if (event == 1) {
            Task([] { if (visible) {
                Actions::Cancel();
                Startup::pageSeen.store(false);
                Startup::refresh.store(false);
                Close(false);
            } });
        }
        return ownsMenu.load();
    }

    void Reset()
    {
        handedOff.store(false);
        inspecting.store(false);
        Task([] {
            ++session;
            visible = false;
            closing = false;
            ownsMenu.store(false);
            notice.clear();
            Behaviour::Discard();
            if (api && view) { api->Unfocus(view); api->Hide(view); }
        });
    }

}