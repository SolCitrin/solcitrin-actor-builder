#pragma once
#include <cstdint>
#include <format>
#include <string>
#include <string_view>

// 0.7.68 (user 2026-11-16): Options switches show every class, combat style and voice in the load order, not only NPC
// Builder's lists. Those records are named by a key "@<plugin>|<local form ID in hex>", e.g. "@Skyrim.esm|013ADD"
// (a light plugin's local ID is 3 digits). The menu sends it, the save, presets and the load-time reapply keep it like a
// catalog key, and the DLL looks the record up again. Pure standard C++ (native tests).
namespace NPCB::ExtraKey
{
    inline std::string Make(std::string_view plugin, std::uint32_t localID)
    {
        return std::format("@{}|{:06X}", plugin, localID);
    }

    inline bool Parse(std::string_view key, std::string& plugin, std::uint32_t& localID)
    {
        if (key.size() < 8 || key.size() > 200 || key.front() != '@') { return false; }
        const auto bar = key.rfind('|');
        if (bar == std::string_view::npos || bar < 6) { return false; }
        const auto name = key.substr(1, bar - 1);
        const auto id = key.substr(bar + 1);
        if (id.empty() || id.size() > 6) { return false; }
        for (const char c : name) {
            if (static_cast<unsigned char>(c) < 32 || c == '|' || c == '\\' || c == '/') { return false; }
        }
        auto lower = std::string(name.substr(name.size() - 4));
        for (auto& c : lower) { if (c >= 'A' && c <= 'Z') { c = static_cast<char>(c - 'A' + 'a'); } }
        if (lower != ".esp" && lower != ".esm" && lower != ".esl") { return false; }
        std::uint32_t value = 0;
        for (const char c : id) {
            value <<= 4;
            if (c >= '0' && c <= '9') { value |= static_cast<std::uint32_t>(c - '0'); }
            else if (c >= 'A' && c <= 'F') { value |= static_cast<std::uint32_t>(c - 'A' + 10); }
            else if (c >= 'a' && c <= 'f') { value |= static_cast<std::uint32_t>(c - 'a' + 10); }
            else { return false; }
        }
        if (value == 0) { return false; }
        plugin = std::string(name);
        localID = value;
        return true;
    }

    inline bool Valid(std::string_view key)
    {
        std::string plugin;
        std::uint32_t id = 0;
        return Parse(key, plugin, id);
    }

    // "Delphine, Esbern and 3 more" from distinct names (already de-duplicated by the caller), at most three shown.
    inline std::string Users(const std::string* names, std::size_t count, std::size_t total)
    {
        std::string text;
        const std::size_t shown = count < 3 ? count : 3;
        for (std::size_t i = 0; i < shown; ++i) {
            text += (i == 0 ? "" : i + 1 == shown && total <= shown ? " and " : ", ") + names[i];
        }
        if (total > shown) { text += std::format(" and {} more", total - shown); }
        return text;
    }
}
