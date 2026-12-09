#include "MenuUI.h"
#include "RosterState.h"
#include "ActionState.h"
#include <iostream>

namespace
{
    int events = 0;
    void __stdcall OnEvent(SKSEMenuFramework::Model::EventType type)
    {
        if (type == SKSEMenuFramework::Model::kOpenMenu) {
            ++events;
        }
    }
}

int main(int argc, char** argv)
{
    if (argc != 2 || !LoadLibraryA(argv[1])) {
        std::cerr << "FAIL: could not load test-only framework stub\n";
        return 1;
    }
    const auto module = GetMenuFrameworkModule();
    if (!NPCB::Framework::Available(module, GetProcAddress) ||
        !NPCB::Menu::Register(NPCB::Menu::OfficialAPI()) ||
        !NPCB::Framework::Subscribe(OnEvent)) {
        std::cerr << "FAIL: official API registration\n";
        return 1;
    }
    using Check = int (*)();
#pragma warning(suppress : 4191)
    const auto check = reinterpret_cast<Check>(GetProcAddress(module, "CheckOfficialCalls"));
    if (!check || check() != 0 || events != 1) {
        std::cerr << "FAIL: official wrapper render/lifecycle calls\n";
        return 1;
    }
    NPCB::Startup::Reset(true);
    NPCB::Startup::status.store(NPCB::Startup::Status::Ready);
    std::vector<std::string> roster(40, "NPC");
#pragma warning(suppress : 4191)
    const auto checkNoRoster = reinterpret_cast<Check>(GetProcAddress(module, "CheckNoRosterControls"));
    for (std::size_t i = 20; i < 40; ++i) { roster[i] = "Backstage"; }
    roster[20] = "deployed";
    // 0.7.79 emergency page: even with a roster to show, the page draws no roster controls and no text box.
    if (!NPCB::Roster::Publish(roster, NPCB::Startup::generation.load()) || !checkNoRoster || checkNoRoster() != 0) {
        std::cerr << "FAIL: the emergency page still draws the old roster controls\n";
        return 1;
    }
    std::cout << "PASS: emergency page without the old Rename / Deploy / Move / Recall roster\n";
    std::cout << "PASS: official header section/page, text, button, separator and lifecycle wrappers\n";
    return 0;
}