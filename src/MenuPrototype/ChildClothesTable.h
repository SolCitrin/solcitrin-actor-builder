// ChildClothesTable.h - Hearthfire / Prince and the Pauper clothes tokens and the outfit each one dresses a child in.
#pragma once
#include <array>
#include <cstdint>
#include <string_view>

// 1.2.1-test1 (roadmap 167, vault "SCAB - DESIGN-CHILD-CLOTHES-167", section Clothes tokens). A clothes token is a
// MiscObject with keyword BYOHAdoptionClothesKeyword (HearthFires.esm 0x00D823); Hearthfire's adopted children put on
// the matching outfit when the player hands one over. Rows 01-05 are Hearthfire's own (HearthFires.esm / Skyrim.esm),
// 06-09 and 06v Prince and the Pauper's (PrinceandPauper.esp, used only when that plugin is loaded). Form ids are the
// plugin-local ids (no load-order byte). Pure data, no game headers: tests/ChildClothesTableTests.cpp checks it.
namespace NPCB::ChildClothesTable
{
    struct Row
    {
        std::string_view name;         // "01".."09", "06v"
        std::string_view tokenPlugin;
        std::uint32_t boy;             // token "... Clothes (Boy)"
        std::uint32_t girl;            // token "... Clothes (Girl)"
        std::string_view outfitPlugin;
        std::uint32_t outfit;          // OTFT
    };

    inline constexpr std::string_view kHearthfire = "HearthFires.esm";
    inline constexpr std::string_view kSkyrim = "Skyrim.esm";
    inline constexpr std::string_view kPauper = "PrinceandPauper.esp";
    inline constexpr std::uint32_t kTokenKeyword = 0x00D823; // HearthFires.esm BYOHAdoptionClothesKeyword

    inline constexpr std::array<Row, 10> rows{{
        {"01", kHearthfire, 0x00C742, 0x00D821, kSkyrim, 0x06D92E},
        {"02", kHearthfire, 0x00C743, 0x00D81F, kSkyrim, 0x0958AC},
        {"03", kHearthfire, 0x00C744, 0x00D81E, kSkyrim, 0x0958C1},
        {"04", kHearthfire, 0x00C745, 0x00D820, kHearthfire, 0x000C4C},
        {"05", kHearthfire, 0x00C746, 0x00D822, kHearthfire, 0x000C4D},
        {"06", kPauper, 0x000D76, 0x000D71, kPauper, 0x000D62},
        {"06v", kPauper, 0x000D7A, 0x000D75, kPauper, 0x000D66},
        {"07", kPauper, 0x000D77, 0x000D72, kPauper, 0x000D63},
        {"08", kPauper, 0x000D78, 0x000D73, kPauper, 0x000D64},
        {"09", kPauper, 0x000D79, 0x000D74, kPauper, 0x000D65},
    }};

    // The row whose boy or girl token this is, or nullptr.
    constexpr const Row* FindToken(std::string_view plugin, std::uint32_t localId) noexcept
    {
        for (const auto& r : rows) {
            if (r.tokenPlugin == plugin && (r.boy == localId || r.girl == localId)) { return &r; }
        }
        return nullptr;
    }

    // The row with this name ("01".."09", "06v"), or nullptr.
    constexpr const Row* FindRow(std::string_view name) noexcept
    {
        for (const auto& r : rows) {
            if (r.name == name) { return &r; }
        }
        return nullptr;
    }
}
