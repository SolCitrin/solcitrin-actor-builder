#pragma once
#include "PrismaProtocol.h"
#include <chrono>
#include <cstdint>
#include <ctime>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>

// 0.7.37 notification log (user design 2026-11-09, option A): every Actor Builder result line (the yellow text in the
// menu windows, the answers of actions run after the menu closes, Actor Builder's top-left game messages) kept since
// the game was launched, newest first, for the "Notification log" page. "Save loaded" / "New game started" lines
// separate saves. Thread safe: Papyrus natives add from the VM thread, the menu reads on the main thread.
namespace NPCB::NotificationLog
{
    using Clock = std::chrono::system_clock;
    inline constexpr std::size_t capacity = 200;

    struct Entry
    {
        std::uint64_t sequence = 0;
        std::string time, text;
        bool separator = false;
        Clock::time_point at{};
    };

    namespace Detail
    {
        inline std::mutex mutex;
        inline std::deque<Entry> entries; // newest first
        inline std::uint64_t sequence = 0;

        inline std::string ClockText(Clock::time_point at)
        {
            const std::time_t raw = Clock::to_time_t(at);
            std::tm local{};
#ifdef _WIN32
            localtime_s(&local, &raw);
#else
            localtime_r(&raw, &local);
#endif
            char buffer[16]{};
            std::strftime(buffer, sizeof buffer, "%H:%M:%S", &local);
            return buffer;
        }

        inline std::string Clean(std::string_view text)
        {
            constexpr std::string_view prefix = "Actor Builder: ";
            if (text.substr(0, prefix.size()) == prefix) { text.remove_prefix(prefix.size()); }
            while (!text.empty() && (text.front() == ' ' || text.front() == '\r' || text.front() == '\n')) { text.remove_prefix(1); }
            while (!text.empty() && (text.back() == ' ' || text.back() == '\r' || text.back() == '\n')) { text.remove_suffix(1); }
            return std::string(text);
        }

        inline void Push(std::string text, bool separator, Clock::time_point at)
        {
            entries.push_front({++sequence, ClockText(at), std::move(text), separator, at});
            while (entries.size() > capacity) { entries.pop_back(); }
        }
    }

    // One entry per line of text. 0.7.47 (user 2026-11-11: a data log must not drop lines): every line is kept, also
    // the same text again (twenty NPCs answering "Deployment verified nearby."). The 0.7.37-0.7.46 five-second duplicate
    // filter is gone: each message now reaches the log from one place only (NPCBMenuBridge.Notify shows the top-left
    // message but no longer logs it; the DLL logs the answer it gets back, controller 0.3.38).
    inline void Add(std::string_view text, Clock::time_point at = Clock::now())
    {
        std::scoped_lock lock(Detail::mutex);
        std::size_t start = 0;
        while (start <= text.size()) {
            const auto end = text.find('\n', start);
            auto line = Detail::Clean(text.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
            if (!line.empty()) { Detail::Push(std::move(line), false, at); }
            if (end == std::string_view::npos) { break; }
            start = end + 1;
        }
    }

    // 0.7.47: an NPC's answer names the NPC ("Lydia: Deployment verified nearby."), unless it already starts with the name.
    inline std::string Named(std::string_view name, std::string_view message)
    {
        if (name.empty() || message.substr(0, name.size()) == name) { return std::string(message); }
        return std::string(name) + ": " + std::string(message);
    }

    inline void Separator(std::string_view text, Clock::time_point at = Clock::now())
    {
        std::scoped_lock lock(Detail::mutex);
        Detail::Push(std::string(text), true, at);
    }

    // Changes whenever an entry is added: the menu fetches the list only then.
    inline std::uint64_t Sequence()
    {
        std::scoped_lock lock(Detail::mutex);
        return Detail::sequence;
    }

    // {"sequence":"12","entries":[["12:01:33","text",0],["12:00:02","Save loaded",1],...]} newest first.
    inline std::string Json()
    {
        std::scoped_lock lock(Detail::mutex);
        std::string json = "{\"sequence\":" + Prisma::Protocol::Quote(std::to_string(Detail::sequence)) + ",\"entries\":[";
        bool first = true;
        for (const auto& entry : Detail::entries) {
            if (!first) { json += ','; }
            first = false;
            json += '[' + Prisma::Protocol::Quote(entry.time) + ',' + Prisma::Protocol::Quote(entry.text) + ',' + (entry.separator ? '1' : '0') + ']';
        }
        return json + "]}";
    }

    inline std::size_t Count()
    {
        std::scoped_lock lock(Detail::mutex);
        return Detail::entries.size();
    }

    inline void Clear() // tests only
    {
        std::scoped_lock lock(Detail::mutex);
        Detail::entries.clear();
        Detail::sequence = 0;
    }
}
