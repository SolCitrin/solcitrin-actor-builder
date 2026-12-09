#pragma once
#include <atomic>

namespace NPCB::Prisma
{
    // Setting the official window flag does not dispatch kCloseMenu. Complete
    // on kAfterRender (or a genuine close), once only, and never in the button.
    inline bool TakeHandoff(std::atomic<bool>& pending, int event)
    {
        return (event == 4 || event == 2) && pending.exchange(false);
    }
}