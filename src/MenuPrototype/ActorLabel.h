#pragma once
#include <string>

// 0.7.122 (user 2026-12-04): the public name is SolCitrin Actor Builder, and the 20 actors are labelled by sex and number:
// slots 1-10 are the men "Actor M1".."Actor M10", slots 11-20 the women "Actor F1".."Actor F10". A slot's sex never
// changes (no race change, preset or reset changes it), so the label stays right. Same rule in menu.js actorLabel.
namespace NPCB
{
    inline std::string ActorLabel(int slot)
    {
        if (slot < 0 || slot > 19) { return "Actor ?"; }
        return slot < 10 ? "Actor M" + std::to_string(slot + 1) : "Actor F" + std::to_string(slot - 9);
    }
}
