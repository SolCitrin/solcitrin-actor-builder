// 1.1.0-test19: child voices on any Actor (item 130), own child hair (133), child race names (134). The rules only; that the
// records exist in NPCBuilder.esp is checked by tests/check_child_records_esp.py.
#include "ChildVoices.h"
#include "LookRestore.h"
#include "RaceTable.h"
#include "VoiceCatalog.h"

#include <iostream>
#include <set>
#include <string>

namespace CV = NPCB::ChildVoices;
namespace Voices = NPCB::Voices;
namespace RaceTable = NPCB::RaceTable;

namespace
{
    int failures = 0, checks = 0;
    void Check(bool ok, const std::string& what)
    {
        if (!ok) { std::cout << "FAIL " << what << '\n'; ++failures; }
        ++checks;
    }
}

int main()
{
    // Known by record, never by name.
    Check(CV::IsChildVoiceID(0x013AE8) && CV::IsChildVoiceID(0x013AE9), "both child voices are known");
    Check(!CV::IsChildVoiceID(0x013AE7) && !CV::IsChildVoiceID(0x013AEA) && !CV::IsChildVoiceID(0), "the voices next to them are not");
    int childEntries = 0;
    for (const auto& entry : Voices::catalog) {
        const bool byId = std::string_view(entry.plugin) == "Skyrim.esm" && CV::IsChildVoiceID(entry.formID);
        Check(byId == (entry.group == 3) && byId == Voices::IsChildKey(entry.key), std::string("catalog: ") + std::string(entry.key));
        childEntries += byId ? 1 : 0;
    }
    Check(childEntries == 2 && Voices::Find("MaleChild")->formID == CV::kMale && !Voices::Find("MaleChild")->female &&
        Voices::Find("FemaleChild")->formID == CV::kFemale && Voices::Find("FemaleChild")->female, "one per sex");
    Check(!Voices::IsChildKey("Original") && !Voices::IsChildKey("") && !Voices::IsChildKey("@LoreRim.esp|000801") && !Voices::IsChildKey("zorafairchildvoice"),
        "other keys are no child voice");

    // All 32 cases against the rule written out in words.
    for (int bits = 0; bits < 32; ++bits) {
        const CV::Case c{(bits & 1) != 0, (bits & 2) != 0, (bits & 4) != 0, (bits & 8) != 0, (bits & 16) != 0};
        const auto got = CV::Check(c);
        const bool allowed = !c.childVoice || (!(c.adultScenes && !c.childRace) && !c.spouse && !c.wedding);
        Check((got == CV::Refusal::None) == allowed, "case " + std::to_string(bits));
        Check((std::string(CV::Reason(got)).empty()) == allowed, "a refusal always has a reason, case " + std::to_string(bits));
        // The firm limit: no combination gives an adult a child voice while OStim or SexLab is installed.
        if (c.childVoice && c.adultScenes && !c.childRace) { Check(got == CV::Refusal::AdultScenes, "the firm limit comes first, case " + std::to_string(bits)); }
    }
    Check(CV::HighestRank(CV::CountsAsChild(false, false)) == 4, "an adult with an adult voice can be a Lover");
    Check(CV::HighestRank(CV::CountsAsChild(true, false)) == 3 && CV::HighestRank(CV::CountsAsChild(false, true)) == 3 && CV::HighestRank(CV::CountsAsChild(true, true)) == 3,
        "a child race or a child voice: Ally at most");

    // Own child hair: eleven vanilla records, eleven different copies, nothing else.
    std::set<std::uint32_t> copies;
    int known = 0;
    for (std::uint32_t id = 0; id < 0x60000; ++id) {
        if (const auto own = NPCB::LookRestore::OwnChildHair(id)) { ++known; copies.insert(own); Check(own >= 0x1520 && own <= 0x152A, "copy in range"); }
    }
    Check(known == 11 && copies.size() == 11, "eleven vanilla records, eleven copies");
    for (const auto own : copies) { Check(NPCB::LookRestore::OwnChildHair(own) == 0, "a copy is not swapped again"); }
    Check(NPCB::LookRestore::OwnChildHair(0x051401) == 0 && NPCB::LookRestore::OwnChildHair(0x05162F) == 0, "the child head and eyes stay vanilla");

    Check(RaceTable::ChildLabel("Nord") == "Nord Child" && RaceTable::ChildLabel("Redguard") == "Redguard Child", "child race names");

    std::cout << (failures ? "FAIL " : "PASS ") << checks - failures << '/' << checks << " child voice, hair and name checks\n";
    return failures ? 1 : 0;
}
