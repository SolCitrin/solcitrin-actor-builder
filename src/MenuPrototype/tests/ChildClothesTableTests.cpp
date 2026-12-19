// 1.2.1-test1 (roadmap 167): the clothes-token table (ChildClothesTable.h).
#include "ChildClothesTable.h"

#include <iostream>
#include <set>
#include <string>

namespace
{
    namespace T = NPCB::ChildClothesTable;
    int failures = 0;
    void Check(bool ok, const std::string& what)
    {
        std::cout << (ok ? "ok   " : "FAIL ") << what << '\n';
        failures += ok ? 0 : 1;
    }
}

int main()
{
    std::set<std::string> names;
    std::set<std::pair<std::string, std::uint32_t>> tokens, outfits;
    for (const auto& r : T::rows) {
        names.insert(std::string(r.name));
        tokens.insert({std::string(r.tokenPlugin), r.boy});
        tokens.insert({std::string(r.tokenPlugin), r.girl});
        outfits.insert({std::string(r.outfitPlugin), r.outfit});
        Check(T::FindToken(r.tokenPlugin, r.boy) == &r, "boy token of row " + std::string(r.name) + " finds its row");
        Check(T::FindToken(r.tokenPlugin, r.girl) == &r, "girl token of row " + std::string(r.name) + " finds its row");
        Check(T::FindRow(r.name) == &r, "row " + std::string(r.name) + " found by name");
        Check(r.boy != 0 && r.girl != 0 && r.outfit != 0, "row " + std::string(r.name) + " has no empty id");
    }
    Check(names.size() == 10, "10 row names, all different");
    Check(tokens.size() == 20, "20 tokens, all different");
    Check(outfits.size() == 10, "10 outfits, all different");
    Check(T::FindToken(T::kHearthfire, 0x00C742)->outfit == 0x06D92E, "Hearthfire 01 boy token -> Skyrim.esm 06D92E");
    Check(T::FindToken(T::kHearthfire, 0x00D822)->outfitPlugin == T::kHearthfire, "Hearthfire 05 girl token -> a HearthFires.esm outfit");
    Check(T::FindToken(T::kPauper, 0x000D7A)->name == "06v", "Prince and the Pauper 000D7A -> row 06v");
    Check(T::FindToken(T::kSkyrim, 0x00C742) == nullptr, "the same id in another plugin is no token");
    Check(T::FindToken(T::kHearthfire, 0x00D823) == nullptr, "the keyword itself is no token");
    Check(T::FindRow("10") == nullptr, "no row 10");
    std::cout << (failures ? "FAILED " : "PASSED ") << failures << " failure(s)\n";
    return failures ? 1 : 0;
}
