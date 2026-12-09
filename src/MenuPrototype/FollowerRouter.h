#pragma once
#include "FollowerRoute.h"
#include <functional>
#include <string>

namespace RE { class Actor; }

// 0.7.88 front door, step 1: Actor Builder's one router for Recruit / Wait / Follow / Dismiss (menu buttons and NPC
// Builder's own dialogue lines). Rules in FollowerRoute.h; this file reads the game and calls the other mods by script
// and function name (no compile-time dependency: a missing mod just means a fallback).
namespace NPCB::FollowerRouter
{
    // Main thread. done(message) runs once on the main thread with the answer for the player (also logged).
    // fromMenu: the answer goes to the menu's result; from a dialogue line only problems are shown top left.
    void Run(RE::Actor* npc, FollowerRoute::Command command, std::string name, bool fromMenu,
        std::function<void(std::string)> done);
    // Registers NPCB_Router.Command (called by the NPCB_TIF_* dialogue fragments) at kDataLoaded.
    void Register();
    // SeverActionsNative.dll loaded: the Follower window then names SeverActions in its chat hint.
    bool SeverActionsInstalled();
    // 0.7.111: main thread. The NPC runs SkyrimNet's follow package now (SkyrimNet.esp or SeverActions.esp 0x8): it
    // accompanies you without being a follower; the menu then offers Wait here / Dismiss, which end that.
    bool Accompanying(int slot);
    // 0.7.91 step 2: after a save loaded or a new game started (main thread): asks the controller to listen for
    // SeverActions' recruit / dismiss events and schedules the follower check (orphan sweep) after SeverActions' own
    // load-time maintenance.
    void Loaded();
    // 0.7.91 step 2: Actor Builder's menu opened: one follower check.
    void MenuOpened();
}
