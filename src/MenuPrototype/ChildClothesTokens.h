#pragma once
#include <cstdint>
#include <string>

// 1.2.1-test1 (roadmap 167, vault "SCAB - DESIGN-CHILD-CLOTHES-167", section Clothes tokens). Clothes tokens WITHOUT
// adoption: when the player hands a Hearthfire or Prince and the Pauper clothes token to one of Actor Builder's child
// Actors (a trade, a give: the item comes from a container), the controller sets that token's outfit on the child, uses
// up the token and remembers it (NPCBMenuBridge.WearClothesToken). Tokens that come from nowhere (console additem, the
// controller's own AddItem when it gives a token back) and adults are ignored.
namespace RE { class Actor; class BGSOutfit; class TESForm; struct StaticFunctionTag; }

namespace NPCB::ChildClothesTokens
{
    // kDataLoaded: finds the tokens and outfits of the loaded plugins and adds the container-changed watch.
    void DataLoaded();
    // "01".."09" / "06v" for a token outfit, "scab" for Actor Builder's child outfit, "empty" for its empty outfit,
    // "other" for anything else, "none" for no outfit.
    std::string RowOfOutfit(const RE::BGSOutfit* outfit);
    // The clothes tokens this Actor carries: "01:1,06v:2" ("" for none).
    std::string TokenCounts(RE::Actor* actor);
    // The token form of a row ("01".."09", "06v"), the girl's when girl is true; nullptr if its plugin is not loaded.
    RE::TESForm* TokenForm(const std::string& row, bool girl);
    // 1.2.1-test3 (test1 C3 / test2 C5, invisible body after a token): Papyrus native NPCBAppearance.ChildBodyDrawn.
    // 0 = no 3D loaded (nothing to see), 1 = the body slot is drawn, 2 = an item is worn on the body but has no 3D,
    // 3 = nothing worn on the body slot. Logs what it saw with the caller's label.
    std::int32_t ChildBodyDrawn(RE::StaticFunctionTag*, RE::Actor* actor, std::string label);
}
