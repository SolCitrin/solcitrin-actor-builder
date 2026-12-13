#pragma once
#include <atomic>
#include <cstdint>

namespace NPCB::Startup
{
    enum class Status : int {
        Unknown = -1, Fresh = 0, Initializing = 1, Ready = 2, Partial = 3,
        Stopped = 4, Unsafe = 5, Missing = 6, Queued = 7, Unavailable = 8
    };
    // UI and VM/task threads share only atomics, never actor/script pointers.
    inline std::atomic<Status> status{Status::Unknown};
    inline std::atomic<bool> pending{false};
    inline std::atomic<bool> inFlight{false};
    inline std::atomic<bool> refresh{true};
    inline std::atomic<bool> pageSeen{false};
    inline std::atomic<bool> gameLoaded{false};
    inline std::atomic<std::uint64_t> generation{0};
    // 0.7.132 (item 98, user 2026-12-08: "zero feedback and a wait" when turning Actor Builder on from the SKSE page).
    // nativeFresh: read in C++ when the SKSE page opens (-1 not read, 0 set up before or unknown, 1 not set up: the
    // controller quest is not running and the player has no Backstage Access power).
    inline std::atomic<int> nativeFresh{-1};
    // The page closed itself for set-up; set-up starts once the framework window is gone and the game runs again.
    inline std::atomic<bool> closeForSetup{false};
    // The load (generation) the page last closed itself on: at most once per load, so a declined set-up (combat, a
    // scene) never closes the page again and again.
    inline std::atomic<std::uint64_t> autoClosed{~0ULL};
    // On-screen messages for this set-up: "initializing" before, the result after.
    inline std::atomic<bool> announce{false};

    inline bool CanEnable() noexcept
    {
        const auto value = status.load();
        // Unknown must not hide the only activation path while the game/VM is
        // paused. The controller still validates fresh/ready/stopped/partial.
        return !inFlight.load() && !pending.load() &&
            (value == Status::Unknown || value == Status::Fresh || value == Status::Unsafe);
    }
    inline void Queue() noexcept
    {
        if (CanEnable()) {
            pending.store(true);
            status.store(Status::Queued);
        }
    }
    // 0.7.84 (A1, user 2026-11-23): opening Actor Builder's menu in normal play is the go-ahead; there is no Enable
    // button any more. The menu queues the same Initialize request while the save is not set up yet; it runs when the
    // menu closes, with the controller's unchanged safety checks (InitializeFromMenu refuses menus, combat, scenes and
    // disabled controls, and never restarts or repairs a save that was set up before: on a ready save it does nothing).
    // allowUnknown: the SKSE Menu Framework page does not know the status before its first close; the PrismaUI menu
    // always does (it reads the status before it opens).
    inline bool QueueOnOpen(bool allowUnknown) noexcept
    {
        const auto value = status.load();
        if (!allowUnknown && value == Status::Unknown) { return false; }
        if (!CanEnable()) { return false; }
        Queue();
        return pending.load();
    }
    // 0.7.132 (item 98): the SKSE page closes itself and set-up starts at once when the save is known not to be set up
    // (read in C++, nativeFresh) and the page has just queued the set-up. Unknown/ready saves keep the page open as before.
    inline bool ShouldCloseForSetup() noexcept
    {
        return pending.load() && !inFlight.load() && !closeForSetup.load() && nativeFresh.load() == 1 &&
            autoClosed.load() != generation.load();
    }
    // The text of the second on-screen message, from the controller's answer (Initialize's status code).
    inline const char* SetupResultMessage(int code) noexcept
    {
        switch (code) {
        case 2: return "Actor Builder is ready. Open its menu with your hotkey or from the SKSE menu.";
        case 1: return "Actor Builder is still busy setting up. Open its SKSE page in a moment to see the status.";
        case 3: return "Actor Builder's set-up stopped part way (nothing was reset). Open its SKSE page for the status and a bug report.";
        case 4: return "Actor Builder was stopped on this save before and does not restart by itself. See its SKSE page.";
        case 5: return "Actor Builder could not set up now: finish combat, scenes or dialogue, then open its menu again.";
        case 6: return "Actor Builder could not set up: one of its files is missing. See its SKSE page.";
        default: return "Actor Builder could not set up. Open its SKSE page for the status and a bug report.";
        }
    }
    // The menu says "Actor Builder sets itself up when you close this menu" while this is true.
    inline bool SettingUp() noexcept
    {
        const auto value = status.load();
        return pending.load() || value == Status::Queued || value == Status::Initializing;
    }
    inline void Reset(bool loaded) noexcept
    {
        generation.fetch_add(1);
        pending.store(false);
        inFlight.store(false);
        refresh.store(true);
        pageSeen.store(false);
        gameLoaded.store(loaded);
        status.store(Status::Unknown);
        nativeFresh.store(-1);
        closeForSetup.store(false);
        announce.store(false);
    }
    // Framework lifecycle policy is independent of the live VM and tested with
    // fake dispatch. Neither status nor initialization is sent while rendering.
    using DispatchFunction = void (*)(bool initialize);
    inline void HandleFrameworkEvent(int event, DispatchFunction dispatch)
    {
        if (event == 1) {
            refresh.store(true);
        } else if (event == 2) {
            const bool initialize = pending.exchange(false);
            const bool inspect = pageSeen.exchange(false) && refresh.exchange(false);
            // A lifecycle notification is a hint, not the authority for whether
            // the explicit request may be sent. The task checks the live player.
            if (!inFlight.load() && dispatch && (initialize || inspect)) {
                if (initialize) {
                    status.store(Status::Initializing);
                }
                dispatch(initialize);
            }
        }
    }
    // 0.7.132 (item 98), game code in StartupBridge.cpp (not in the native tests):
    // PageFrame (0.7.133): from the page's render; on the first frame of an opening reads nativeFresh, logs it, returns true.
    // RequestCloseForSetup: from the page's render; closes the framework window when ShouldCloseForSetup() (logDecision:
    // say in the log why a not-set-up save keeps the page open).
    // AnnounceStart: the first on-screen message ("initializing"); the result message follows the controller's answer.
    // BeginSetup: AnnounceStart, then the queued set-up runs now (the game must be running, no request in flight).
    bool PageFrame();
    // 1.1.0 (review finding 2): PageDrawn stamps every drawn frame of Actor Builder's SKSE page and returns true after a
    // gap of more than a second; PageOnScreen: drawn within the last second (any thread).
    bool PageDrawn();
    bool PageOnScreen();
    bool RequestCloseForSetup(bool logDecision);
    void AnnounceStart(const char* from);
    void BeginSetup(const char* from);
    inline const char* Description() noexcept
    {
        switch (status.load()) {
        case Status::Fresh: return "Not set up yet - Actor Builder sets itself up when you close this menu";
        case Status::Initializing: return "Initializing or controller busy";
        case Status::Ready: return "Ready - Backstage Access available";
        case Status::Partial: return "Initialization problem - partial state preserved; no reset";
        case Status::Stopped: return "Previously used but stopped - automatic restart refused";
        case Status::Unsafe: return "Request declined: finish scenes/combat and return to normal gameplay";
        case Status::Missing: return "Actor Builder dependency unavailable";
        case Status::Queued: return "Setting up when you close this menu (in normal gameplay)";
        case Status::Unavailable: return "Controller bridge unavailable - check installed versions/logs";
        default: return "Status not checked yet - close and reopen this menu to check";
        }
    }
}