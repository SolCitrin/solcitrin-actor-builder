#pragma once
#include <cstdint>

namespace NPCB::Diagnostics
{
    // Call only on the SKSE game-task thread. Read-only, bounded inspection of
    // existing NPCB references, not a repair or save-time callback.
    void InspectHeads(std::uint64_t generation);
}