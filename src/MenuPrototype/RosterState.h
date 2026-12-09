#pragma once
#include "StartupState.h"
#include <array>
#include <mutex>
#include <string>
#include <vector>

namespace NPCB::Roster
{
    struct Snapshot
    {
        std::array<std::string, 20> names{};
        std::array<std::string, 20> states{};
        std::array<std::string, 20> races{};
        std::array<std::string, 20> socials{}; // 0.7.12 "F1M0R2T0W0"
        std::array<std::string, 20> behaviours{}; // 0.7.22 NPCB's own choice "P1" or "P2A1C3M0S2" (P0 = never set)
        bool available = false;
        std::uint64_t generation = 0;
    };
    inline std::mutex mutex;
    inline Snapshot cached;

    inline bool Publish(const std::vector<std::string>& values, std::uint64_t token)
    {
        if (values.size() != 40 && values.size() != 60 && values.size() != 80 && values.size() != 100) {
            return false;
        }
        Snapshot next;
        for (std::size_t i = 0; i < 20; ++i) {
            next.names[i] = values[i];
            next.states[i] = values[i + 20];
            next.races[i] = values.size() >= 60 ? values[i + 40] : "Unavailable";
            next.socials[i] = values.size() >= 80 ? values[i + 60] : "";
            next.behaviours[i] = values.size() == 100 ? values[i + 80] : "";
        }
        next.available = true;
        next.generation = token;
        std::scoped_lock lock(mutex);
        if (token != Startup::generation.load()) {
            return false;
        }
        cached = std::move(next);
        return true;
    }
    // 0.7.51 (menu opening speed): what the DLL reads itself for one slot, in C++ on the main thread.
    struct Live
    {
        bool present = false;  // the slot's reference exists
        std::string name, race; // display name; race name ("" = no race)
        int rank = 0;           // relationship rank with the player, -4..4
        bool teammate = false, married = false;
    };

    // The 100-string V4 roster from NPCBMenuBridge.GetRosterV5's 60 controller fields (state, "F#M#", behaviour per
    // slot; one "Unavailable" entry when the controller is missing) and the C++ reads. Same strings GetRosterV4 built.
    inline std::vector<std::string> ComposeV5(const std::vector<std::string>& core, const std::array<Live, 20>& live)
    {
        std::vector<std::string> values(100);
        const bool controller = core.size() == 60;
        if (!controller && !(core.size() == 1 && core[0] == "Unavailable")) { return {}; }
        for (std::size_t i = 0; i < 20; ++i) {
            if (!controller) {
                values[i] = values[i + 20] = values[i + 40] = "Unavailable";
                continue; // social and behaviour stay ""
            }
            const auto& l = live[i];
            values[i] = l.present ? l.name : "Missing reference";
            values[i + 20] = core[i];
            values[i + 40] = l.present && !l.race.empty() ? l.race : "Unavailable";
            values[i + 60] = l.present ? core[i + 20] + "R" + std::to_string(l.rank) + "T" + (l.teammate ? "1" : "0") + "W" + (l.married ? "1" : "0") : "";
            values[i + 80] = core[i + 40];
        }
        return values;
    }

    // 0.7.80 (controller 0.3.51): the controller's version field reads "<version>;looks=<20 x 0/1>"; 1 = Actor Builder
    // restores its saved look for that NPC on load. Returns the version; looks = the 20 flags, or "" (older controller).
    inline std::string SplitLooks(const std::string& field, std::string& looks)
    {
        looks.clear();
        const auto at = field.find(";looks=");
        if (at == std::string::npos) { return field; }
        const auto flags = field.substr(at + 7);
        if (flags.size() == 20 && flags.find_first_not_of("01") == std::string::npos) { looks = flags; }
        return field.substr(0, at);
    }

    inline Snapshot Read()
    {
        std::scoped_lock lock(mutex);
        if (cached.generation != Startup::generation.load()) {
            return {};
        }
        return cached;
    }
}