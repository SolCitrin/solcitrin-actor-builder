#pragma once
#include <chrono>
#include <cstdint>
#include <format>
#include <mutex>
#include <string>
#include "Settings.h"

namespace NPCB::Startup { void LogBridge(const char* message) noexcept; }

// 0.7.50 (roadmap "menu opening speed", measure first): "[NPCB TIMING] +<ms> <step>" lines in NPCBMenu.log from the
// moment the menu is requested to the first poll of the opened page. Log only: no behaviour change.
// 0.7.56: written only when Options -> "Detailed log" is on (Settings.json; off by default).
namespace NPCB::OpenTiming
{
    using Clock = std::chrono::steady_clock;
    namespace Detail
    {
        inline std::mutex mutex;
        inline Clock::time_point start{};
        inline bool active = false;
    }

    inline long long ElapsedMs(Clock::time_point since) { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - since).count(); }

    inline void Start(const char* step)
    {
        if (!Settings::detailedLog.load()) { return; }
        {
            std::scoped_lock lock(Detail::mutex);
            Detail::start = Clock::now();
            Detail::active = true;
        }
        Startup::LogBridge(std::format("[NPCB TIMING] +0 ms {}", step).c_str());
    }

    inline bool Active()
    {
        std::scoped_lock lock(Detail::mutex);
        return Detail::active;
    }

    // end: the last mark of this opening.
    inline void Mark(const std::string& step, bool end = false)
    {
        long long ms = 0;
        {
            std::scoped_lock lock(Detail::mutex);
            if (!Detail::active) { return; }
            ms = ElapsedMs(Detail::start);
            if (end) { Detail::active = false; }
        }
        Startup::LogBridge(std::format("[NPCB TIMING] +{} ms {}", ms, step).c_str());
    }
}
