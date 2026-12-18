#pragma once

namespace NPCB::Prisma
{
    void Initialize();
    void InstallInputHook(); // 1.0.2-test13: kInputLoaded (was kDataLoaded); keeps keys pressed in the menu from the game and other mods
    void OpenInputGate(); // 1.0.2-test13: last in kDataLoaded; until then the input hook hands every event on untouched
    [[nodiscard]] bool Available() noexcept;
    [[nodiscard]] bool Active() noexcept;
    // 1.1.0-test33 (2026-12-16): what to tell the player when the menu can't exist because of PrismaUI (missing or
    // not answering); nullptr when PrismaUI is fine.
    [[nodiscard]] const char* Problem() noexcept;
    [[nodiscard]] bool RequestOpen();
    // True when a framework lifecycle event belongs to a handoff or overlaps
    // our view. Such events must not consume another interface's request.
    [[nodiscard]] bool FrameworkEvent(int event);
    void Reset();
    void InspectionComplete(unsigned long long token);
}

namespace NPCB::Startup
{
    // One shared dispatch path for both frontends; never called while rendering.
    void OnMenuClosed();
    // 0.7.28: record / apply what the menu left pending (no confirmed action), e.g. when a close was not acknowledged.
    void OnMenuClosedWithoutAction();
    void Inspect();
}