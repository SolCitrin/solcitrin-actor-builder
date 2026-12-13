#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "LookRestore.h"
#include "ChildShape.h"

// 1.1.0-test22 (item 136): child Actors take the look of the installed child mod. RS Children Overhaul gives the four
// vanilla child races its own head, eyes, brows, hair, face and body skin and child skeleton; Actor Builder's child races
// (NPCBuilder.esp 001510-001513) are copies of the vanilla ones and never saw any of it. At kDataLoaded the DLL compares each
// vanilla child race as the load order leaves it with Actor Builder's copy and takes over a changed look, in memory only.
// The child's face then comes from a starter preset made from those parts (ChildLook.cpp, AppearancePersistence.cpp).
// The text and picture rules are here, without game types, so the native tests cover them.
namespace RE { class TESRace; class BGSHeadPart; class Actor; }

namespace NPCB::ChildLook
{
    struct Part
    {
        std::uint32_t formID = 0;   // runtime FormID
        std::string identifier;     // "Plugin.esp|00ABCD", what RaceMenu looks the part up by
        int type = 0;               // head part type as the game numbers it
    };

    // One of the parts the game's own child races name: child face, mouth, eyes and the six child hairs. A child race that
    // names only these shows the game's parts (or a mod's files behind the same records, as Simple Children does): nothing
    // to take over, Actor Builder's children use the same records.
    inline bool IsGamePart(const std::string& identifier)
    {
        std::string plugin;
        std::uint32_t local = 0;
        if (!LookRestore::SplitFormIdentifier(identifier, plugin, local) || !LookRestore::SameText(plugin, "Skyrim.esm")) { return false; }
        if (local == 0x051401 || local == 0x0511CA || local == 0x0511CB) { return true; }
        return local >= 0x01C22E && local <= 0x01C559 && LookRestore::OwnChildHair(local) != 0;
    }

    // The child starter with these head parts and this skin colour instead of its own. "" when the starter is not the text
    // Actor Builder ships (no part list or no skin colour), or a part is missing.
    inline std::string StarterWith(const std::string& starter, const std::vector<Part>& parts, std::uint32_t rgb)
    {
        if (parts.empty()) { return {}; }
        std::string list = "[";
        for (const auto& p : parts) {
            if (!p.formID || p.identifier.find('|') == std::string::npos || p.identifier.find('"') != std::string::npos ||
                p.identifier.find('\\') != std::string::npos) { return {}; }
            list += std::string(list.size() > 1 ? "," : "") + "\n      {\"formId\": " + std::to_string(p.formID) + ", \"formIdentifier\": \"" +
                p.identifier + "\", \"type\": " + std::to_string(p.type) + "}";
        }
        list += "\n   ]";
        const auto key = starter.find("\"headParts\"");
        const auto open = key == std::string::npos ? std::string::npos : starter.find('[', key);
        const auto close = open == std::string::npos ? std::string::npos : starter.find(']', open);
        if (close == std::string::npos) { return {}; }
        std::string out = starter;
        out.replace(open, close - open + 1, list);
        const auto tint = out.find("\"tintInfo\"");
        const auto color = tint == std::string::npos ? std::string::npos : out.find("\"color\"", tint);
        const auto from = color == std::string::npos ? std::string::npos : out.find_first_not_of(" \t\r\n:", color + 7);
        if (from == std::string::npos || out[from] < '0' || out[from] > '9') { return {}; }
        auto to = from;
        while (to < out.size() && out[to] >= '0' && out[to] <= '9') { ++to; }
        out.replace(from, to - from, std::to_string(0xFF000000u | (rgb & 0xFFFFFFu)));
        return out;
    }

    // The face picture of that starter: one flat skin colour, the same file tools/beast_starters/gen_child_starters.py makes
    // (64 x 64, 32-bit BGRA, mip levels down to 1 x 1).
    inline std::string FlatTint(std::uint32_t rgb)
    {
        constexpr std::uint32_t size = 64;
        std::string out;
        const auto put = [&](std::uint32_t v) { for (int i = 0; i < 4; ++i) { out += static_cast<char>((v >> (8 * i)) & 0xFF); } };
        out += "DDS ";
        for (const std::uint32_t v : {124u, 0x2100Fu, size, size, size * 4, 0u, 7u}) { put(v); }
        for (int i = 0; i < 11; ++i) { put(0); }
        for (const std::uint32_t v : {32u, 0x41u, 0u, 32u, 0x00FF0000u, 0x0000FF00u, 0x000000FFu, 0xFF000000u}) { put(v); }
        put(0x401008u);
        for (int i = 0; i < 4; ++i) { put(0); }
        std::uint32_t pixels = 0;
        for (std::uint32_t s = size; s; s /= 2) { pixels += s * s; }
        for (std::uint32_t i = 0; i < pixels; ++i) { put(0xFF000000u | (rgb & 0xFFFFFFu)); }
        return out;
    }

    // ---- ChildLook.cpp ----
    // The look one of Actor Builder's child races took over, per sex.
    struct Look
    {
        std::vector<Part> parts;
        std::uint32_t rgb = 0; // the child mod's own skin colour for a child of this race and sex
        bool hasSkin = false;  // false: the mod names no sample child, so the starter's colour stays
        // 1.1.0-test24: the child mod's own child shape (ChildShape.h) as the hosts of a RaceMenu sculpt; "" = none found.
        std::string sculpt;
        ChildShape::Verts face; // the finished face it comes from, for the log's check
        std::vector<std::pair<Part, ChildShape::Verts>> finished; // 1.1.0-test26: the same for every part the sculpt moves
    };
    // kDataLoaded, after ChildCombat's forms: takes a changed look over onto Actor Builder's child races.
    void DataLoaded();
    // The look this child race took over, or nullptr (no child mod, or not one of Actor Builder's child races).
    const Look* Of(const RE::TESRace* race, bool female);
    // Is this one of the child mod's face parts? (Its other parts may be shared with adults.)
    bool IsModFace(const RE::BGSHeadPart* part);
    // 1.1.0-test24, for the log: how far the face now drawn on this child is from the child mod's own child. "" = no such look.
    std::string ShapeCheck(RE::Actor* actor);
}
