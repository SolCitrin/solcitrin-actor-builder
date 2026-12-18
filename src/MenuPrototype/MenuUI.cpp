#include "MenuUI.h"
#include "StartupState.h"
#include "ActionState.h"
#include "PrismaUI.h"
#include "BugReportGame.h"
#ifndef NPCB_MENU_TESTING
#include "Hotkey.h"
#include "ReportZip.h"
#include "Settings.h"
#endif

#include <string>

// 0.7.79 (user 2026-11-22, docs/DESIGN-SKSE-PAGE.md option A): the SKSE Menu Framework page is Actor Builder's emergency
// page: open the menu, the hotkey that opens it, first start (Enable / Refresh), and help with a bug report. The old
// prototype roster (Rename / Deploy / Recall) and the test button are gone: the Actor Builder menu does all of that.
namespace NPCB::Menu
{
    namespace
    {
        API active{};
        bool registered = false;

        void RegisterOverview(const char*, Render render)
        {
            SKSEMenuFramework::SetSection("SolCitrin Actor Builder");
            SKSEMenuFramework::AddSectionItem("Overview", render);
        }

#ifndef NPCB_MENU_TESTING
        // 0.7.79 (user 2026-11-22): the fallback way to give Actor Builder's menu a hotkey (the same Settings.json hotkey
        // as the menu's Options page), for when no hotkey is set and the menu cannot be opened otherwise.
        void RenderHotkey()
        {
            active.separator();
            const auto code = static_cast<std::uint32_t>(Settings::hotkey.load());
            const auto now = Hotkey::Text(code, Settings::hotkeyModifiers.load());
            const auto line = "Hotkey that opens the Actor Builder menu: " + (now.empty() ? std::string("none") : now);
            active.text(line.c_str(), nullptr);
            if (Settings::frameworkCapture.load()) {
                active.text("Press the key or combination for the hotkey now (Ctrl, Shift and Alt can be held with it). Esc cancels.", nullptr);
                if (active.button("Cancel##npcbHotkeyCancel", {0.0F, 0.0F})) { BugReport::SetFrameworkMessage(BugReport::CancelFrameworkCapture()); }
            } else {
                if (active.button(now.empty() ? "Set hotkey...##npcbHotkeySet" : "Change hotkey...##npcbHotkeySet", {0.0F, 0.0F})) {
                    BugReport::SetFrameworkMessage(BugReport::StartFrameworkCapture());
                }
                if (!now.empty() && active.button("Remove hotkey##npcbHotkeyClear", {0.0F, 0.0F})) {
                    BugReport::SetFrameworkMessage(BugReport::ClearHotkey());
                }
            }
            const auto message = BugReport::FrameworkMessage();
            if (!message.empty() && !Settings::frameworkCapture.load()) { active.text(message.c_str(), nullptr); }
            active.text("Pick a key that does nothing in game (an F key, for example). The game still reacts to the key itself.", nullptr);
        }

        void RenderHelp()
        {
            active.separator();
            active.text("Help and bug report", nullptr);
            const auto crash = BugReport::CrashNoticeWaiting();
            if (!crash.empty()) { active.text(crash.c_str(), nullptr); }
            active.text("Something went wrong with Actor Builder, or the game crashed? Create bug report copies Actor Builder's logs, "
                "its Papyrus lines and the newest crash logs into a new dated folder and one .zip (your Windows user name is replaced by <user>, your character's name in the crash logs by <player>).", nullptr);
            active.text(ReportZip::windowWarning, nullptr); // 0.7.123
            if (active.button("Create bug report##npcbReport", {0.0F, 0.0F})) { BugReport::CreateFromPage(); }
            if (active.button("Report on GitHub##npcbGithub", {0.0F, 0.0F})) { BugReport::SetFrameworkMessage(BugReport::OpenFolder("github")); }
            if (active.button("Open reports folder##npcbReports", {0.0F, 0.0F})) { BugReport::SetFrameworkMessage(BugReport::OpenFolder("reports")); }
            const auto report = BugReport::PageReportMessage();
            if (!report.empty()) { active.text(report.c_str(), nullptr); }
            active.text(ReportZip::whereToSend, nullptr);
            for (const auto& place : BugReport::LogPlaces()) { active.text(place.c_str(), nullptr); }
            active.text("Open reports folder opens Windows Explorer (click the game or press Alt+Tab to get back).", nullptr);
        }
#endif
    }

    bool API::Complete() const noexcept
    {
        return registerPage && text && button && separator;
    }

    API OfficialAPI() noexcept
    {
        return {RegisterOverview, ImGuiMCP::TextUnformatted, ImGuiMCP::Button, ImGuiMCP::Separator};
    }

    bool Register(const API& api) noexcept
    {
        if (registered) {
            return true;
        }
        if (!api.Complete()) {
            return false;
        }
        active = api;
        active.registerPage("SolCitrin Actor Builder/Overview", RenderOverview);
        registered = true;
        return true;
    }

    void __stdcall RenderOverview()
    {
        if (!registered) {
            return;
        }
        const auto title = std::string("Actor Builder ") + BugReport::menuBuild;
        active.text(title.c_str(), nullptr);
        Startup::pageSeen.store(true);
        active.text(Startup::Description(), nullptr);
#ifndef NPCB_MENU_TESTING
        // 1.1.0 (review finding 2): "Set hotkey" waits only while this page is on screen; coming back starts afresh.
        if (Startup::PageDrawn()) { Settings::frameworkCapture.store(false); }
        if (Prisma::Active()) {
            active.text("The Actor Builder menu is closing. Wait for input to return before using this page.", nullptr);
            return;
        }
        if (Prisma::Available()) {
            if (active.button("Open Actor Builder menu", {0.0F, 0.0F})) {
                (void)Prisma::RequestOpen();
            }
        } else if (const char* missing = Prisma::Problem()) { // 1.1.0-test33
            active.text(missing, nullptr);
        }
        RenderHotkey();
#endif
        active.separator();
#ifndef NPCB_MENU_TESTING
        const bool opened = Startup::PageFrame(); // 0.7.133: before QueueOnOpen (it may drop a stale "ready")
#endif
        // 0.7.84 (A1): no Enable button; opening this page in normal play is the go-ahead (a set-up save ignores it).
        if (!Actions::HasQueued()) { (void)Startup::QueueOnOpen(true); }
#ifndef NPCB_MENU_TESTING
        // 0.7.132 (item 98, user 2026-12-08): on a save that is not set up (read in C++ when the page opened) the page
        // closes itself and set-up starts at once, with on-screen messages; no more waiting for the player to close it.
        if (!Settings::frameworkCapture.load() && Startup::RequestCloseForSetup(opened)) {
            active.text("Actor Builder is setting itself up now. This page closes; a message top left says when it is ready.", nullptr);
            return;
        }
#endif
        if (Startup::pending.load()) {
            active.text("Actor Builder sets itself up when you close this page (in normal gameplay).", nullptr);
        }
        if (!Startup::inFlight.load() && !Startup::pending.load() && !Actions::HasQueued()) {
            if (active.button("Refresh status", {0.0F, 0.0F})) {
                Startup::refresh.store(true);
            }
            active.text("Status refresh runs after closing this menu.", nullptr);
        }
#ifndef NPCB_MENU_TESTING
        RenderHelp();
#endif
    }
}
