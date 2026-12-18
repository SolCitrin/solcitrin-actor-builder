#include "Plugin.cpp"
#include "RosterState.h"
#include "ActionState.h"
#include "BugReportGame.h"

#include <iostream>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace
{
    int checks = 0;
    int registrations = 0;
    int separators = 0;
    std::vector<std::string> labels; // 0.7.79: every button the page drew
    bool enablePressed = false;
    bool enableVisible = false;
    bool acceptListener = true;
    std::string path;
    std::vector<std::string> text;
    NPCB::Menu::Render render = nullptr;
    SKSEMessagingInterface::EventCallback listener = nullptr;
    int dispatches = 0;
    bool lastInitialize = false;
    void DispatchRequest(bool initialize)
    {
        ++dispatches;
        lastInitialize = initialize;
    }

    void Check(bool condition, const char* description)
    {
        ++checks;
        if (!condition) {
            throw std::runtime_error(description);
        }
    }
    void RegisterPage(const char* name, NPCB::Menu::Render callback)
    {
        ++registrations;
        path = name;
        render = callback;
    }
    void Text(const char* value, const char*) { text.emplace_back(value); }
    void Separator() { ++separators; }
    bool Button(const char* label, ImGuiMCP::ImVec2 size)
    {
        labels.emplace_back(label);
        Check(size.x == 0.0F && size.y == 0.0F, "Automatic button size");
        if (std::string(label) == "Enable Actor Builder") {
            enableVisible = true;
            const auto result = enablePressed;
            enablePressed = false;
            return result;
        }
        return false;
    }
    bool RegisterListener(PluginHandle, const char* sender, SKSEMessagingInterface::EventCallback callback)
    {
        Check(std::string(sender) == "SKSE", "Listen only to SKSE lifecycle");
        listener = callback;
        return acceptListener;
    }
    SKSEMessagingInterface messaging{SKSEMessagingInterface::kInterfaceVersion, RegisterListener};
    void* QueryInterface(UInt32 id) { return id == kInterface_Messaging ? &messaging : nullptr; }
    PluginHandle Handle() { return 7; }
    FARPROC EmptyResolver(HMODULE, const char*) { return nullptr; }
}

