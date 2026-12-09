#pragma once
#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

// 0.7.28 (user 2026-11-08): changes made with the menu open that the controller (Papyrus, paused while the menu is
// open) records or applies when the menu closes. Class, combat style and voice are already on the NPC (the DLL set
// them at once): only their record waits. Rename and Follower & relationship wait as a whole ("pending").
// Pure standard C++ so the native tests can exercise it; the generation token is passed in by the caller.
namespace NPCB::Pending
{
    enum Kind : int { kRename = 1, kSocial = 2, kVoice = 3, kCombatStyle = 4, kClass = 5, kSavePreset = 6 }; // 6: 0.7.41 "Save NPC"

    struct Item
    {
        int kind = 0;
        int slot = -1;
        std::string text;
    };

    namespace detail
    {
        struct Slot
        {
            std::array<std::string, 7> text{}; // indexed by Kind
            std::array<bool, 7> set{};
        };
        inline std::mutex mutex;
        inline std::array<Slot, 20> slots{};
        inline std::uint64_t generation = 0;

        inline void Sync(std::uint64_t token)
        {
            // Caller holds mutex. Nothing is carried into another save.
            if (generation != token) {
                slots.fill({});
                generation = token;
            }
        }
        inline bool ValidKind(int kind) { return kind >= kRename && kind <= kSavePreset; }
    }

    inline void Set(std::uint64_t token, int kind, int slot, const std::string& text)
    {
        if (slot < 0 || slot >= 20 || !detail::ValidKind(kind)) { return; }
        std::scoped_lock lock(detail::mutex);
        detail::Sync(token);
        detail::slots[slot].text[kind] = text;
        detail::slots[slot].set[kind] = true;
    }

    inline void Clear(std::uint64_t token, int kind, int slot)
    {
        if (slot < 0 || slot >= 20 || !detail::ValidKind(kind)) { return; }
        std::scoped_lock lock(detail::mutex);
        detail::Sync(token);
        detail::slots[slot].text[kind].clear();
        detail::slots[slot].set[kind] = false;
    }

    // "" when nothing is pending of that kind.
    inline std::string Get(std::uint64_t token, int kind, int slot)
    {
        if (slot < 0 || slot >= 20 || !detail::ValidKind(kind)) { return {}; }
        std::scoped_lock lock(detail::mutex);
        detail::Sync(token);
        return detail::slots[slot].set[kind] ? detail::slots[slot].text[kind] : std::string{};
    }

    inline bool Any(std::uint64_t token)
    {
        std::scoped_lock lock(detail::mutex);
        detail::Sync(token);
        for (const auto& slot : detail::slots) {
            for (bool set : slot.set) { if (set) { return true; } }
        }
        return false;
    }

    // Everything pending, slot by slot (rename, follower, voice, combat style, class), then cleared.
    // skipSlot (a confirmed Reset) loses its pending changes: Reset puts all of them back anyway.
    inline std::vector<Item> Take(std::uint64_t token, int skipSlot)
    {
        std::scoped_lock lock(detail::mutex);
        detail::Sync(token);
        std::vector<Item> items;
        for (int slot = 0; slot < 20; ++slot) {
            auto& entry = detail::slots[slot];
            for (int kind = kRename; kind <= kSavePreset; ++kind) {
                if (entry.set[kind] && slot != skipSlot) { items.push_back({kind, slot, entry.text[kind]}); }
            }
            entry = {};
        }
        return items;
    }

    inline void Discard(std::uint64_t token)
    {
        std::scoped_lock lock(detail::mutex);
        detail::slots.fill({});
        detail::generation = token;
    }

    // Papyrus answers that mean "the change took" for an already-applied record (no on-screen message needed).
    inline bool RecordSucceeded(int kind, const std::string& result)
    {
        const char* prefix = kind == kVoice ? "Voice set to " : kind == kCombatStyle ? "Combat style set to " :
            kind == kClass ? "Class set to " : nullptr;
        return prefix && result.rfind(prefix, 0) == 0 && result.find("could NOT") == std::string::npos;
    }
}