int main(int argc, char** argv)
{
    try {
        PluginInfo info{};
        SKSEInterface skse{};
        skse.runtimeVersion = runtime1170;
        skse.QueryInterface = QueryInterface;
        skse.GetPluginHandle = Handle;
        Check(!SKSEPlugin_Query(nullptr, &info), "Null query rejected");
        Check(!SKSEPlugin_Load(nullptr), "Null load rejected");
        Check(SKSEPlugin_Query(&skse, &info), "Supported runtime accepted");
        Check(std::string(info.name) == "NPCBMenu", "Plugin named");
        skse.isEditor = 1;
        Check(!SKSEPlugin_Query(&skse, &info), "Editor rejected");
        Check(!SKSEPlugin_Load(&skse), "Editor load rejected");
        skse.isEditor = 0;
        skse.runtimeVersion = 0;
        Check(!SKSEPlugin_Load(&skse), "Other runtime rejected");
        // 0.7.113: 1.6.629 and later (1.6.1170, 1.7.104) accepted; SE 1.5.97 and VR 1.4.15 refused.
        skse.runtimeVersion = 0x01070680;
        Check(SKSEPlugin_Query(&skse, &info), "Skyrim 1.7.104 accepted");
        skse.runtimeVersion = 0x01062750;
        Check(SKSEPlugin_Query(&skse, &info), "Skyrim 1.6.629 accepted");
        skse.runtimeVersion = 0x01050610;
        Check(!SKSEPlugin_Query(&skse, &info), "Skyrim SE 1.5.97 refused");
        Check(!SKSEPlugin_Load(&skse), "Skyrim SE 1.5.97 load refused");
        skse.runtimeVersion = 0x010400F0;
        Check(!SKSEPlugin_Query(&skse, &info), "Skyrim VR 1.4.15 refused");
        skse.runtimeVersion = runtime1170;
        acceptListener = false;
        Check(!SKSEPlugin_Load(&skse), "Listener failure rejected");
        acceptListener = true;
        Check(SKSEPlugin_Load(&skse), "SKSE lifecycle listener installed");
        listener(nullptr);
        SKSEMessagingInterface::Message message{};
        message.type = SKSEMessagingInterface::kMessage_PostPostLoad;
        listener(&message); // No framework present: harmless and remains retryable.
        Check(!NPCB::Framework::Available(nullptr, EmptyResolver), "Missing module safe");
        Check(!NPCB::Framework::Available(reinterpret_cast<HMODULE>(1), EmptyResolver), "Missing exports safe");
        Check(!NPCB::Menu::Register({}), "Incomplete API rejected");
        NPCB::Menu::RenderOverview();
        Check(text.empty(), "Unregistered render does nothing");
        const NPCB::Menu::API api{RegisterPage, Text, Button, Separator};
        Check(api.Complete(), "Test API complete");
        Check(NPCB::Menu::Register(api), "Page registers");
        Check(path == "SolCitrin Actor Builder/Overview", "Section/page path");
        Check(render != nullptr, "Render callback provided");
        Check(NPCB::Menu::Register(api) && registrations == 1, "Idempotent registration");
        render();
        // 0.7.79 emergency page (docs/DESIGN-SKSE-PAGE.md): the real build first, no test button, no old roster.
        Check(!text.empty() && text[0] == std::string("Actor Builder ") + NPCB::BugReport::menuBuild, "Page starts with the real build");
        Check(std::none_of(text.begin(), text.end(), [](const std::string& t) { return t.find("Test clicks") != std::string::npos || t.find("0.7.4-appearance") != std::string::npos || t == "Character roster"; }),
            "No test counter, old build line or roster");
        Check(std::none_of(labels.begin(), labels.end(), [](const std::string& l) { return l == "Test button" || l.starts_with("Rename##") || l.starts_with("Deploy##") || l.starts_with("Recall##") || l == "Confirm action" || l == "Open PrismaUI menu"; }),
            "No test button and no Rename / Deploy / Recall / Confirm controls");
        render();
        render();
        Check(separators == 3, "Page rendered each time");
        message.type = SKSEMessagingInterface::kMessage_PostLoadGame;
        listener(&message);
        render();
        message.type = SKSEMessagingInterface::kMessage_NewGame;
        listener(&message);
        Check(separators == 4, "Page renders after a load and a new game");
        Check(SKSEPlugin_Version.compatibleVersions[0] == 0, "Version metadata names no single runtime (0.7.113)");
        Check(SKSEPlugin_Version.versionIndependenceEx == SKSEPluginVersionData::kVersionIndependentEx_AddressLibraryV5,
            "Version metadata: Address Library format 5 (Skyrim 1.7)");
        Check(SKSEPlugin_Version.versionIndependence == (SKSEPluginVersionData::kVersionIndependent_AddressLibraryPostAE |
            SKSEPluginVersionData::kVersionIndependent_StructsPost629), "Version metadata: post-AE Address Library, post-629 structs");
        Check(argc == 2, "Built plugin path supplied");
        // SKSE can inspect version metadata before normal DLL initialization.
        const auto image = LoadLibraryExA(argv[1], nullptr, DONT_RESOLVE_DLL_REFERENCES);
        Check(image != nullptr, "Plugin image maps without running initializers");
        const auto* metadata = reinterpret_cast<const SKSEPluginVersionData*>(
            GetProcAddress(image, "SKSEPlugin_Version"));
        Check(metadata && metadata->dataVersion == 1, "Metadata exists before initializers");
        Check(metadata->compatibleVersions[0] == 0 && metadata->versionIndependenceEx == SKSEPluginVersionData::kVersionIndependentEx_AddressLibraryV5,
            "Image runtime metadata correct");
        Check(std::string(metadata->name) == "NPCBMenu", "Image plugin name correct");
        FreeLibrary(image);
        using namespace NPCB::Startup;
        Reset(true);
        Check(CanEnable(), "Unknown state must not hide activation in paused menu");
        enableVisible = false;
        text.clear();
        render();
        // 0.7.84 (A1): no Enable button; opening the page queues the same request.
        Check(!enableVisible && pending.load(), "Opening the page queues setup while status unknown, without an Enable button");
        Check(std::find(text.begin(), text.end(), std::string("Actor Builder sets itself up when you close this page (in normal gameplay).")) != text.end(),
            "Page says Actor Builder sets itself up on close");
        render();
        Check(pending.load() && status.load() == Status::Queued, "Rendering again keeps one queued request");
        HandleFrameworkEvent(3, DispatchRequest);
        Check(dispatches == 0, "No VM dispatch while rendering");
        HandleFrameworkEvent(2, DispatchRequest);
        Check(dispatches == 1 && lastInitialize, "Unknown activation dispatches only on close");
        HandleFrameworkEvent(2, DispatchRequest);
        Check(dispatches == 1, "Close does not repeat initialization");
        Reset(true);
        pageSeen.store(true);
        HandleFrameworkEvent(3, DispatchRequest);
        Check(dispatches == 1, "Read-only request also waits for close");
        HandleFrameworkEvent(2, DispatchRequest);
        Check(dispatches == 2 && !lastInitialize, "Read-only check after close");
        Reset(false);
        pageSeen.store(true);
        HandleFrameworkEvent(2, DispatchRequest);
        Check(dispatches == 3 && CanEnable(), "Missing lifecycle hint does not suppress explicit request; live task validates player");
        enableVisible = false;
        render();
        Check(!enableVisible && pending.load(), "Opening the page queues setup when lifecycle notification absent");
        HandleFrameworkEvent(2, DispatchRequest);
        Check(dispatches == 4 && lastInitialize, "Initialization reaches guarded task without lifecycle hint");
        // 0.7.132 (item 98): the SKSE page closes itself only on a save read as not set up, once per load.
        Reset(true);
        Check(!ShouldCloseForSetup(), "Nothing queued: page stays open");
        Check(QueueOnOpen(true), "Page queues setup");
        Check(!ShouldCloseForSetup(), "Not read as not-set-up yet: page stays open (old behaviour)");
        nativeFresh.store(0);
        Check(!ShouldCloseForSetup(), "Set up before / unknown: page stays open");
        nativeFresh.store(1);
        Check(ShouldCloseForSetup(), "Not set up and queued: page closes itself");
        autoClosed.store(generation.load());
        Check(!ShouldCloseForSetup(), "Closed itself once this load: never again (declined set-up cannot loop)");
        Reset(true);
        Check(nativeFresh.load() == -1 && !closeForSetup.load() && !announce.load(), "Load resets the 0.7.132 flags");
        Check(QueueOnOpen(true), "Next load queues again");
        nativeFresh.store(1);
        Check(ShouldCloseForSetup(), "Next load: closes itself again");
        closeForSetup.store(true);
        Check(!ShouldCloseForSetup(), "Already closing: not twice");
        Check(std::string(SetupResultMessage(2)).find("is ready") != std::string::npos &&
            std::string(SetupResultMessage(5)).find("could not set up now") != std::string::npos &&
            std::string(SetupResultMessage(-1)).find("bug report") != std::string::npos, "Result messages per controller answer");
        Reset(true);
        status.store(Status::Fresh);
        Check(CanEnable(), "Fresh character can explicitly enable");
        Queue();
        Check(pending.load() && status.load() == Status::Queued, "Enable queues only");
        Check(!CanEnable(), "Duplicate request disabled");
        Reset(true);
        status.store(Status::Ready);
        enableVisible = false;
        render();
        Check(!enableVisible && !pending.load(), "Ready state: opening the page queues nothing");
        Queue();
        Check(!pending.load(), "Ready character cannot restart");
        Check(!QueueOnOpen(true) && !QueueOnOpen(false) && !SettingUp(), "Ready save: QueueOnOpen does nothing");
        status.store(Status::Stopped);
        Check(!QueueOnOpen(true), "Stopped save: QueueOnOpen does nothing");
        status.store(Status::Partial);
        Check(!QueueOnOpen(true), "Partial save: QueueOnOpen does nothing");
        Reset(true);
        Check(!QueueOnOpen(false) && !pending.load(), "PrismaUI menu (status known only) does not queue while unknown");
        status.store(Status::Fresh);
        Check(QueueOnOpen(false) && SettingUp() && status.load() == Status::Queued, "Fresh save: opening the menu queues setup");
        Check(!QueueOnOpen(false) && pending.load(), "A second opening keeps one request");
        Reset(true);
        status.store(Status::Unsafe);
        Check(QueueOnOpen(false), "Declined earlier (intro, combat): the next opening tries again");
        Reset(true);
        status.store(Status::Initializing);
        Check(!QueueOnOpen(true) && SettingUp(), "Setup running: nothing queued, menu says it is setting up");
        Reset(true);
        status.store(Status::Ready);
        status.store(Status::Stopped);
        Check(!CanEnable(), "Stopped character cannot restart");
        status.store(Status::Partial);
        Check(!CanEnable(), "Partial state cannot reset");
        const auto before = generation.load();
        Reset(false);
        Check(generation.load() != before && !pending.load(), "Loading cancels queued work");
        message.type = SKSEMessagingInterface::kMessage_PostLoadGame;
        message.data = reinterpret_cast<void*>(1);
        listener(&message);
        Check(gameLoaded.load(), "SKSE non-null success value is not dereferenced");
        message.data = nullptr;
        listener(&message);
        Check(!gameLoaded.load(), "SKSE null load result disables activation");
        Reset(true);
        const auto token = generation.load();
        Check(!NPCB::Roster::Read().available, "No stale snapshot after game change");
        Check(!NPCB::Roster::Publish({"bad"}, token), "Reject malformed snapshot");
        std::vector<std::string> roster(40);
        for (std::size_t i = 0; i < 20; ++i) {
            roster[i] = "NPC " + std::to_string(i + 1);
            roster[i + 20] = i == 0 ? "Deployed" : "Backstage";
        }
        Check(NPCB::Roster::Publish(roster, token), "Valid 20-slot snapshot accepted");
        const auto snapshot = NPCB::Roster::Read();
        Check(snapshot.available && snapshot.names[19] == "NPC 20", "All 20 names preserved");
        Check(snapshot.states[0] == "Deployed" && snapshot.states[19] == "Backstage", "Lifecycle labels preserved");
        Reset(true);
        Check(!NPCB::Roster::Publish(roster, token), "Stale callback rejected");
        Check(!NPCB::Roster::Read().available, "Old-save roster not displayed");
        status.store(Status::Ready);
        NPCB::Actions::Select(3, 0, "Fourth NPC");
        Check(NPCB::Actions::Selected().has_value(), "Action selection created");
        Check(!NPCB::Actions::HasQueued(), "Selection alone never queues");
        NPCB::Actions::Cancel();
        Check(!NPCB::Actions::Selected(), "Cancel clears selection");
        NPCB::Actions::Select(3, 0, "Fourth NPC");
        Check(NPCB::Actions::Confirm(), "Explicit confirmation queues");
        Check(!NPCB::Actions::Available(), "Another action disabled while queued");
        Check(!NPCB::Actions::Confirm(), "Duplicate confirmation rejected");
        const auto command = NPCB::Actions::TakeOnClose();
        Check(command && command->slot == 3 && command->action == 0, "Close consumes exact slot/action");
        Check(!NPCB::Actions::TakeOnClose(), "Command cannot execute twice");
        NPCB::Actions::Select(19, 1, "Last NPC");
        NPCB::Actions::TakeOnClose();
        Check(!NPCB::Actions::Selected(), "Unconfirmed selection cancelled by close");
        NPCB::Actions::Select(20, 0, "Invalid");
        Check(!NPCB::Actions::Selected(), "Out-of-range action rejected");
        NPCB::Actions::Select(1, 1, "NPC");
        NPCB::Actions::Confirm();
        const auto oldGeneration = generation.load();
        Reset(true);
        Check(!NPCB::Actions::TakeOnClose(), "Save transition discards action");
        NPCB::Actions::Complete(oldGeneration, "stale result");
        Check(NPCB::Actions::Result().empty(), "Old-save result ignored");
        status.store(Status::Ready);
        for (const auto& invalid : {std::string(), std::string("   "), std::string("Bad\nName"), std::string(65, 'x')}) {
            NPCB::Actions::Select(0, 2, "Original");
            Check(!NPCB::Actions::Confirm(invalid), "Invalid rename cannot queue");
            NPCB::Actions::Cancel();
        }
        NPCB::Actions::Select(19, 2, "Original");
        Check(NPCB::Actions::Confirm("Aria Vale"), "Valid rename queues on Apply");
        Check(!NPCB::Actions::Available(), "Rename excludes concurrent deploy/recall");
        const auto rename = NPCB::Actions::TakeOnClose();
        Check(rename && rename->action == 2 && rename->slot == 19 && rename->newName == "Aria Vale", "Rename preserves exact payload");
        NPCB::Actions::Select(0, 2, "Original");
        NPCB::Actions::Cancel();
        Check(!NPCB::Actions::TakeOnClose(), "Cancel never sends rename");
        { // 1.1.0-test35 (item 163): an interrupted group action never runs later
            using namespace NPCB;
            const auto reset = [](int slot, const char* name) { return Actions::Request{slot, 4, name, 0, {}}; };
            const auto now = generation.load();
            Check(Actions::QueueGroup({reset(0, "Ann"), reset(1, "Bob"), reset(2, "Cid")}), "Group reset queues");
            auto first = Actions::TakeOnClose();
            Check(first && first->slot == 0, "Group starts with its first NPC");
            auto second = Actions::TakeGroupNext(now, "Ann: reset.");
            Check(second && second->slot == 1, "Group goes on with the second NPC");
            Check(Actions::Refuse(*second, "Blocked."), "Refusing a group step says it was a group");
            Check(!Actions::GroupActive() && !Actions::TakeGroupNext(now, "Dan: moved."), "Nothing of the group is left to run");
            Check(Actions::Result() == "Ann: reset.\nBlocked. Group action stopped. Not done: Bob, Cid.", "The answer names who was not done");
            Check(Actions::QueueGroup({reset(0, "Ann"), reset(1, "Bob")}), "A new group can start");
            Check(Actions::TakeOnClose().has_value() && Actions::GroupActive(), "Its first step is out");
            Actions::Select(5, 1, "Dan");
            Check(Actions::Confirm() && !Actions::GroupActive(), "A new single action throws a leftover group away");
            const auto single = Actions::TakeOnClose();
            Check(single && !Actions::Refuse(*single, "Blocked.") && Actions::Result() == "Blocked.", "A refused single action only gives its own answer");
            Check(Actions::QueueGroup({reset(0, "Ann"), reset(1, "Bob")}), "Group before a load");
            const auto old = Actions::TakeOnClose();
            Reset(true);
            Check(old && !Actions::Refuse(*old, "Blocked.") && Actions::Result().empty(), "A refusal from before a load is ignored");
            status.store(Status::Ready);
        }
        std::cout << "PASS: " << checks << " native checks; no game/actor calls or save writes.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}