#include "PrismaProtocol.h"
#include "TintPath.h"
#include "PrismaHandoff.h"
#include "ActionState.h"
#include "RosterState.h"
#include "ClassCatalog.h"
#include "CombatStyleCatalog.h"
#include "SpellCatalog.h"
#include "Behaviour.h"
#include "PendingChanges.h"
#include "NotificationLog.h"
#include "Presets.h"
#include "CopyNpc.h"
#include "VoiceCatalog.h"
#include "Settings.h"
#include "BugReport.h"
#include "ReportZip.h"
#include "Casing.h"
#include "RequiemRules.h"
#include "Hotkey.h"
#include "ExtraKey.h"
#include "VoiceFiles.h"
#include "GreetingRules.h"
#include "LookFingerprint.h"
#include "LookRestore.h"
#include "FollowerRoute.h"
#include "RaceTable.h"
#include "BaseAbilities.h"
#include "ClassCatalog.h"
#include "CombatStyleCatalog.h"
#include "VoiceCatalog.h"
#include "QsoTheme.h"
#include "AtomicFile.h" // 0.7.126 (includes windows.h with NOMINMAX; last of the project headers)
#undef far  // windows.h's old 16-bit macros; the tests below use these as names
#undef near
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <source_location>

int main()
{
    int checks = 0;
    const auto check = [&](bool ok, std::source_location at = std::source_location::current()) { ++checks; if (!ok) { throw std::runtime_error("Prisma protocol assertion " + std::to_string(checks) + " (line " + std::to_string(at.line()) + ")"); } };
    try {
        using namespace NPCB;
        using namespace Prisma::Protocol;
        check(Appearance::NormalizeTintPath("data\\TEXTURES\\actors\\character\\FaceGenData\\FaceTint\\NPCBuilder.esp\\00000801.dds") ==
            std::optional<std::string>("TEXTURES\\actors\\character\\FaceGenData\\FaceTint\\NPCBuilder.esp\\00000801.dds"));
        check(Appearance::NormalizeTintPath("Textures/NPA/tint/actor.dds") == std::optional<std::string>("Textures\\NPA\\tint\\actor.dds"));
        check(Appearance::NormalizeTintPath("DATA/Textures/face.DDS").has_value());
        // 0.7.26: FaceGen tint fallback path for full LoreRim heads without a live tint.
        check(Appearance::NormalizeTintPath("textures/actors/character/facegendata/facetint/npcbuilder.esp/00000812.dds") ==
            std::optional<std::string>("textures\\actors\\character\\facegendata\\facetint\\npcbuilder.esp\\00000812.dds"));
        check(!Appearance::NormalizeTintPath("Data\\Data\\Textures\\face.dds"));
        check(!Appearance::NormalizeTintPath("C:\\Textures\\face.dds"));
        check(!Appearance::NormalizeTintPath("\\\\server\\Textures\\face.dds"));
        check(!Appearance::NormalizeTintPath("Textures\\..\\face.dds"));
        check(!Appearance::NormalizeTintPath("Textures\\\\face.dds"));
        check(!Appearance::NormalizeTintPath("Textures\\face.nif"));
        check(!Appearance::NormalizeTintPath(""));
        std::atomic<bool> handoff{false};
        for (int cycle = 0; cycle < 5; ++cycle) {
            handoff.store(true);
            check(!Prisma::TakeHandoff(handoff, 3));
            check(handoff.load());
            check(Prisma::TakeHandoff(handoff, 4));
            check(!Prisma::TakeHandoff(handoff, 4));
            check(!Prisma::TakeHandoff(handoff, 2));
        }
        handoff.store(true);
        check(Prisma::TakeHandoff(handoff, 2));
        check(!Prisma::TakeHandoff(handoff, 4));
        check(!Parse(""));
        check(!Parse("0|0|poll|-1"));
        check(!Parse("0|0|arbitrary|-1|"));
        check(!Parse("-1|0|poll|-1|"));
        check(!Parse("1x|0|poll|-1|"));
        check(!Parse("0|0|deploy|20|"));
        check(!Parse("0|0|recall|-1|"));
        check(!Parse("0|0|poll|0|"));
        check(Parse("0|0|uninstall|-1|") && !Parse("0|0|uninstall|0|") && !Parse("0|0|uninstall|-1|x")); // 0.7.120
        check(!Parse("0|0|close|-1|injected"));
        check(!Parse(std::string(513, 'x')));
        const auto rename = Parse("3|7|rename|19|Aria | 'Vale' \\");
        check(rename.has_value());
        check(rename->text == "Aria | 'Vale' \\");
        check(Matches(*rename, 3, 7));
        check(!Matches(*rename, 4, 7));
        check(!Matches(*rename, 3, 8));
        check(Quote("A\"\\\n\t") == "\"A\\\"\\\\\\u000a\\u0009\"");
        check(Quote("<script>é</script>") == "\"<script>é</script>\"");
        check(CanMove("Backstage", false));
        check(CanMove("DEPLOYED", true));
        check(!CanMove("Retired", true));
        check(CanMove("Backstage", true));
        check(!CanMove("Unavailable", false));
        Startup::Reset(true);
        Startup::status.store(Startup::Status::Ready);
        std::vector<std::string> roster(40, "Backstage");
        check(Roster::Publish(roster, Startup::generation.load()));
        Actions::Select(0, 2, "NPC");
        check(!Actions::Confirm("   "));
        check(!Actions::Confirm("bad\nname"));
        check(!Actions::Confirm(std::string(65, 'x')));
        check(Actions::Confirm("Aria | 'Vale'"));
        check(!Actions::Available());
        check(!Actions::Confirm("duplicate"));
        const auto request = Actions::TakeOnClose();
        check(request && request->newName == "Aria | 'Vale'");
        check(!Actions::TakeOnClose());
        Actions::Select(0, 0, "NPC");
        check(!Actions::TakeOnClose());
        // 0.7.94: action 11 (keep look, 0.7.80) is gone: no button sent it after 0.7.81.
        Actions::Select(12, 11, "Nysteri");
        check(!Actions::Selected() && !Actions::Confirm() && !Actions::TakeOnClose());
        // 0.7.88: action 12 = the follower router's command (recruit / wait / follow / dismiss); there is no action 13.
        Actions::Select(0, 12, "NPC");
        check(!Actions::Confirm("") && Actions::Selected().has_value()); // a bad command keeps the selection
        check(!Actions::Confirm("trade"));
        check(Actions::Confirm("wait"));
        const auto routed = Actions::TakeOnClose();
        check(routed && routed->slot == 0 && routed->action == 12 && routed->newName == "wait");
        Actions::Select(0, 15, "NPC");
        check(!Actions::Selected()); // no action 15
        // 1.2.1-test1 (roadmap 167): action 14 = Reset Clothes (no text).
        Actions::Select(3, 14, "NPC");
        check(!Actions::Confirm("x") && Actions::Selected().has_value());
        check(Actions::Confirm(""));
        const auto clothes = Actions::TakeOnClose();
        check(clothes && clothes->slot == 3 && clothes->action == 14 && clothes->newName.empty());
        // 0.7.120: action 13 = Prepare to uninstall (no text).
        Actions::Select(0, 13, "Actor Builder");
        check(!Actions::Confirm("x") && Actions::Selected().has_value());
        check(Actions::Confirm());
        const auto uninstall = Actions::TakeOnClose();
        check(uninstall && uninstall->action == 13 && uninstall->newName.empty());
        Actions::Select(0, 1, "NPC");
        check(Actions::Confirm());
        Startup::Reset(true);
        check(!Actions::TakeOnClose());
        check(!Roster::Read().available);
        check(Parse("1|4|race|0|Breton").has_value());
        check(!Parse("1|4|race|20|Nord"));
        Startup::status.store(Startup::Status::Ready);
        Actions::Select(0, 3, "NPC");
        check(!Actions::Confirm("WerewolfBeastRace"));
        check(!Actions::Confirm("KhajiitRaceVampire")); // an editor ID, not a menu key
        check(!Actions::Confirm("CustomRace"));
        check(!Actions::Confirm("Nord|injected"));
        check(!Actions::Confirm("nordvampire")); // exact spelling only
        check(Actions::Confirm("NordVampire"));     // 0.7.95: the vampire races are menu races
        const auto vampireRequest = Actions::TakeOnClose();
        check(vampireRequest && vampireRequest->action == 3 && vampireRequest->newName == "NordVampire" && !vampireRequest->keepFace);
        Actions::Select(0, 3, "NPC");
        check(Actions::Confirm("Breton"));
        const auto raceRequest = Actions::TakeOnClose();
        check(raceRequest && raceRequest->action == 3 && raceRequest->newName == "Breton" && !raceRequest->keepFace);
        // 0.7.9: "+keep" suffix = keep current face; the race itself still validated.
        check(Parse("1|4|race|0|DarkElf+keep").has_value());
        Actions::Select(0, 3, "NPC");
        check(!Actions::Confirm("+keep"));
        check(!Actions::Confirm("Werewolf+keep"));
        check(!Actions::Confirm("DarkElf+keep+keep"));
        check(Actions::Confirm("DarkElf+keep"));
        const auto keepRequest = Actions::TakeOnClose();
        check(keepRequest && keepRequest->newName == "DarkElf" && keepRequest->keepFace);
        check(!Actions::TakeOnClose());
        // 0.7.101: "+noface" (Remove the vampire face) after the race (and "+keep"), only on a human, elf or orc vampire race.
        {
            std::string splitRace;
            bool splitKeep = false, splitFace = false;
            check(Actions::SplitRace("NordVampire+keep+noface", splitRace, splitKeep, splitFace) && splitRace == "NordVampire" && splitKeep && splitFace);
            check(Actions::SplitRace("DarkElfVampire+noface", splitRace, splitKeep, splitFace) && splitRace == "DarkElfVampire" && !splitKeep && splitFace);
            check(Actions::SplitRace("Breton", splitRace, splitKeep, splitFace) && splitRace == "Breton" && !splitKeep && !splitFace);
            check(!Actions::SplitRace("Nord+noface", splitRace, splitKeep, splitFace) && !Actions::SplitRace("KhajiitVampire+noface", splitRace, splitKeep, splitFace));
            check(!Actions::SplitRace("NordVampire+noface+keep", splitRace, splitKeep, splitFace) && !Actions::SplitRace("+noface", splitRace, splitKeep, splitFace));
            // 1.0.1-test7: the race window's child races ("NordChild"); never with +keep or +noface; not a normal race key.
            check(Actions::SplitRace("NordChild", splitRace, splitKeep, splitFace) && splitRace == "NordChild" && !splitKeep && !splitFace);
            check(Actions::SplitRace("BretonChild", splitRace, splitKeep, splitFace) && RaceTable::ChildPeople("BretonChild") == "Breton");
            check(!Actions::SplitRace("NordChild+keep", splitRace, splitKeep, splitFace) && !Actions::SplitRace("NordChild+noface", splitRace, splitKeep, splitFace));
            check(!Actions::SplitRace("OrcChild", splitRace, splitKeep, splitFace) && !Actions::SplitRace("Child", splitRace, splitKeep, splitFace) && !RaceTable::ValidKey("NordChild"));
            check(!Actions::SplitRace("NordVampire+noface+noface", splitRace, splitKeep, splitFace));
        }
        check(Parse("1|4|race|0|OrcVampire+keep+noface").has_value());
        Actions::Select(0, 3, "NPC");
        check(!Actions::Confirm("ArgonianVampire+noface"));
        check(Actions::Confirm("OrcVampire+keep+noface"));
        const auto faceRequest = Actions::TakeOnClose();
        check(faceRequest && faceRequest->newName == "OrcVampire" && faceRequest->keepFace && faceRequest->noVampireFace);
        Actions::Select(0, 3, "NPC");
        check(Actions::Confirm("OrcVampire"));
        const auto plainRequest = Actions::TakeOnClose();
        check(plainRequest && !plainRequest->noVampireFace && !plainRequest->keepFace);
        // 0.7.101: the NPC page switch, "vampireface" with "0" / "1" for one slot.
        check(Parse("1|4|vampireface|5|1").has_value() && Parse("1|4|vampireface|5|0").has_value());
        check(!Parse("1|4|vampireface|5|") && !Parse("1|4|vampireface|-1|1") && !Parse("1|4|vampireface|20|1"));
        // 1.0.1-test7: the Follower page's "Child can fight" switch, "childfight" with "0" / "1" for one slot.
        check(Parse("1|4|childfight|5|1").has_value() && Parse("1|4|childfight|5|0").has_value());
        check(!Parse("1|4|childfight|5|") && !Parse("1|4|childfight|-1|1") && !Parse("1|4|childfight|20|1"));
        for (const auto* key : {"Breton", "DarkElf", "HighElf", "Imperial", "Nord", "Orc", "Redguard", "WoodElf",
                 "Argonian", "Khajiit"}) {
            check(Actions::ValidRace(key));
        }
        // 0.7.5 reset: slot-bound verb, no free text, queues action 4 only.
        check(Parse("1|4|reset|3|").has_value());
        check(!Parse("1|4|reset|20|"));
        check(!Parse("1|4|reset|-1|"));
        check(!Parse("1|4|reset|3|Nord"));
        Actions::Select(3, 4, "NPC");
        check(!Actions::Confirm("anything"));
        check(Actions::Confirm());
        const auto resetRequest = Actions::TakeOnClose();
        check(resetRequest && resetRequest->action == 4 && resetRequest->slot == 3 && resetRequest->newName.empty());
        check(!Actions::TakeOnClose());
        // 0.7.11 voice: slot-bound verb with a catalog key or "Original", action 5.
        check(Parse("1|4|voice|0|MaleNord").has_value());
        check(Parse("1|4|voice|19|Original").has_value());
        check(!Parse("1|4|voice|20|MaleNord"));
        check(!Parse("1|4|voice|-1|MaleNord"));
        Actions::Select(2, 5, "NPC");
        check(Actions::Selected().has_value());
        check(!Actions::Confirm());
        check(!Actions::Confirm("MaleUniqueUlfric"));
        check(!Actions::Confirm("malenord"));
        check(!Actions::Confirm("MaleNord "));
        check(Actions::Confirm("DLC2FemaleDarkElfCommoner"));
        const auto voiceRequest = Actions::TakeOnClose();
        check(voiceRequest && voiceRequest->action == 5 && voiceRequest->slot == 2 && voiceRequest->newName == "DLC2FemaleDarkElfCommoner");
        Actions::Select(2, 5, "NPC");
        check(Actions::Confirm("Original"));
        const auto originalRequest = Actions::TakeOnClose();
        check(originalRequest && originalRequest->newName == "Original");
        std::size_t female = 0;
        int groups[4] = {};
        for (const auto& entry : Voices::catalog) {
            check(Voices::Find(entry.key) == &entry);
            female += entry.female ? 1 : 0;
            check(entry.group >= 0 && entry.group <= 3);
            ++groups[entry.group];
        }
        check(female == 20 && Voices::catalog.size() - female == 29);
        check(groups[0] == 17 && groups[2] == 2 && groups[3] == 2); // 1.1.0-test19: 3 = child voices
        // 0.7.12 social: "F<0|1>M<0|1>R<-4..4>", action 6.
        check(Parse("1|4|social|5|F1M0R1").has_value());
        check(Parse("1|4|social|5|F0M1R-4").has_value());
        check(!Parse("1|4|social|20|F1M0R1"));
        {
            bool f = false, m = true;
            int r = 9;
            check(Actions::ParseSocial("F1M0R3", f, m, r) && f && !m && r == 3);
            check(Actions::ParseSocial("F0M1R-2", f, m, r) && !f && m && r == -2);
            for (const auto* bad : {"", "F1M0R5", "F1M0R-5", "F2M0R1", "F1M0R-0", "F1M0R1x", "f1m0r1", "F1M0X1", "F1M0R--1", "F1M0R"}) {
                check(!Actions::ParseSocial(bad, f, m, r));
            }
        }
        Actions::Select(5, 6, "NPC");
        check(!Actions::Confirm("F1M0R9"));
        check(Actions::Confirm("F1M1R-1"));
        const auto socialRequest = Actions::TakeOnClose();
        check(socialRequest && socialRequest->action == 6 && socialRequest->slot == 5 && socialRequest->newName == "F1M1R-1");
        // 0.7.14 combat style: slot-bound verb with a catalog key or "Original", action 7.
        check(Parse("1|4|combatstyle|0|Mage").has_value());
        check(Parse("1|4|combatstyle|19|Original").has_value());
        check(!Parse("1|4|combatstyle|20|Mage"));
        check(!Parse("1|4|combatstyle|-1|Mage"));
        Actions::Select(4, 7, "NPC");
        check(!Actions::Confirm());
        check(!Actions::Confirm("csDragon"));
        check(!Actions::Confirm("mage"));
        check(!Actions::Confirm("Mage "));
        check(Actions::Confirm("DualWielder"));
        const auto styleRequest = Actions::TakeOnClose();
        check(styleRequest && styleRequest->action == 7 && styleRequest->slot == 4 && styleRequest->newName == "DualWielder");
        Actions::Select(4, 7, "NPC");
        check(Actions::Confirm("Original"));
        check(Actions::TakeOnClose()->newName == "Original");
        int styleGroups[2] = {};
        for (const auto& entry : CombatStyles::catalog) {
            check(CombatStyles::Find(entry.key) == &entry);
            check(entry.group == 0 || entry.group == 1);
            ++styleGroups[entry.group];
        }
        check(styleGroups[0] == 11 && styleGroups[1] == 5);
        // 0.7.15 class: verb "class", action 8, catalog key or "Original".
        check(Parse("1|4|class|0|DestructionMage").has_value());
        check(Parse("1|4|class|19|Original").has_value());
        check(!Parse("1|4|class|20|Mage"));
        Actions::Select(6, 8, "NPC");
        check(!Actions::Confirm("Barbarian2"));
        check(!Actions::Confirm("destructionmage"));
        check(Actions::Confirm("Necromancer"));
        const auto classRequest = Actions::TakeOnClose();
        check(classRequest && classRequest->action == 8 && classRequest->slot == 6 && classRequest->newName == "Necromancer");
        for (const auto& entry : Classes::catalog) { check(Classes::Find(entry.key) == &entry); }
        check(Classes::catalog.size() == 19 && Classes::Valid("Original"));
        {
            // Formula vs the CK-calculated DNAM of vanilla NPCs (Skyrim.esm).
            // Ysolda: level 4 Nord, class Citizen, no offsets.
            const std::array<std::uint8_t, 18> citizen{2, 0, 2, 0, 3, 0, 2, 0, 0, 2, 3, 2, 0, 0, 0, 0, 0, 3};
            std::array<int, 18> nord{};
            nord[1] = 10; nord[0] = 5; nord[3] = 5; nord[4] = 5; nord[11] = 5; nord[6] = 5;
            const auto ysolda = Classes::Compute(4, citizen, {1, 1, 1}, nord, {50.f, 50.f, 50.f}, {0, 0, 0});
            const int dnam[21] = {22, 25, 17, 20, 24, 15, 22, 15, 15, 18, 19, 23, 15, 15, 15, 15, 15, 19, 75, 60, 60};
            for (int i = 0; i < 21; ++i) { check(ysolda[i] == static_cast<float>(dnam[i])); }
            // EncDremoraWarlock05: level 36, CombatMageDestruction, magicka offset 100: attributes exact.
            const auto* mage = Classes::Find("DestructionMage");
            check(mage != nullptr);
            const auto dremora = Classes::Compute(36, mage->skills, mage->attributes, {}, {50.f, 50.f, 50.f}, {0, 100, 0});
            check(dremora[18] == 342.f && dremora[19] == 383.f && dremora[20] == 50.f);
            // Its DNAM skills: Sneak 66, Alteration 66, Conjuration 41, Destruction 91, Restoration 91.
            check(dremora[9] == 66.f && dremora[12] == 66.f && dremora[13] == 41.f && dremora[14] == 91.f && dremora[16] == 91.f);
            // EncDremoraWarlock06: level 46, Destruction/Restoration capped at 100; the capped excess is
            // re-shared equally (game DNAM: Sneak 84, Alteration 84, Conjuration 51; health 425, magicka 450).
            const auto capped = Classes::Compute(46, mage->skills, mage->attributes, {}, {50.f, 50.f, 50.f}, {0, 100, 0});
            check(capped[9] == 84.f && capped[12] == 84.f && capped[13] == 51.f && capped[14] == 100.f && capped[16] == 100.f);
            check(capped[18] == 425.f && capped[19] == 450.f && capped[20] == 50.f);
            // 0.7.18: full LoreRim game settings (iAVDSkillStart 10, iAVDhmsLevelUp 5, fNPCHealthLevelBonus 2):
            // Barbarian level 5 Nord with NPCB offsets 50/50/50 (values from tools/test_class_catalog.py compute).
            const auto* barbarian = Classes::Find("Barbarian");
            check(barbarian != nullptr);
            const Classes::Settings lorerim{10, 8, 5, 2.f};
            const auto lr = Classes::Compute(5, barbarian->skills, barbarian->attributes, nord, {50.f, 50.f, 50.f}, {50, 50, 50}, lorerim);
            const int lrExpected[21] = {18, 28, 16, 21, 15, 10, 24, 10, 10, 10, 10, 15, 10, 10, 10, 10, 10, 10, 121, 100, 107};
            for (int i = 0; i < 21; ++i) { check(lr[i] == static_cast<float>(lrExpected[i])); }
            const auto vanilla = Classes::Compute(5, barbarian->skills, barbarian->attributes, nord, {50.f, 50.f, 50.f}, {50, 50, 50});
            check(vanilla[18] == 146.f && vanilla[19] == 100.f && vanilla[20] == 114.f && vanilla[1] == 33.f); // in-game 2026-11-07
            // Level 1: nothing distributed.
            const auto fresh = Classes::Compute(1, mage->skills, mage->attributes, nord, {50.f, 50.f, 50.f}, {0, 50, 0});
            check(fresh[14] == 15.f && fresh[1] == 25.f && fresh[18] == 50.f && fresh[19] == 100.f);
        }
        {
            // 0.7.22/0.7.23 behaviour: instant personality ("A2"), pending survival ("3"), revive.
            const auto personality = Parse("1|2|personality|17|A2");
            check(personality && personality->verb == "personality" && personality->slot == 17 && personality->text == "A2");
            check(Parse("1|2|survival|17|3").has_value() && !Parse("1|2|survival|20|3") && !Parse("1|2|personality|-1|A1"));
            check(!Parse("1|2|behaviour|17|P3A2C3M0S2"));
            check(Parse("1|2|revive|0|").has_value() && !Parse("1|2|revive|0|x") && !Parse("1|2|revive|20|"));
            // 1.2.1-test1 (roadmap 167): Reset Clothes, a slot and no text, like revive.
            check(Parse("1|2|resetclothes|19|").has_value() && !Parse("1|2|resetclothes|0|x") && !Parse("1|2|resetclothes|20|") && !Parse("1|2|resetclothes|-1|"));
            char field = 0;
            int value = -1;
            check(Behaviour::ParsePersonality("A3", field, value) && field == 'A' && value == 3);
            check(Behaviour::ParsePersonality("C4", field, value) && field == 'C' && value == 4);
            check(Behaviour::ParsePersonality("M0", field, value) && field == 'M' && value == 0);
            check(Behaviour::ParsePersonality("S2", field, value) && field == 'S' && value == 2);
            for (const auto* bad : {"", "A4", "C5", "M4", "S3", "X1", "a1", "A", "A12", "A-", "P1"}) {
                check(!Behaviour::ParsePersonality(bad, field, value));
            }
            int survival = 0;
            check(Behaviour::ParseSurvival("1", survival) && survival == 1 && Behaviour::ParseSurvival("3", survival) && survival == 3);
            for (const auto* bad : {"", "0", "4", "12", "x"}) { check(!Behaviour::ParseSurvival(bad, survival)); }
            // 0.7.36 leftover essential base flag: only NPCB's own, never SFF's, never when NPCB cannot tell.
            check(Behaviour::LeftoverEssentialVerdict(true, true, true, false, false) == 1);
            check(Behaviour::LeftoverEssentialVerdict(true, true, true, false, true) == 0);
            check(Behaviour::LeftoverEssentialVerdict(true, true, true, true, false) == 0);
            check(Behaviour::LeftoverEssentialVerdict(true, true, false, false, false) == 0);
            check(Behaviour::LeftoverEssentialVerdict(false, true, true, false, false) == -1);
            check(Behaviour::LeftoverEssentialVerdict(true, false, true, false, false) == -1);
        }
        {
            // 0.7.19 spells: protocol verbs and catalog helpers.
            const auto teach = Parse("1|2|teachspell|18|0001C789");
            check(teach && teach->verb == "teachspell" && teach->slot == 18 && teach->text == "0001C789");
            check(Parse("1|2|removespell|0|00012FCD").has_value());
            // 0.7.20: read-only cost request, slot only.
            check(Parse("1|2|spellcosts|18|").has_value() && !Parse("1|2|spellcosts|18|x") && !Parse("1|2|spellcosts|-1|"));
            check(!Parse("1|2|teachspell|-1|0001C789") && !Parse("1|2|teachspell|20|0001C789"));
            std::uint32_t id = 0;
            check(SpellCatalog::ParseFormID("0001C789", id) && id == 0x1C789);
            check(SpellCatalog::ParseFormID("fe00a801", id) && id == 0xFE00A801);
            check(!SpellCatalog::ParseFormID("1C789", id) && !SpellCatalog::ParseFormID("0001C78G", id) &&
                !SpellCatalog::ParseFormID("00000000", id) && !SpellCatalog::ParseFormID("0x01C789", id) &&
                !SpellCatalog::ParseFormID("", id) && !SpellCatalog::ParseFormID("0001C7891", id));
            // Flames' MGEF text, Fireball, unknown tags dropped, case-insensitive tags, unterminated tag kept.
            check(SpellCatalog::Describe("A gout of fire that does <mag> points per second.", 8.f, 0, 0) ==
                "A gout of fire that does 8 points per second.");
            check(SpellCatalog::Describe("<Mag> damage in a <area> foot radius for <dur> s.", 39.6f, 5, 15) ==
                "40 damage in a 15 foot radius for 5 s.");
            check(SpellCatalog::Describe("Heals <global=x> <mag> points.", 10.f, 0, 0) == "Heals 10 points.");
            check(SpellCatalog::Describe("a < b", 1.f, 0, 0) == "a < b");
            check(SpellCatalog::Describe("", 1.f, 0, 0).empty());
            check(SpellCatalog::LevelName(0) == "Novice" && SpellCatalog::LevelName(25) == "Apprentice" &&
                SpellCatalog::LevelName(50) == "Adept" && SpellCatalog::LevelName(75) == "Expert" && SpellCatalog::LevelName(100) == "Master");
            check(SpellCatalog::SchoolName(20) == "Destruction" && SpellCatalog::SchoolName(18) == "Alteration" &&
                SpellCatalog::SchoolName(22) == "Restoration" && SpellCatalog::SchoolName(-1) == "Other");
            check(SpellCatalog::AiUnlikely(20) && SpellCatalog::AiUnlikely(25) && SpellCatalog::AiUnlikely(19) &&
                !SpellCatalog::AiUnlikely(0) && !SpellCatalog::AiUnlikely(18) && !SpellCatalog::AiUnlikely(12));
            // 0.7.65 spell types: (archetype, primary AV, resist AV, hostile, detrimental).
            {
                namespace C = SpellCatalog;
                check(C::EffectTypes(0, 24, 41, true, true) == C::kFire && C::EffectTypes(0, 24, 43, true, true) == C::kFrost &&
                    C::EffectTypes(0, 24, 42, true, true) == C::kShock && C::EffectTypes(0, 24, 44, true, true) == C::kDamage);
                check(C::EffectTypes(4, 24, -1, true, true) == C::kDamage && C::EffectTypes(1, -1, -1, true, false) == C::kDamage);
                check(C::EffectTypes(0, 24, -1, false, false) == C::kHealing && C::EffectTypes(0, 25, -1, false, false) == C::kHealing &&
                    C::EffectTypes(29, -1, -1, false, false) == C::kHealing && C::EffectTypes(34, 24, -1, false, false) == C::kBuff);
                check(C::EffectTypes(18, -1, -1, false, false) == C::kSummon && C::EffectTypes(17, -1, -1, false, false) == C::kSummon &&
                    C::EffectTypes(22, -1, -1, true, false) == C::kSummon);
                check(C::EffectTypes(0, 63, -1, false, false) == C::kWard && C::EffectTypes(0, 39, -1, false, false) == C::kBuff &&
                    C::EffectTypes(11, -1, -1, false, false) == C::kBuff);
                check(C::EffectTypes(6, -1, -1, true, false) == C::kControl && C::EffectTypes(7, -1, -1, true, false) == C::kControl &&
                    C::EffectTypes(21, -1, -1, true, false) == C::kControl && C::EffectTypes(9, -1, -1, true, false) == C::kControl);
                // 0.7.90 fix A: Stagger is not a control type (Utility, which Tidy drops beside any other type).
                check(C::EffectTypes(33, -1, -1, true, false) == C::kUtility && C::EffectTypes(33, -1, 42, true, true) == C::kUtility);
                check(C::EffectTypes(12, -1, -1, false, false) == C::kUtility && C::EffectTypes(20, -1, -1, false, false) == C::kUtility &&
                    C::EffectTypes(1, -1, -1, false, false) == C::kUtility && C::EffectTypes(-1, -1, -1, false, false) == C::kUtility);
                check(C::EffectTypes(35, -1, -1, false, false) == C::kBuff && C::EffectTypes(40, -1, 41, false, false) == C::kFire);
                // 0.7.79 modded spell types (docs/DESIGN-SPELL-TYPES.md A + B), the records' facts from the research.
                using F = C::EffectFacts;
                const auto facts = [](int archetype, int primary, int resist, bool hostile, bool detrimental, bool hidden, int keywords) {
                    return F{C::EffectTypes(archetype, primary, resist, hostile, detrimental), archetype, primary, resist, hostile, hidden, keywords};
                };
                const auto types = [](std::initializer_list<F> list) { return C::SpellTypes(std::vector<F>(list)); };
                check(C::KeywordTypes(C::kKwDamageFrost, false) == C::kFrost && C::KeywordTypes(C::kKwDamageFire | C::kKwDamageShock, true) == (C::kFire | C::kShock));
                check(C::KeywordTypes(C::kKwInfluenceFrenzy, false) == C::kControl && C::KeywordTypes(C::kKwTurnUndead, false) == C::kControl &&
                    C::KeywordTypes(C::kKwInfluence, true) == C::kControl && C::KeywordTypes(C::kKwInfluence, false) == 0); // Rally: not control
                check(C::KeywordTypes(C::kKwRestoreHealth, false) == C::kHealing && C::KeywordTypes(C::kKwSummonFamiliar, false) == C::kSummon && C::KeywordTypes(0, true) == 0);
                check(C::RuleTypes(C::kUtility, 1, 43) == C::kFrost && C::RuleTypes(C::kDamage, 0, 41) == C::kFire && C::RuleTypes(C::kBuff, 0, 43) == C::kBuff &&
                    C::RuleTypes(C::kUtility, 12, 43) == C::kUtility && C::RuleTypes(C::kUtility, 1, -1) == C::kUtility);
                check(C::DummyEffect(5, 60) && C::DummyEffect(0, 61) && !C::DummyEffect(5, 24) && !C::DummyEffect(1, 60));
                check(C::Tidy(C::kUtility | C::kSummon) == C::kSummon && C::Tidy(C::kUtility) == C::kUtility && C::Tidy(0) == C::kUtility);
                // Frozen Orb: Script, Resist Frost, MagicDamageFrost, not Hostile -> Frost (was Utility).
                check(types({facts(1, -1, 43, false, false, false, C::kKwDamageFrost)}) == C::kFrost);
                check(types({facts(1, -1, 43, false, false, false, 0)}) == C::kFrost); // option A alone already gets it
                // Frenzy Rune: Peak Value Modifier on Fame, Hostile, MagicInfluenceFrenzy + a description-only Script effect -> control only.
                check(types({facts(5, 60, -1, true, true, false, C::kKwInfluenceFrenzy), facts(1, -1, -1, false, false, false, 0)}) == C::kControl);
                // Requiem's Calm: dummy Fame effect with MagicInfluenceCharm -> control (was damage + utility).
                check(types({facts(5, 60, -1, true, true, false, C::kKwInfluenceCharm), facts(1, -1, -1, false, false, false, 0)}) == C::kControl);
                // A dummy with no keyword keeps what it showed (no empty type).
                check(types({facts(5, 60, -1, true, true, false, 0)}) == C::kDamage);
                // Biorhythm: self Script effect, no resist, no vanilla keyword -> stays Utility.
                check(types({facts(1, -1, -1, false, false, false, 0)}) == C::kUtility);
                // Reanimate: summon + description-only Script -> Summon (stray Utility dropped).
                check(types({facts(22, -1, -1, true, false, false, 0), facts(1, -1, -1, false, false, false, 0)}) == C::kSummon);
                // Apocalypse summon / heal typed Utility today: the keyword decides.
                check(types({facts(1, -1, -1, false, false, false, C::kKwSummonUndead)}) == C::kSummon && types({facts(1, -1, -1, false, false, false, C::kKwRestoreHealth)}) == C::kHealing);
                // Hidden effects: keywords count, their rule types don't; MagicParalysis-style extras are not in the table.
                check(types({facts(0, 24, 43, true, true, false, 0), facts(21, -1, -1, true, false, true, 0)}) == C::kFrost);
                check(types({facts(1, -1, -1, false, false, false, 0), facts(1, -1, -1, false, false, true, C::kKwDamageShock)}) == C::kShock);
                // An ally buff with plain MagicInfluence (Rally, Courage) stays a buff.
                check(types({facts(37, -1, -1, false, false, false, C::kKwInfluence)}) == C::kBuff);
                // Hailstone: hostile frost damage with a Requiem extra -> Frost, never control.
                check(types({facts(0, 24, 43, true, true, false, C::kKwDamageFrost)}) == C::kFrost);
                check(C::kKeywordForms[0] == 0x01CEAD && C::kKeywordForms[7] == 0x0C44B6 && C::kKeywordForms[13] == 0x1091CF);
                // 0.7.90 fixes A + B + C (user 2026-11-25), records' facts from tools/spell-type-scan.py --show.
                // B: a hidden effect's keywords add no control type; its element keywords still count.
                check(C::EffectKeywordTypes(C::kKwInfluenceFear | C::kKwInfluence, true, true, -1) == 0 &&
                    C::EffectKeywordTypes(C::kKwInfluenceFear, true, false, -1) == C::kControl &&
                    C::EffectKeywordTypes(C::kKwDamageShock, true, true, 42) == C::kShock);
                // C: a resistance wins: an element keyword counts only when it agrees; Magic Resist = no element.
                check(C::EffectKeywordTypes(C::kKwDamageFrost, true, false, 44) == 0 && C::EffectKeywordTypes(C::kKwDamageShock, true, false, 43) == 0 &&
                    C::EffectKeywordTypes(C::kKwDamageShock, true, false, 42) == C::kShock && C::EffectKeywordTypes(C::kKwDamageShock, true, false, -1) == C::kShock &&
                    C::EffectKeywordTypes(C::kKwDamageFire | C::kKwInfluenceFrenzy, true, false, 44) == C::kControl);
                // Unbounded Flames: visible fire damage + Requiem's hidden Fear (MagicInfluenceFear) -> Fire only (was Fire + control).
                check(types({facts(0, 24, 41, true, true, false, C::kKwDamageFire), facts(7, 1, -1, true, false, true, C::kKwInfluenceFear | C::kKwInfluence)}) == C::kFire);
                // Thundercrack: shock damage + visible "Thunderstruck" Stagger (resist shock) + Requiem's hidden stagger -> Shock (was Shock + control).
                check(types({facts(5, 24, 42, true, true, false, C::kKwDamageShock), facts(33, -1, 42, true, false, false, 0), facts(33, -1, -1, false, false, true, 0)}) == C::kShock);
                // Lightning Cascade: a Stagger effect resisted by Resist Shock with MagicDamageShock -> Shock (was Shock + control).
                check(types({facts(33, -1, 42, true, true, false, C::kKwDamageShock)}) == C::kShock);
                // Expel Shade: absorb resisted by Magic Resist with an author's MagicDamageFrost keyword -> Damage (was Frost + Damage).
                check(types({facts(4, 24, 44, true, true, false, C::kKwDamageFrost)}) == C::kDamage);
                // Encase In Nightmare: plain damage, no resistance, MagicDamageShock -> the keyword still counts.
                check(types({facts(0, 24, -1, true, true, false, C::kKwDamageShock)}) == (C::kShock | C::kDamage));
                // Aura of Dark Dreams-style: visible frost damage + visible fear -> Frost + control stay.
                check(types({facts(0, 24, 43, true, true, false, C::kKwDamageFrost), facts(7, 1, -1, true, false, false, C::kKwInfluenceFear)}) == (C::kFrost | C::kControl));
                // Sparks: Requiem's hidden "taper" effect (Fame, Resist Frost, MagicDamageShock) adds no Frost.
                check(types({facts(0, 24, 42, true, true, false, C::kKwDamageShock), facts(0, 60, 43, true, true, true, C::kKwDamageShock)}) == C::kShock);
                // 0.7.91 (user's choice on 0.7.90's side effects), records' facts from tools/spell-type-scan.py --show.
                // A visible Stagger that is the spell's main effect is control again: Telekinetic Disarm (+ SpellAbsorption /
                // madEngagingCombat hidden plumbing), Nature's Fury (hidden Disarm), Thrumming Stone (Requiem patch record).
                check(types({facts(33, -1, -1, true, false, false, 0), facts(1, -1, -1, false, true, true, 0)}) == C::kControl);
                check(types({facts(9, -1, -1, true, false, true, 0), facts(33, -1, -1, true, false, false, 0)}) == C::kControl);
                check(types({facts(33, -1, -1, false, false, false, 0)}) == C::kControl);
                // ... but never beside another type (Thundercrack and Lightning Cascade stay Shock, checked above), and a
                // hidden Stagger alone never counts.
                check(types({facts(1, -1, -1, false, false, false, 0), facts(33, -1, -1, true, false, true, 0)}) == C::kUtility);
                check(C::MainStagger(C::kUtility, true) == C::kControl && C::MainStagger(C::kUtility, false) == C::kUtility &&
                    C::MainStagger(C::kShock, true) == C::kShock);
                // Storm Zone: Spawn Hazard naming Resist Frost with MagicDamageShock (its hazard does shock) -> Shock (was Frost).
                check(types({facts(40, -1, 43, false, false, false, C::kKwDamageShock)}) == C::kShock);
                check(C::HazardElement(40, C::kKwDamageShock, C::kFrost) == C::kShock && C::HazardElement(40, 0, C::kFrost) == C::kFrost &&
                    C::HazardElement(0, C::kKwDamageShock, C::kFrost) == C::kFrost && C::HazardElement(40, C::kKwDamageFire, C::kBuff) == (C::kBuff | C::kFire));
                // A Spawn Hazard without element keyword keeps its resist element (Wall of Flames-style).
                check(types({facts(40, -1, 41, false, false, false, 0)}) == C::kFire);
                check(C::KeywordElements(C::kKwDamageFire | C::kKwDamageShock | C::kKwInfluence) == (C::kFire | C::kShock));
            }
            {
                // 1.1.0-test27 NPC spells and powers: hands, which record a row offers, who has a power.
                namespace C = SpellCatalog;
                check(C::HandOf(0x13F42) == C::Hand::kRight && C::HandOf(0x13F43) == C::Hand::kLeft && C::HandOf(0x13F44) == C::Hand::kEither &&
                    C::HandOf(0x13F45) == C::Hand::kBoth && C::HandOf(0x25BEE) == C::Hand::kNone && C::HandOf(0) == C::Hand::kNone);
                check(C::HandCode(C::Hand::kLeft) == "L" && C::HandCode(C::Hand::kRight) == "R" && C::HandCode(C::Hand::kEither) == "E" &&
                    C::HandCode(C::Hand::kBoth) == "B" && C::HandCode(C::Hand::kNone).empty() && C::HandLabel(C::Hand::kBoth) == "both hands");
                using V = C::Version;
                // A left and a right version: both offered, the one most people have first, then the lowest form ID.
                auto o = C::ChooseVersions({V{C::Hand::kLeft, 2, 0, 0x30}, V{C::Hand::kLeft, 9, 0, 0x40}, V{C::Hand::kRight, 1, 0, 0x50}, V{C::Hand::kRight, 1, 0, 0x20}});
                check(o.left == 1 && o.right == 3 && o.single == -1 && o.Main() == 3 && !o.creature);
                // One hand only.
                o = C::ChooseVersions({V{C::Hand::kLeft, 1, 0, 1}});
                check(o.left == -1 && o.right == -1 && o.single == 0 && o.Main() == 0);
                // Left plus either: the either-hand one covers both.
                o = C::ChooseVersions({V{C::Hand::kLeft, 5, 0, 1}, V{C::Hand::kEither, 1, 0, 2}});
                check(o.left == -1 && o.single == 1);
                // A version only creatures have never stands in for the hand people lack, and does not make the row a creature row.
                o = C::ChooseVersions({V{C::Hand::kLeft, 1, 0, 1}, V{C::Hand::kRight, 0, 40, 2}});
                check(o.single == 0 && o.right == -1 && !o.creature);
                // Only creatures have it: a creature row, the most holders first.
                o = C::ChooseVersions({V{C::Hand::kRight, 0, 1, 1}, V{C::Hand::kRight, 0, 7, 2}});
                check(o.creature && o.single == 1);
                // Two-handed and voice (powers).
                o = C::ChooseVersions({V{C::Hand::kBoth, 1, 0, 1}});
                check(o.single == 0);
                o = C::ChooseVersions({V{C::Hand::kNone, 1, 0, 1}});
                check(o.single == 0 && o.Main() == 0);
                check(C::UsedBy({"Khajiit"}, 12, 3) == "used by Khajiit" && C::UsedBy({"Imperial", "Breton"}, 0, 0) == "used by Breton, Imperial");
                check(C::UsedBy({"A", "B", "C", "D", "E"}, 0, 0) == "used by A, B, C and 2 more");
                check(C::UsedBy({}, 1, 5) == "used by 1 NPC" && C::UsedBy({}, 4, 0) == "used by 4 NPCs" && C::UsedBy({}, 0, 1) == "used by 1 creature" &&
                    C::UsedBy({}, 0, 2) == "used by 2 creatures");
            }
            {
                // 1.1.0-test29 (roadmap 143-145): active effects, cloak parts, how long a spell lasts, only in combat.
                namespace C = SpellCatalog;
                check(Parse("1|2|cleareffect|3|0001C789").has_value() && Parse("1|2|cleareffect|3|all").has_value() &&
                    !Parse("1|2|cleareffect|3|") && !Parse("1|2|cleareffect|-1|all") && !Parse("1|2|cleareffect|20|all"));
                // Clearable: spell, power, lesser power, shout, scroll that runs out.
                for (const int type : {0, 2, 3, 11, 13}) { check(C::Clearable(type, 1, 0, 60.0f)); }
                // Never: disease, ability, poison, enchantment, potion, addiction, staff enchantment.
                for (const int type : {1, 4, 5, 6, 7, 10, 12}) { check(!C::Clearable(type, 1, 0, 60.0f)); }
                check(!C::Clearable(0, 0, 0, 60.0f) && !C::Clearable(0, 1, 0, 0.0f) && !C::Clearable(0, 1, 0, -1.0f) &&
                    !C::Clearable(0, 1, 0, std::numeric_limits<float>::infinity()) && !C::Clearable(0, 1, 0, std::numeric_limits<float>::quiet_NaN()));
                for (const int archetype : {10, 22, 36, 46}) { check(!C::Clearable(0, 1, archetype, 60.0f)); } // keeps someone alive or changed
                check(C::Clearable(0, 1, 18, 86313600.0f) && C::Clearable(0, 1, 17, 120.0f) && C::Clearable(0, 1, 35, 60.0f)); // summon, bound weapon, cloak
                check(C::SecondsLeft(60.0f, 18.5f) == 42 && C::SecondsLeft(60.0f, 61.0f) == 0 && C::SecondsLeft(std::numeric_limits<float>::infinity(), 0.0f) == 0 &&
                    C::SecondsLeft(1.0e20f, 0.0f) == 2000000000);
                // A cloak's damage part, but not a left-hand spell a cloak borrows (CrVampireDrain01).
                check(C::CloakPart(true, C::Hand::kEither) && C::CloakPart(true, C::Hand::kNone) && !C::CloakPart(true, C::Hand::kLeft) &&
                    !C::CloakPart(true, C::Hand::kRight) && !C::CloakPart(true, C::Hand::kBoth) && !C::CloakPart(false, C::Hand::kEither));
                // How long it lasts. Flame Cloak with Survival's 62-second text line: 60.
                const auto lasts = [](std::vector<C::DurationFact> v) { return C::LastsFor(v); };
                check(lasts({{true, 60}, {false, 62}}).seconds == 60 && !lasts({{true, 60}, {false, 62}}).upTo);
                check(lasts({{true, 0}, {true, 10}}).seconds == 10 && lasts({{true, 0}, {true, 10}}).upTo);
                check(lasts({{true, 0}}).seconds == 0 && lasts({{true, 1}}).seconds == 0 && !lasts({{true, 1}, {true, 0}}).upTo && lasts({}).seconds == 0);
                // Comparisons that pass only for "yes": == 1, != 0, > 0, >= 1; not == 0, <= 1, >= 0.
                check(C::TrueWhenYes(0, 1.0f) && C::TrueWhenYes(1, 0.0f) && C::TrueWhenYes(2, 0.0f) && C::TrueWhenYes(3, 1.0f));
                check(!C::TrueWhenYes(0, 0.0f) && !C::TrueWhenYes(5, 1.0f) && !C::TrueWhenYes(3, 0.0f) && !C::TrueWhenYes(4, 1.0f) && !C::TrueWhenYes(9, 1.0f));
                using F = C::ConditionFact;
                const auto fight = [](std::vector<F> v) { return C::CombatOnly(v); };
                constexpr auto kCombat = C::Asks::kInCombat, kPlayer = C::Asks::kIsPlayer, kOther = C::Asks::kOther;
                check(fight({{true, kCombat}, {false, kPlayer}})); // the game's cloaks: in combat OR the player
                check(fight({{false, kCombat}}) && fight({{false, kOther}, {false, kCombat}}) && fight({{false, kCombat}, {false, kOther}}));
                check(!fight({}) && !fight({{false, kOther}}) && !fight({{true, kCombat}, {false, kOther}}) && !fight({{false, kPlayer}}));
                check(!fight({{true, kOther}, {true, kCombat}, {false, kPlayer}}) && fight({{true, kCombat}})); // a trailing OR flag
            }
            std::string plugin;
            std::uint32_t local = 0;
            check(SpellCatalog::ParseExclusion("Skyrim.esm|0x01C789  # Fireball", plugin, local) && plugin == "Skyrim.esm" && local == 0x1C789);
            check(SpellCatalog::ParseExclusion("  Some Mod.esp|FE001234\r", plugin, local) && plugin == "Some Mod.esp" && local == 0x234);
            check(SpellCatalog::ParseExclusion("Mod.esp|0x0A001234", plugin, local) && local == 0x001234);
            check(!SpellCatalog::ParseExclusion("# comment", plugin, local) && !SpellCatalog::ParseExclusion("", plugin, local) &&
                !SpellCatalog::ParseExclusion("|0x12", plugin, local) && !SpellCatalog::ParseExclusion("Mod.esp|zz", plugin, local) &&
                !SpellCatalog::ParseExclusion("Mod.esp|", plugin, local));
        }
        Actions::Select(3, 15, "NPC"); // 0.7.41: action 10 (load preset) exists; 0.7.88: 12 (follower router); 0.7.120: 13 (Prepare to uninstall); 1.2.1-test1: 14 (Reset Clothes); 15 does not (11 was removed in 0.7.94)
        check(!Actions::Selected());
        Actions::Select(3, 10, "NPC");
        check(Actions::Selected().has_value() && !Actions::Confirm("../x") && !Actions::Confirm(""));
        check(Actions::Confirm("Penny Feb26"));
        {
            const auto load = Actions::TakeOnClose();
            check(load && load->action == 10 && load->slot == 3 && load->newName == "Penny Feb26");
        }
        std::vector<std::string> expanded(60, "Nord");
        check(Roster::Publish(expanded, Startup::generation.load()));
        check(Roster::Read().races[19] == "Nord");
        std::vector<std::string> v3(80, "Nord");
        v3[79] = "F1M0R2T0W0";
        check(Roster::Publish(v3, Startup::generation.load()));
        check(Roster::Read().socials[19] == "F1M0R2T0W0" && Roster::Read().socials[0] == "Nord");
        check(!Roster::Publish(std::vector<std::string>(79, "x"), Startup::generation.load()));
        {
            // 0.7.51 fast roster: V5 controller fields + C++ reads give exactly the V4 strings.
            std::vector<std::string> core(60);
            for (int i = 0; i < 20; ++i) { core[i] = "Backstage"; core[i + 20] = "F1M0"; core[i + 40] = "P0"; }
            core[5] = "Deployed"; core[45] = "P2A1C3M0S2";
            std::array<Roster::Live, 20> live{};
            for (auto& l : live) { l.present = true; l.name = "Aria"; l.race = "Imperial"; }
            live[5].rank = -2; live[5].teammate = true; live[5].married = true; live[5].name = "Delphine";
            live[7].present = false;
            live[8].race = "";
            const auto v = Roster::ComposeV5(core, live);
            check(v.size() == 100 && v[5] == "Delphine" && v[25] == "Deployed" && v[45] == "Imperial" && v[65] == "F1M0R-2T1W1" && v[85] == "P2A1C3M0S2");
            check(v[0] == "Aria" && v[60] == "F1M0R0T0W0" && v[80] == "P0");
            check(v[7] == "Missing reference" && v[47] == "Unavailable" && v[67].empty() && v[48] == "Unavailable");
            const auto none = Roster::ComposeV5({"Unavailable"}, live);
            check(none.size() == 100 && none[3] == "Unavailable" && none[23] == "Unavailable" && none[43] == "Unavailable" && none[63].empty() && none[83].empty());
            check(Roster::ComposeV5(std::vector<std::string>(59), live).empty() && Roster::ComposeV5({"x"}, live).empty());
            check(Roster::Publish(v, Startup::generation.load()) && Roster::Read().socials[5] == "F1M0R-2T1W1");
        }
        // 0.7.22: V4 adds NPCB's behaviour choice per slot [80..99].
        std::vector<std::string> v4(100, "Nord");
        v4[79] = "F0M0R0T0W0";
        v4[99] = "P2A1C3M0S2";
        check(Roster::Publish(v4, Startup::generation.load()));
        check(Roster::Read().behaviours[19] == "P2A1C3M0S2" && Roster::Read().socials[19] == "F0M0R0T0W0" && Roster::Read().behaviours[0] == "Nord");
        check(Roster::Publish(v3, Startup::generation.load()) && Roster::Read().behaviours[19].empty());
        check(!Roster::Publish(std::vector<std::string>(99, "x"), Startup::generation.load()));
        // 0.7.29: class window data request, slot-bound, never carries text.
        check(Parse("1|4|classinfo|0|").has_value() && Parse("1|4|classinfo|19|").has_value());
        check(Parse("1|4|styleinfo|7|").has_value() && !Parse("1|4|styleinfo|20|") && !Parse("1|4|styleinfo|1|Mage"));
        check(!Parse("1|4|classinfo|20|") && !Parse("1|4|classinfo|-1|") && !Parse("1|4|classinfo|3|Mage"));
        // 0.7.37 notification log page: read-only, no slot, no text.
        check(Parse("1|4|notifications|-1|").has_value() && !Parse("1|4|notifications|0|") && !Parse("1|4|notifications|-1|x"));
        // 0.7.35: group actions, "<code>:<slots>", slot -1.
        check(Parse("1|4|groupaction|-1|0:0,1,19").has_value() && !Parse("1|4|groupaction|-1|") && !Parse("1|4|groupaction|3|0:1"));
        {
            int code = -1; std::vector<int> slots;
            check(Actions::ParseGroup("4:0,5,19", code, slots) && code == 4 && slots.size() == 3 && slots[2] == 19);
            check(Actions::ParseGroup("9:7", code, slots) && code == 9 && slots.size() == 1);
            {   // 0.7.59 group race change: "3:<race key>:<slots>"; the old form refuses code 3.
                std::string race;
                check(Actions::ParseGroup("3:Breton:0,3", code, slots, race) && code == 3 && race == "Breton" && slots.size() == 2 && slots[1] == 3);
                check(!Actions::ParseGroup("3:Vampire:0", code, slots, race) && !Actions::ParseGroup("3:Breton:", code, slots, race) && !Actions::ParseGroup("3:0,1", code, slots, race));
                check(Actions::ParseGroup("3:NordVampire:0,1", code, slots, race) && code == 3 && race == "NordVampire" && slots.size() == 2); // 0.7.95
                check(!Actions::ParseGroup("3:CustomRace:0", code, slots, race));
                {
                    bool groupFace = true; // 0.7.101: the group race change's "+noface"
                    check(Actions::ParseGroup("3:BretonVampire+noface:0,2", code, slots, race, groupFace) && code == 3 && race == "BretonVampire" && groupFace && slots.size() == 2);
                    check(Actions::ParseGroup("3:BretonVampire:0", code, slots, race, groupFace) && !groupFace);
                    check(!Actions::ParseGroup("3:Breton+noface:0", code, slots, race, groupFace) && !Actions::ParseGroup("3:ArgonianVampire+noface:0", code, slots, race, groupFace));
                    check(!Actions::ParseGroup("3:BretonVampire+keep:0", code, slots, race, groupFace)); // groups never keep faces
                    check(Actions::ParseGroup("4:1", code, slots, race, groupFace) && !groupFace && race.empty());
                }
                check(!Actions::ParseGroup("3:Breton:0", code, slots) && Actions::ParseGroup("4:1", code, slots, race) && race.empty());
            }
            check(!Actions::ParseGroup("2:1", code, slots) && !Actions::ParseGroup("0:20", code, slots) && !Actions::ParseGroup("0:1,1", code, slots) &&
                !Actions::ParseGroup("0:", code, slots) && !Actions::ParseGroup("0:1,", code, slots) && !Actions::ParseGroup("01", code, slots) && !Actions::ParseGroup("0:a", code, slots));
        }
        // 0.7.28: changes waiting for the menu to close, last choice wins, cleared on Take, dropped for a Reset slot.
        {
            const std::uint64_t g = 41;
            Pending::Discard(g);
            check(!Pending::Any(g) && Pending::Get(g, Pending::kRename, 3).empty());
            Pending::Set(g, Pending::kRename, 3, "Aria");
            Pending::Set(g, Pending::kRename, 3, "Aria Stormblade");
            Pending::Set(g, Pending::kSocial, 3, "F1M0R2");
            Pending::Set(g, Pending::kClass, 7, "Conjurer");
            Pending::Set(g, Pending::kVoice, 9, "MaleNord");
            Pending::Set(g, 0, 3, "bad kind");
            Pending::Set(g, Pending::kClass, 20, "bad slot");
            check(Pending::Any(g) && Pending::Get(g, Pending::kRename, 3) == "Aria Stormblade" && Pending::Get(g, Pending::kSocial, 3) == "F1M0R2");
            Pending::Clear(g, Pending::kSocial, 3);
            check(Pending::Get(g, Pending::kSocial, 3).empty());
            auto items = Pending::Take(g, 9); // slot 9 is being Reset
            check(items.size() == 2 && items[0].kind == Pending::kRename && items[0].slot == 3 && items[0].text == "Aria Stormblade" &&
                items[1].kind == Pending::kClass && items[1].slot == 7);
            check(!Pending::Any(g) && Pending::Take(g, -1).empty());
            Pending::Set(g, Pending::kCombatStyle, 1, "Mage");
            check(!Pending::Any(g + 1) && Pending::Get(g, Pending::kCombatStyle, 1).empty()); // another save drops it
            check(Pending::RecordSucceeded(Pending::kClass, "Class set to Conjurer (level 3): health 50") &&
                !Pending::RecordSucceeded(Pending::kClass, "Class set to Conjurer, but its skills and attributes could NOT be applied.") &&
                Pending::RecordSucceeded(Pending::kVoice, "Voice set to MaleNord. It is used from the next line spoken.") &&
                Pending::RecordSucceeded(Pending::kCombatStyle, "Combat style set to Mage. It applies from the next fight.") &&
                !Pending::RecordSucceeded(Pending::kVoice, "Actor Builder is busy or a menu is open. No voice changed.") &&
                !Pending::RecordSucceeded(Pending::kRename, "NPC name updated: Aria"));
        }
        {
            // 0.7.37 notification log: newest first, one entry per line, 0.7.47: the same line again is always kept
            // (no duplicate window), separators never merged, capped at 200, prefix stripped, JSON escaped.
            namespace Log = NPCB::NotificationLog;
            Log::Clear();
            const auto t0 = Log::Clock::now();
            Log::Add("Actor Builder: Aria is now mortal (can die).", t0);
            Log::Add("Aria is now mortal (can die).", t0 + std::chrono::seconds(2));
            check(Log::Count() == 2 && Log::Sequence() == 2);
            Log::Add("Aria is now mortal (can die).", t0 + std::chrono::seconds(9));
            check(Log::Count() == 3);
            for (int i = 0; i < 20; ++i) { Log::Add("Deployment verified nearby.", t0); } // 20-NPC Deploy: no line dropped
            check(Log::Count() == 23);
            Log::Separator("Save loaded", t0 + std::chrono::seconds(10));
            Log::Separator("Save loaded", t0 + std::chrono::seconds(11));
            check(Log::Count() == 25);
            Log::Add("Line one\nLine two\n\n", t0 + std::chrono::seconds(20));
            check(Log::Count() == 27);
            Log::Add("", t0 + std::chrono::seconds(30));
            Log::Add("   \n", t0 + std::chrono::seconds(30));
            check(Log::Count() == 27);
            Log::Add("Say \"hi\"", t0 + std::chrono::seconds(40));
            const auto json = Log::Json();
            check(json.find("\"Say \\\"hi\\\"\",0]") != std::string::npos);
            check(json.find("\"Save loaded\",1]") != std::string::npos);
            check(json.find("Say") < json.find("Line two") && json.find("Line two") < json.find("Line one") && json.find("Line one") < json.find("mortal"));
            check(json.find("Actor Builder: Aria") == std::string::npos);
            check(Log::Named("Lydia", "Deployment verified nearby.") == "Lydia: Deployment verified nearby." &&
                Log::Named("Lydia", "Lydia is now mortal (can die).") == "Lydia is now mortal (can die)." &&
                Log::Named("", "Action dispatch failed.") == "Action dispatch failed.");
            for (int i = 0; i < 250; ++i) { Log::Add("entry " + std::to_string(i), t0 + std::chrono::seconds(100 + i)); }
            check(Log::Count() == Log::capacity && Log::Json().find("\"entry 249\"") != std::string::npos && Log::Json().find("\"entry 49\"") == std::string::npos);
            Log::Clear();
        }
        {
            // 0.7.41 NPC presets: names, folder ids, the file format round trip, the menu list, the new commands.
            namespace P = NPCB::Presets;
            check(P::ValidName("PennyBrocken Feb26 NoPigtails") && !P::ValidName("") && !P::ValidName("   ") && !P::ValidName("a\nb") && !P::ValidName(std::string(65, 'x')));
            check(P::IdFor("PennyBrocken Feb26 NoPigtails") == "PennyBrocken Feb26 NoPigtails");
            check(P::IdFor("a/b:c?\xC3\xA9") == "a_b_c___" && P::IdFor(" .x. ") == "x" && P::IdFor("CON") == "_CON" && P::IdFor("lpt1.txt") == "_lpt1.txt" && P::IdFor("...") == "preset");
            check(P::ValidId("Penny Feb26") && !P::ValidId("..\\x") && !P::ValidId("a/b") && !P::ValidId("") && !P::ValidId("x.") && !P::ValidId("x "));
            // 1.1.0-test30 (item 153): any folder the list can show, still never a path
            for (const char* good : {"M\xC3\xBCller", "\xC3\xBC", "\xE4\xBD\xA9\xE5\xA6\xAE", "\xF0\x9F\x98\x80", "Penny (2)", "a..b", " x"}) { check(P::ValidId(good)); }
            for (const char* bad : {"..", ".", ".deleted", "a\\b", "a:b", "a|b", "a*", "a?", "a\"", "<a", "a>", "a\nb", "a\x7F", "M\xFCller", "\xC3", "\xE4\xBD", "\xC0\xAF", "\xED\xA0\x80"}) {
                check(!P::ValidId(bad));
            }
            check(P::ValidId(std::string(255, 'a')) && !P::ValidId(std::string(256, 'a')) && !P::ValidId(std::string("a\0b", 3)));
            check(Parse("3|7|renamepreset|-1|" + std::string(255, 'x') + "|New name").has_value());
            check(P::SameId("Penny", "pENNY") && !P::SameId("Penny", "Penny2"));
            P::Preset p;
            p.name = "Penny | Feb26"; p.npcName = "Penny Brocken"; p.sex = "Female"; p.race = "Breton"; p.voice = "FemaleYoungEager";
            p.cls = "DestructionMage"; p.style = "Original"; p.face = "file"; p.saved = "2026-11-09 19:30"; p.protection = 3;
            p.aggression = 2; p.confidence = 4; p.morality = 3; p.assistance = 0; p.follower = true; p.marriage = false; p.rank = -2;
            p.spells.push_back({"Skyrim.esm", 0x12FCD, "Flames"});
            p.spells.push_back({"Apocalypse - Magic of Skyrim.esp", 0x801, "Some | spell"});
            const auto text = P::Serialize(p);
            const auto back = P::Parse(text);
            check(back.has_value() && back->name == p.name && back->npcName == p.npcName && back->sex == "Female" && back->race == "Breton" &&
                back->voice == p.voice && back->cls == p.cls && back->style == p.style && back->face == "file" && back->saved == p.saved &&
                back->protection == 3 && back->aggression == 2 && back->confidence == 4 && back->morality == 3 && back->assistance == 0 &&
                back->follower && !back->marriage && back->rank == -2 && back->spells.size() == 2 && back->spells[0].local == 0x12FCD &&
                back->spells[1].plugin == "Apocalypse - Magic of Skyrim.esp" && back->spells[1].local == 0x801 && back->spells[1].name == "Some | spell");
            std::string crlf;
            for (char c : text) { if (c == '\n') { crlf += '\r'; } crlf += c; }
            check(P::Parse(crlf).has_value()); // edited in Notepad: CRLF still reads
            check(!P::Parse("").has_value() && !P::Parse("npcb-preset=2\nname=x\nsex=Male\nrace=Nord\nface=file\n").has_value());
            check(!P::Parse("npcb-preset=1\nname=x\nsex=Other\nrace=Nord\nface=file\n").has_value());
            check(!P::Parse(text + "protection=4\n").has_value() && !P::Parse(text + "rank=9\n").has_value() && !P::Parse(text + "personality=1,2,3\n").has_value() && !P::Parse(text + "personality=4,0,0,0\n").has_value());
            check(P::Parse(text + "spell=broken\nunknown=1\n")->spells.size() == 2); // bad or unknown lines are skipped
            // 0.7.101: vampireFace, written only when set; missing = the game's (""), anything else reads as "game".
            check(text.find("vampireFace") == std::string::npos && back->vampireFace.empty());
            {
                auto vp = p;
                vp.race = "DarkElfVampire"; vp.vampireFace = "removed";
                const auto vtext = P::Serialize(vp);
                check(vtext.find("vampireFace=removed\n") != std::string::npos && P::Parse(vtext)->vampireFace == "removed");
                check(P::Parse(text + "vampireFace=game\n")->vampireFace == "game" && P::Parse(text + "vampireFace=odd\n")->vampireFace == "game");
            }
            P::Preset a = *back, b = *back;
            a.id = "zed"; a.name = "zed"; b.id = "Alpha \"x\""; b.name = "Alpha \"x\"";
            const auto list = P::ListJson({a, b});
            check(list.find("Alpha \\\"x\\\"") < list.find("\"zed\"") && list.find("\"spells\":2") != std::string::npos && list.find("\"sex\":\"Female\"") != std::string::npos);
            check(P::ListJson({}) == "{\"presets\":[]}");
            // Commands: presets (read-only), savepreset/loadpreset (slot + text), deletepreset (no slot, id).
            check(Parse("1|4|presets|-1|").has_value() && !Parse("1|4|presets|0|") && !Parse("1|4|presets|-1|x"));
            check(Parse("1|4|savepreset|3|Penny Feb26").has_value() && !Parse("1|4|savepreset|3|") && !Parse("1|4|savepreset|-1|x"));
            check(Parse("1|4|loadpreset|3|Penny Feb26").has_value() && !Parse("1|4|loadpreset|20|x") && !Parse("1|4|loadpreset|3|"));
            check(Parse("1|4|deletepreset|-1|Penny Feb26").has_value() && !Parse("1|4|deletepreset|2|x") && !Parse("1|4|deletepreset|-1|"));
            // Save waits for the menu to close as pending kind 6, after the other pending changes of that slot.
            Pending::Discard(77);
            Pending::Set(77, Pending::kSavePreset, 4, "Penny Feb26");
            Pending::Set(77, Pending::kVoice, 4, "FemaleYoungEager");
            check(Pending::Get(77, Pending::kSavePreset, 4) == "Penny Feb26" && Pending::Any(77));
            const auto items = Pending::Take(77, -1);
            check(items.size() == 2 && items[0].kind == Pending::kVoice && items[1].kind == Pending::kSavePreset && items[1].text == "Penny Feb26");
            Pending::Set(77, Pending::kSavePreset, 4, "x");
            check(Pending::Take(77, 4).empty()); // a Reset of the same slot drops it
            Pending::Discard(0);
        }
        {
            // 0.7.43 Copy NPC: name tag removal (Copy only), auto preset names, relationship ranks, nearest class/style,
            // fallback voices, spell-name matching, personality ranges, ref ids, the new preset fields and commands.
            namespace C = NPCB::CopyNpc;
            check(C::CleanName("Nimaima [Bandit]") == "Nimaima" && C::CleanName("Leifskjyr Horse-Mouth [Whiterun Guard]") == "Leifskjyr Horse-Mouth");
            check(C::CleanName("Delphine") == "Delphine" && C::CleanName("[Bandit]") == "[Bandit]" && C::CleanName("Bob[x]") == "Bob[x]" && C::CleanName("Ann [a] ") == "Ann");
            check(C::CleanName("A [b] [c]") == "A [b]" && C::CleanName("") == "");
            // 0.7.47 Copy NPC target: the newest choice wins (crosshair look or console click).
            constexpr long long oldest = std::numeric_limits<long long>::min();
            check(C::NewestChoice(true, 1000, true, 2000) == C::Choice::kConsole);   // looked, then console click
            check(C::NewestChoice(true, 3000, true, 2000) == C::Choice::kCrosshair); // console click, then looked
            check(C::NewestChoice(true, 0, true, oldest) == C::Choice::kCrosshair);  // selection made unseen: crosshair first (0.7.46 rule)
            check(C::NewestChoice(false, 9000, true, oldest) == C::Choice::kConsole && C::NewestChoice(true, 5, false, 0) == C::Choice::kCrosshair);
            check(C::NewestChoice(false, 0, false, 0) == C::Choice::kNone);
            check(C::NewLook(false, 0) && !C::NewLook(true, 2000) && C::NewLook(true, 6000));
            check(C::PresetName("Delphine", "2026-11-09 20.15") == "Delphine 2026-11-09 20.15" && C::PresetName("Delphine", "2026-11-09 20.15", 2) == "Delphine 2026-11-09 20.15 (2)");
            const auto longName = C::PresetName(std::string(70, 'x'), "2026-11-09 20.15", 3);
            check(longName.size() <= 64 && NPCB::Presets::ValidName(longName) && longName.find("2026-11-09 20.15 (3)") != std::string::npos);
            check(C::PresetName("", "2026-11-09 20.15") == "NPC 2026-11-09 20.15");
            check(C::Utf8Prefix("ab\xC3\xA9", 3) == "ab" && C::Utf8Prefix("ab\xC3\xA9", 4) == "ab\xC3\xA9");
            check(C::RankFromLevel(0) == 4 && C::RankFromLevel(1) == 3 && C::RankFromLevel(4) == 0 && C::RankFromLevel(8) == -4 && C::RankFromLevel(9) == 0);
            // Skyrim.esm weights (spike 2026-11-10): Bandit -> Barbarian, Bandit Archer -> Ranger, Soldier -> Barbarian, Blade -> Rogue.
            std::vector<std::pair<std::array<std::uint8_t, 18>, std::array<std::uint8_t, 3>>> classes;
            for (const auto& e : NPCB::Classes::catalog) { classes.push_back({e.skills, e.attributes}); }
            const auto nearest = [&](std::array<std::uint8_t, 18> s, std::array<std::uint8_t, 3> a) { return std::string(NPCB::Classes::catalog[C::NearestClass(s, a, classes)].key); };
            check(nearest({3, 3, 0, 2, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 2}) == "Barbarian");
            check(nearest({2, 0, 3, 1, 0, 1, 2, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 2}) == "Ranger");
            check(nearest({2, 2, 2, 2, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 7}) == "Barbarian"); // three-way tie: catalog order
            check(nearest({2, 0, 3, 2, 0, 0, 1, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 3, 0}) == "Rogue");
            check(nearest(NPCB::Classes::catalog[5].skills, NPCB::Classes::catalog[5].attributes) == std::string(NPCB::Classes::catalog[5].key));
            // 0.7.46 weighted style match: catalog numbers (CSGD + dual flag) as full LoreRim and the vanilla test setup load them
            // (tools/test_combat_style_catalog.py data, 2026-11-11); sources are real LoreRim styles.
            const auto sv = [](std::array<float, 11> g) { std::vector<float> v(24, 0.f); for (int i = 0; i < 10; ++i) { v[i] = g[i]; } v[23] = g[10]; return v; };
            const std::vector<std::array<float, 11>> loreRimCatalog{{1.4f, 0.0f, 0.64f, 2.8f, 10.0f, 0.0f, 1.1f, 1.0f, 7.65f, 0.2f, 0}, {1.0f, 0.0f, 0.75f, 5.0f, 8.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {1.4f, 0.1f, 0.9f, 10.0f, 10.0f, 1.0f, 1.0f, 1.0f, 6.8f, 0.2f, 1}, {0.9f, 0.0f, 0.9f, 0.83f, 1.0f, 7.65f, 1.0f, 1.0f, 1.0f, 0.2f, 1}, {1.5f, 0.0f, 1.2f, 3.0f, 1.0f, 2.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1}, {0.94f, 0.0f, 0.8f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 1}, {0.95f, 0.0f, 1.0f, 0.7f, 0.7f, 1.0f, 0.7f, 0.5f, 0.7f, 0.1f, 1}, {1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1}, {0.84f, 0.0f, 1.0f, 10.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1}, {1.3f, 0.0f, 0.95f, 10.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.7f, 1}, {0.85f, 0.5f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f, 0.0f, 0.2f, 0}, {0.99f, 0.6f, 1.0f, 3.0f, 1.0f, 2.0f, 1.0f, 1.0f, 1.0f, 0.0f, 1}, {2.0f, 0.0f, 1.7f, 2.0f, 2.0f, 2.0f, 1.5f, 2.0f, 2.0f, 0.2f, 1}, {1.6f, 0.0f, 0.76f, 10.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 1}, {0.9f, 0.0f, 0.9f, 2.8f, 10.0f, 0.0f, 1.1f, 1.0f, 7.65f, 0.2f, 0}, {0.0f, 1.0f, 0.7f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}};
            const std::vector<std::array<float, 11>> vanillaCatalog{{0.34f, 0.5f, 0.61f, 0.08f, 9.0f, 0.15f, 1.0f, 0.25f, 1.0f, 0.2f, 0}, {0.74f, 0.55f, 0.52f, 1.0f, 4.05f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {0.65f, 0.5f, 0.64f, 10.0f, 10.0f, 1.0f, 1.0f, 1.0f, 6.8f, 0.2f, 0}, {0.34f, 0.24f, 0.61f, 0.83f, 1.0f, 3.2f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {0.74f, 0.55f, 0.72f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {0.5f, 0.65f, 0.72f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {0.3f, 0.3f, 0.61f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {0.74f, 0.34f, 0.72f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {0.74f, 0.55f, 0.52f, 1.5f, 1.0f, 0.55f, 1.0f, 1.0f, 1.0f, 0.2f, 1}, {0.26f, 0.08f, 0.0f, 10.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.67f, 1}, {0.8f, 0.5f, 0.61f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f, 0.0f, 0.2f, 0}, {0.92f, 0.77f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {0.5f, 0.81f, 0.72f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}, {0.61f, 0.34f, 0.61f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 1}, {0.61f, 0.3f, 0.74f, 0.51f, 8.1f, 0.55f, 0.21f, 0.98f, 2.15f, 0.2f, 0}, {0.0f, 1.0f, 0.61f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.2f, 0}};
            const auto pick = [&](const std::vector<std::array<float, 11>>& catalog, std::array<float, 11> source) {
                std::vector<std::vector<float>> candidates; for (const auto& g : catalog) { candidates.push_back(sv(g)); }
                return std::string(NPCB::CombatStyles::catalog[C::NearestStyle(sv(source), candidates, 15)].key); };
            for (std::size_t i = 0; i < 16; ++i) { // every catalog style is its own nearest, in both load orders
                check(pick(loreRimCatalog, loreRimCatalog[i]) == NPCB::CombatStyles::catalog[i].key);
                check(pick(vanillaCatalog, vanillaCatalog[i]) == NPCB::CombatStyles::catalog[i].key);
            }
            check(pick(loreRimCatalog, {0.6f, 0.44f, 0.63f, 3.4f, 1, 1, 1, 1, 1, 0.2f, 0}) == "Veteran");   // REQ_CombatStyle_Guard_Mace (was Pacifist)
            check(pick(loreRimCatalog, {0.44f, 0.6f, 0.62f, 3.4f, 1, 1, 1, 1, 1, 0.2f, 0}) == "Veteran");   // REQ_CombatStyle_Guard_Sword (was Pacifist)
            check(pick(loreRimCatalog, {0.5f, 1, 0.5f, 1, 1, 5.55f, 1, 1, 1, 0.61f, 0}) == "Archer");      // REQ_CombatStyle_Guard_Ranged (was Pacifist)
            check(pick(loreRimCatalog, {1.7f, 0, 1, 1.7f, 1.7f, 2, 1.7f, 1.5f, 1.7f, 0.5f, 1}) == "Champion2H"); // csHumanMeleeLvl5, bandit (was VampireCaster)
            check(pick(loreRimCatalog, {2, 1, 1, 0, 5, 0, 0, 0, 1, 0.7f, 0}) == "Mage");                   // RMA_CS_MagicOnly (was Brawler)
            check(pick(loreRimCatalog, {1.4f, 0, 1, 0, 0, 0, 0, 10, 1, 0.15f, 0}) == "Brawler");           // csUnarmedOnly
            check(pick(loreRimCatalog, {0, 1, 0, 1, 1, 1, 1, 1, 1, 0, 0}) == "Pacifist");                  // csHumanMelee_AllD: never attacks
            check(pick(vanillaCatalog, {0.09f, 1, 1, 1, 1, 1, 1, 1, 1, 0.2f, 0}) == "Pacifist");          // below the 0.1 offense line
            check(pick(vanillaCatalog, {0.11f, 1, 1, 1, 1, 1, 1, 1, 1, 0.2f, 0}) != "Pacifist");          // above it: never Pacifist
            check(C::NearestStyle({1, 1}, {{2, 2}, {2, 2}}) == 0); // ties: catalog order; short vectors use defaults
            check(C::FallbackVoice("Breton", true) == "FemaleEvenToned" && C::FallbackVoice("Nord", false) == "MaleNord" && C::FallbackVoice("WoodElf", true) == "FemaleElfHaughty");
            for (const auto* race : {"Argonian", "Breton", "DarkElf", "HighElf", "Imperial", "Khajiit", "Nord", "Orc", "Redguard", "WoodElf"}) {
                for (bool fem : {false, true}) {
                    const auto* v = NPCB::Voices::Find(C::FallbackVoice(race, fem));
                    check(v && v->female == fem); // every fallback is a catalog voice of the right sex
                }
            }
            check(C::SameSpellName("Fast Healing", " fast healing ") && !C::SameSpellName("Fast Healing", "Healing") && !C::SameSpellName("", ""));
            const auto pers = C::Personality(2.0f, 9.0f, -1.0f, 1.4f);
            check(pers[0] == 2 && pers[1] == 4 && pers[2] == 0 && pers[3] == 1);
            auto calm = pers;
            check(C::CapAggression(calm) && calm[0] == 1 && calm[1] == 4); // bandit: very aggressive -> aggressive
            std::array<int, 4> mild{1, 2, 3, 2}, none{0, 0, 0, 0};
            check(!C::CapAggression(mild) && mild[0] == 1 && !C::CapAggression(none) && none[0] == 0);
            std::uint32_t ref = 0;
            check(C::ParseRef("00013485", ref) && ref == 0x13485 && C::ParseRef("ff000e2d", ref) && ref == 0xFF000E2D);
            check(!C::ParseRef("", ref) && !C::ParseRef("0", ref) && !C::ParseRef("123456789", ref) && !C::ParseRef("12G4", ref));
            namespace P = NPCB::Presets;
            P::Preset c;
            c.name = "Delphine 2026-11-09 20.15"; c.npcName = "Delphine"; c.sex = "Female"; c.race = "Breton"; c.voice = "FemaleEvenToned";
            c.cls = "Ranger"; c.style = "Champion"; c.face = "none"; c.saved = "2026-11-09 20:15"; c.source = "Captured|Skyrim.esm|013485|Delphine";
            const auto ctext = P::Serialize(c);
            const auto cback = P::Parse(ctext);
            check(cback && cback->face == "none" && cback->source == c.source && ctext.find("source=Captured|Skyrim.esm|013485|Delphine\n") != std::string::npos);
            check(P::SourceLabel(c.source) == "Captured: Delphine, Skyrim.esm" && P::SourceLabel("Captured||000000|Bandit") == "Captured: Bandit (spawned)");
            check(P::SourceLabel("NPCB|5") == "Actor M6" && P::SourceLabel("NPCB|12") == "Actor F3" && P::SourceLabel("") == "Saved NPC" && P::SourceLabel("NPCB|20") == "Saved NPC" && P::SourceLabel("x|y") == "Saved NPC");
            check(P::SourceLabel("Captured|Mod.esp|000801|A | B") == "Captured: A | B, Mod.esp");
            c.id = c.name;
            check(P::ListJson({c}).find("\"source\":\"Captured: Delphine, Skyrim.esm\"") != std::string::npos && P::ListJson({c}).find("\"face\":\"none\"") != std::string::npos);
            check(!P::Parse("npcb-preset=1\nname=x\nsex=Male\nrace=Nord\nface=nothing\n").has_value());
            check(Parse("1|4|copyinfo|-1|00013485").has_value() && !Parse("1|4|copyinfo|-1|") && !Parse("1|4|copyinfo|2|00013485"));
            check(Parse("1|4|capturenpc|-1|00013485").has_value() && !Parse("1|4|capturenpc|-1|") && !Parse("1|4|capturenpc|0|x"));
            check(Parse("1|4|renamepreset|-1|Penny Feb26|Penny | New").has_value() && Parse("1|4|renamepreset|-1|Penny Feb26|Penny | New")->text == "Penny Feb26|Penny | New");
            check(!Parse("1|4|renamepreset|-1|") && !Parse("1|4|renamepreset|3|a|b"));
        }
        {
            // 0.7.56 Options page: Settings.json, menu commands.
            namespace S = NPCB::Settings;
            const auto d = S::Parse("");
            check(!d.detailedLog && d.lastCrashSeen.empty());
            S::Values v; v.detailedLog = true; v.lastCrashSeen = "crash-2026-11-12-20-53-40.log";
            const auto back = S::Parse(S::Serialize(v));
            check(back.detailedLog && back.lastCrashSeen == v.lastCrashSeen);
            check(S::Serialize(v).find("\"detailedLog\": true") != std::string::npos);
            check(!S::Parse("{ \"detailedLog\" : false , \"x\": true }").detailedLog && S::Parse("{\"detailedLog\":true}").detailedLog);
            check(!S::Parse("{\"detailedLog\": 1}").detailedLog && !S::Parse("garbage { \"detailedLog\" ").detailedLog);
            check(S::Parse("{\"lastCrashSeen\": \"a\\\"b\"}").lastCrashSeen == "a\"b" && S::Parse("{\"lastCrashSeen\": \"open").lastCrashSeen.empty());
            std::string key; bool on = false;
            check(S::ParseOption("detailedLog=1", key, on) && key == "detailedLog" && on && S::ParseOption("detailedLog=0", key, on) && !on);
            check(!S::ParseOption("detailedLog=2", key, on) && !S::ParseOption("other=1", key, on) && !S::ParseOption("detailedLog", key, on) && !S::ParseOption("detailedLog=10", key, on));
            check(Parse("1|4|options|-1|").has_value() && !Parse("1|4|options|-1|x") && !Parse("1|4|options|0|"));
            check(Parse("1|4|bugreport|-1|").has_value() && !Parse("1|4|bugreport|-1|x"));
            check(Parse("1|4|setoption|-1|detailedLog=1").has_value() && !Parse("1|4|setoption|-1|") && !Parse("1|4|setoption|2|detailedLog=1"));
            check(Parse("1|4|openfolder|-1|reports").has_value() && !Parse("1|4|openfolder|-1|"));
            // Bug report: only the call stack counts (NPCBMenu.dll is in every crash's module list).
            namespace B = NPCB::BugReport;
            const std::string crash =
                "CRASH TIME: 2026-11-12 20:53:40\r\nSkyrim SSE v1.6.1170\r\n\r\nUnhandled exception \"EXCEPTION_ACCESS_VIOLATION\" at 0x7FF7 SkyrimSE.exe+014AD84\r\n"
                "POSSIBLE RELEVANT OBJECTS:\r\n\tR12: (Character*) \"Whiterun Guard\" [0x000D8C56] (\"Skyrim.esm\")\r\n\r\n"
                "CALL STACK ([P]robable / [S]tack scan):\r\n\t[ 0][P] 0x7FF74700AD84 SkyrimSE.exe+014AD84\r\n\t[ 2][P] 0x7FF9512B48E3 po3_Tweaks.dll+00348E3\r\n\r\n"
                "REGISTERS:\r\n\tRAX 0x0\r\n\r\nMODULES:\r\n\tNPCBMenu.dll 0x7FF9558E0000\r\n\r\nSKSE PLUGINS:\r\n\tNPCBMenu.dll\r\n\r\nPLUGINS:\r\n\t[AF] NPCBuilder.esp\r\n";
            const auto none = B::Check(crash);
            check(none.hasCallStack && none.inStack.empty() && none.inObjects.empty() && !none.Involved());
            check(B::Section(crash, "CALL STACK").size() == 2 && B::Section(crash, "MODULES").size() == 1 && B::Section(crash, "NOPE").empty());
            std::string ours = crash;
            ours.replace(ours.find("po3_Tweaks.dll+00348E3"), 22, "NPCBMenu.dll+0012345 | Presets.cpp:140");
            const auto hit = B::Check(ours);
            check(hit.Involved() && hit.inStack.size() == 1 && hit.inStack[0].find("NPCBMenu.dll") != std::string::npos && hit.inStack[0].front() == '[');
            std::string npc = crash;
            npc.replace(npc.find("(\"Skyrim.esm\")"), 14, "(\"NPCBuilder.esp\")");
            const auto object = B::Check(npc);
            check(object.Involved() && object.inStack.empty() && object.inObjects.size() == 1);
            check(B::Notice(hit, "crash-x.log").find("its code") != std::string::npos && B::Notice(object, "crash-x.log").find("one of its NPCs") != std::string::npos);
            check(!B::Check("hello\nworld\n").hasCallStack);
            // 0.7.121 report zip: standard CRC-32 check value, DOS time packing, and a stored archive's layout.
            {
                namespace Z = NPCB::ReportZip;
                check(Z::Crc32("123456789") == 0xCBF43926u && Z::Crc32("") == 0u);
                const auto [zt, zd] = Z::DosTime(2026, 12, 4, 13, 45, 31);
                check(zt == ((13 << 11) | (45 << 5) | 15) && zd == (((2026 - 1980) << 9) | (12 << 5) | 4));
                const auto zip = Z::Build({{"r/a.txt", "hello"}, {"r/summary.txt", ""}}, zt, zd);
                const auto u32 = [&](std::size_t at) { return static_cast<std::uint32_t>(static_cast<unsigned char>(zip[at]) | (static_cast<unsigned char>(zip[at + 1]) << 8) |
                    (static_cast<unsigned char>(zip[at + 2]) << 16) | (static_cast<std::uint32_t>(static_cast<unsigned char>(zip[at + 3])) << 24)); };
                check(zip.size() == (30 + 7 + 5) + (30 + 13) + (46 + 7) + (46 + 13) + 22);
                check(u32(0) == 0x04034B50u && u32(14) == Z::Crc32("hello") && u32(18) == 5 && zip.substr(30, 7) == "r/a.txt" && zip.substr(37, 5) == "hello");
                const auto end = zip.size() - 22;
                check(u32(end) == 0x06054B50u && u32(end + 12) == (46 + 7) + (46 + 13) && u32(end + 16) == (30 + 7 + 5) + (30 + 13));
                check(u32(u32(end + 16)) == 0x02014B50u && u32(u32(end + 16) + 42) == 0u);
                check(std::string(Z::whereToSend).find("odhold") == std::string::npos && std::string(Z::whereToSend).find("exus") == std::string::npos);
            }
            check(B::CrashFileName("crash-2026-11-12-20-53-40.log") && !B::CrashFileName("crash.txt") && !B::CrashFileName("NPCBMenu.log"));
            // Papyrus: Actor Builder's entries only, an error with its indented stack kept whole.
            const std::string papyrus =
                "[11/14/2026 - 03:24:32PM] Papyrus log opened (PC)\r\n"
                "[11/14/2026 - 03:24:49PM] [NPCBuilder Appearance] Restored slot=18\r\n"
                "[11/14/2026 - 03:24:50PM] error: Cannot call GetRace() on a None object\r\n\t[NPCBPoolController <NPCBuilder (AF000A00)>].NPCBPoolController.Load() - \"NPCBPoolController.psc\" Line 12\r\n"
                "[11/14/2026 - 03:24:51PM] error: Other mod failed\r\n\t[OtherQuest (12000D62)].OtherScript.Run() - \"OtherScript.psc\" Line 3\r\n"
                "[11/14/2026 - 03:24:52PM] SkyrimNet: hello\r\n";
            std::size_t kept = 0;
            const auto mine = B::PapyrusLines(papyrus, kept);
            check(kept == 2 && mine.find("Restored slot=18") != std::string::npos && mine.find("Cannot call GetRace") != std::string::npos &&
                mine.find("NPCBPoolController.psc\" Line 12") != std::string::npos && mine.find("Other mod") == std::string::npos && mine.find("SkyrimNet") == std::string::npos);
            check(B::ScrubUser(R"(C:\Users\Sam\Documents\x and c:/users/SAM/y and C:\Users\Samson\z)", "Sam") ==
                R"(C:\Users\<user>\Documents\x and c:/users/<user>/y and C:\Users\Samson\z)");
            check(B::ScrubUser(R"(C:\Users\Sam)", "Sam") == R"(C:\Users\<user>)" && B::ScrubUser("abc", "") == "abc");
            { // 1.1.0-test35 (item 162): the lines of a real Crash Logger file, the name replaced
                const std::string named =
                    "\tRSP+120: (FormID 0x14 -> PlayerCharacter* 0x1A2B) \"Jo \"Red\" Oak\" [0x00000014] (\"Big Tweaks.esp\")\r\n"
                    "\t[RSP+7B0 ] 0x14   (FormID 0x14 -> PlayerCharacter* 0x1A2B) See RSP+120\r\n"
                    "\t[RSP+D48 ] 0x7FF6 (void* -> SkyrimSE.exe+1\tnop |  PlayerCharacter::sub_1)\r\n"
                    "\t[RSP+D50 ] 0x7FF6 (Character*) \"Joanna\" [0x000FE800] (\"NPCBuilder.esp\")\r\n"
                    "\t[RSP+D58 ] 0x7FF6 (char*) \"Jo \"Red\" Oak\"\r\n"
                    "\t[RSP+D60 ] 0x7FF6 (PlayerCharacter*) \"\" [0x00000014] (\"Skyrim.esm\")\r\n";
                const auto names = B::PlayerNames(named);
                check(names == std::vector<std::string>{"Jo \"Red\" Oak"});
                const auto clean = B::ScrubPlayer(named, names);
                check(clean.find("Oak") == std::string::npos && clean.find("0x1A2B) \"<player>\" [0x00000014] (\"Big Tweaks.esp\")") != std::string::npos);
                check(clean.find("(char*) \"<player>\"") != std::string::npos && clean.find("\"Joanna\"") != std::string::npos && clean.find("\"Skyrim.esm\"") != std::string::npos);
                check(B::ScrubPlayer("\"Jo\" and \"Jon\" Jo", {"", "Jo"}) == "\"<player>\" and \"Jon\" Jo" && B::PlayerNames("none").empty());
                const std::string block =
                    "\t\tFull Name: \"Bo\"\r\n\t\t\tFile: \"a.esl\"\r\n\t\t\tFlags: 0x9\r\n\t\t\tName: \"Bo\"\r\n\t\t\tFormID: 0x00000007\r\n"
                    "\t\tFull Name: \"Elk\"\r\n\t\t\tFile: \"b.esm\"\r\n\t\t\tName: \"Elk\"\r\n\t\t\tFormID: 0x0002F44B\r\n\t\tFormID: 0x00000007\r\n";
                check(B::PlayerNames(block) == std::vector<std::string>{"Bo"});
                const auto cleanBlock = B::ScrubPlayer(block, B::PlayerNames(block));
                check(cleanBlock.find("\"Bo\"") == std::string::npos && cleanBlock.find("Full Name: \"<player>\"") != std::string::npos && cleanBlock.find("\"Elk\"") != std::string::npos);
                check(B::PlayerNames("(TESNPC*) \"Cy \"C\" D\" [0x00000007] (\"Skyrim.esm\")") == std::vector<std::string>{"Cy \"C\" D"});
            }
            // 0.7.57 name casing: the known spellings go back into Papyrus text.
            namespace N = NPCB::Casing;
            const std::vector<std::string> known{"delphine", "Imperial", "Breton", "Delphine 2026-11-10 19.29", "Delphine"};
            check(N::Fix("Loaded preset \"delphine 2026-11-10 19.29\" onto Actor 19 (now delphine): Breton, 2 spell(s).", known) ==
                "Loaded preset \"Delphine 2026-11-10 19.29\" onto Actor 19 (now delphine): Breton, 2 spell(s).");
            check(N::Fix("Race applied: IMPERIAL with a plain starter face.", known) == "Race applied: Imperial with a plain starter face.");
            check(N::Fix("NPCB_Start_IMPERIALmale and Imperials", known) == "NPCB_Start_IMPERIALmale and Imperials");
            check(N::Fix("(now DELPHINE)", {"Delphine"}) == "(now Delphine)" && N::Fix("delphine's sword", {"Delphine"}) == "delphine's sword");
            check(N::Fix("Codus Salutio: IMPERIAL, 0 spell(s).", {"Codus Salutio", "Imperial"}) == "Codus Salutio: Imperial, 0 spell(s).");
            check(N::Fix("abc", {}) == "abc" && N::Fix("", {"Nord"}).empty() && N::Fix("x", {"x"}) == "x");
            check(N::CaseOnlyDiffers("Delphine", "delphine") && !N::CaseOnlyDiffers("Delphine", "Delphine") && !N::CaseOnlyDiffers("Delphine", "Lydia"));
            // 0.7.58 summary.txt in words, SKSE version, race window command.
            check(B::FollowerText("F1M0R3T0W0") == "can recruit, Ally" && B::FollowerText("F0M1R-2T1W1") == "not recruitable, can marry, Foe, following you, your spouse");
            check(B::FollowerText("") == "" && B::FollowerText("F1M0R9T0W0") == "F1M0R9T0W0" && B::FollowerText("garbage!") == "garbage!");
            check(B::BehaviourText("P0") == "Essential (default)" && B::BehaviourText("P3A1C3M0S2") == "Mortal, Aggressive, Brave, Any crime, Helps friends and allies");
            check(B::BehaviourText("P1A9C3M0S2") == "P1A9C3M0S2" && B::BehaviourText("") == "" && B::BehaviourText("P4") == "P4");
            check(B::SkseVersionText((2u << 24) | (2u << 16) | (6u << 4)) == "2.2.6" && B::SkseVersionText(0).empty());
            check(Parse("1|4|raceinfo|3|").has_value() && !Parse("1|4|raceinfo|-1|") && !Parse("1|4|raceinfo|3|x"));
            check(B::FirstLineWith("x\r\n[info] PrismaUI 1-4-1-0 by StarkMP\r\ny", "PrismaUI ") == "[info] PrismaUI 1-4-1-0 by StarkMP" && B::FirstLineWith("x", "y").empty());
            // 0.7.73 voice window: voice line folders and file names, preview commands.
            {
                namespace V = NPCB::VoiceFiles;
                std::string plugin, voice;
                check(V::SplitFolder("sound\\voice\\skyrim.esm\\femaleuniquedelphine", plugin, voice) && plugin == "skyrim.esm" && voice == "femaleuniquedelphine");
                check(V::SplitFolder("Sound/Voice/Dragonborn.esm/MaleNord", plugin, voice) && plugin == "dragonborn.esm" && voice == "malenord");
                check(!V::SplitFolder("sound\\fx\\skyrim.esm\\x", plugin, voice) && !V::SplitFolder("sound\\voice\\skyrim.esm", plugin, voice) &&
                    !V::SplitFolder("sound\\voice\\skyrim.esm\\a\\b", plugin, voice) && !V::SplitFolder("sound\\voice\\\\x", plugin, voice));
                // 0.7.75: loose files under MO2 are split by text (fs::relative resolved the mod folder instead of Data).
                check(V::BelowData("Data/Sound/Voice/x.esp/v") == "Sound/Voice/x.esp/v" && V::BelowData("data\\sound\\voice\\x.esp\\v") == "sound/voice/x.esp/v");
                check(V::BelowData("./Data/Sound/Voice/x.esp/v") == "Sound/Voice/x.esp/v" && V::BelowData("Sound/Voice") == "Sound/Voice" && V::BelowData("Database/x") == "Database/x");
                check(V::SplitFolder(V::BelowData("Data/Sound/Voice/FDE.esp/FemaleUniqueFura"), plugin, voice) && plugin == "fde.esp" && voice == "femaleuniquefura");
                check(V::IsAudio("a.FUZ") &&V::IsAudio("b.xwm") && V::IsAudio("c.wav") && !V::IsAudio("d.lip") && !V::IsAudio(".fuz"));
                check(V::Everyday("dialoguege__0006f44a_1.fuz") && V::Everyday("DialogueGenericHello_x_00012345_1.fuz") && !V::Everyday("mq106_mq106delphineintroa0_000c65a2_2.fuz"));
                check(V::PreviewSize(15361) && !V::PreviewSize(1750) && !V::PreviewSize(64100));
                std::uint32_t id = 0; int n = 0;
                check(V::ParseLine("mq106_mq106delphineintroa0_000c65a2_2.fuz", id, n) && id == 0x0C65A2 && n == 2);
                check(V::ParseLine("dialoguege__0006f44a_1.fuz", id, n) && id == 0x06F44A && n == 1);
                check(!V::ParseLine("short_1.fuz", id, n) && !V::ParseLine("x_0006f44g_1.fuz", id, n) && !V::ParseLine("x__0006f44a_0.fuz", id, n) && !V::ParseLine("noextension", id, n));
                check(Parse("1|4|voiceinfo|3|").has_value() && Parse("1|4|voiceplay|3|MaleNord").has_value() && Parse("1|4|voiceplay|3|@Skyrim.esm|013ADD").has_value());
                check(!Parse("1|4|voiceplay|3|") && !Parse("1|4|voiceinfo|-1|") && Parse("1|4|voicestop|-1|").has_value() && !Parse("1|4|voicestop|2|") && Parse("1|4|voicestate|-1|").has_value() && !Parse("1|4|voicestate|2|") && !Parse("1|4|voicestate|-1|x") && !Parse("1|4|voiceinfo|3|x"));
            }
            // 0.7.68 load-order records: keys, catalog validity, settings and option switches.
            {
                namespace X = NPCB::ExtraKey;
                std::string plugin;
                std::uint32_t local = 0;
                check(X::Make("Skyrim.esm", 0x13ADD) == "@Skyrim.esm|013ADD" && X::Make("Light.esp", 0x801) == "@Light.esp|000801");
                check(X::Parse("@Skyrim.esm|013ADD", plugin, local) && plugin == "Skyrim.esm" && local == 0x13ADD);
                check(X::Parse("@Apocalypse - Magic of Skyrim.esp|00a1b2", plugin, local) && plugin == "Apocalypse - Magic of Skyrim.esp" && local == 0xA1B2);
                check(X::Parse("@Mod|With|Bars.ESL|801", plugin, local) == false); // bars inside a plugin name are refused
                check(!X::Valid("Skyrim.esm|013ADD") && !X::Valid("@Skyrim.esm|") && !X::Valid("@Skyrim.esm|0") && !X::Valid("@Skyrim.esm|1234567") &&
                    !X::Valid("@Skyrim.txt|013ADD") && !X::Valid("@.esm|01") && !X::Valid("@Sky\x01rim.esm|01") && !X::Valid("@Skyrim.esm|01G") && !X::Valid(""));
                check(NPCB::Voices::Valid("@Skyrim.esm|013ADD") && NPCB::Classes::Valid("@Requiem.esp|0A1B2C") && NPCB::CombatStyles::Valid("@Skyrim.esm|03BE1D"));
                check(NPCB::Voices::Valid("Original") && NPCB::Voices::Valid("MaleNord") && !NPCB::Voices::Valid("FemaleUniqueDelphine"));
                const std::string names[] = {"Delphine", "Esbern", "Ulfric Stormcloak", "Galmar"};
                check(X::Users(names, 1, 1) == "Delphine" && X::Users(names, 2, 2) == "Delphine and Esbern" &&
                    X::Users(names, 3, 3) == "Delphine, Esbern and Ulfric Stormcloak" && X::Users(names, 4, 4) == "Delphine, Esbern, Ulfric Stormcloak and 1 more" &&
                    X::Users(names, 0, 0).empty());
                const auto allOn = NPCB::Settings::Parse("{\"allClasses\": true, \"allStyles\": false, \"allVoices\": true}");
                check(allOn.allClasses && !allOn.allStyles && allOn.allVoices && !NPCB::Settings::Parse("{}").allVoices);
                NPCB::Settings::Values sv; sv.allStyles = true;
                const auto round = NPCB::Settings::Parse(NPCB::Settings::Serialize(sv));
                check(round.allStyles && !round.allClasses && !round.allVoices);
                std::string optionKey; bool optionOn = false;
                check(NPCB::Settings::ParseOption("allVoices=1", optionKey, optionOn) && optionKey == "allVoices" && optionOn &&
                    NPCB::Settings::ParseOption("allClasses=0", optionKey, optionOn) && !optionOn && !NPCB::Settings::ParseOption("allEverything=1", optionKey, optionOn));
                check(Parse("1|4|voice|3|@Skyrim.esm|013ADD").has_value() && Parse("1|4|voice|3|@Skyrim.esm|013ADD")->text == "@Skyrim.esm|013ADD");
            }
            // 0.7.125 Stage L: QSNO's colour preset (iTheme in its [Settings page] section) and the page's own settings.
            {
                namespace Q = NPCB::QsoTheme;
                check(Q::Parse("; comment\n[Settings page]\nbGroupHeadings=1\niTheme=4\nbShowReady=1\n") == 4);
                check(Q::Parse("\xEF\xBB\xBF[Settings page]\r\niTheme=27\r\n") == 27 && Q::Parse("[settings PAGE]\n  ITHEME = 12 ; Volkihar\n") == 12);
                check(Q::Parse("") == -1 && Q::Parse("[Settings page]\nbFullscreen=0\n") == -1 && Q::Parse("iTheme=4\n") == -1);
                check(Q::Parse("[Other]\niTheme=4\n[Settings page]\niTheme=9\n") == 9 && Q::Parse("[Settings page]\niTheme=4\n[Other]\niTheme=9\n") == 4);
                check(Q::Parse("[Settings page]\niTheme=abc\n") == -1 && Q::Parse("[Settings page]\niTheme=-3\n") == -1 && Q::Parse("[Settings page]\niTheme=\n") == -1);
                check(Q::Parse("[Settings page]\niTheme=1234\n") == -1 && Q::Parse("[Settings page]\niTheme=0") == 0 && Q::Parse("[Settings page]\niThemeX=3\n") == -1);
                namespace S = NPCB::Settings;
                S::Values pv;
                bool pc = false;
                check(S::PageOption(pv, "textSize=200", pc) && pc && pv.textSize == 200);
                check(S::PageOption(pv, "textSize=200", pc) && !pc && S::PageOption(pv, "textSize=210", pc) && !pc && pv.textSize == 200);
                check(S::PageOption(pv, "textSize=75", pc) && !pc && S::PageOption(pv, "textSize=60", pc) && !pc && S::PageOption(pv, "textSize=7x", pc) && !pc && pv.textSize == 200);
                check(S::PageOption(pv, "textSize=70", pc) && pc && pv.textSize == 70);
                check(S::PageOption(pv, "spellFilter=so:name,sc:Alteration,lv:3,o:9", pc) && pc && pv.spellFilter == "so:name,sc:Alteration,lv:3,o:9");
                check(S::PageOption(pv, "classFilter=sk:5,p:1", pc) && pc && pv.classFilter == "sk:5,p:1");
                check(S::PageOption(pv, "classFilter=bad\"quote", pc) && !pc && pv.classFilter == "sk:5,p:1" && S::PageOption(pv, "classFilter=", pc) && pc && pv.classFilter.empty());
                check(S::PageOption(pv, "hideSpellPlugin=apocalypse - magic of skyrim.esp", pc) && pc && pv.spellPlugins.size() == 1);
                check(S::PageOption(pv, "hideSpellPlugin=apocalypse - magic of skyrim.esp", pc) && !pc && pv.spellPlugins.size() == 1);
                check(S::PageOption(pv, "hideSpellPlugin=Upper.esp", pc) && !pc && S::PageOption(pv, "hideSpellPlugin=a|b.esp", pc) && !pc && pv.spellPlugins.size() == 1);
                check(S::PageOption(pv, "hidePerkPlugin=requiem.esp", pc) && pc && S::PageOption(pv, "hidePerkPlugin=skyrim.esm", pc) && pv.perkPlugins.size() == 2);
                check(S::PageOption(pv, "unhidePerkPlugin=requiem.esp", pc) && pc && pv.perkPlugins.size() == 1 && pv.perkPlugins[0] == "skyrim.esm");
                check(S::PageOption(pv, "unhideSpellPlugin=*", pc) && pc && pv.spellPlugins.empty() && S::PageOption(pv, "unhideSpellPlugin=*", pc) && !pc);
                check(S::PageOption(pv, "pageImported=1", pc) && pc && pv.pageImported && S::PageOption(pv, "pageImported=1", pc) && !pc);
                check(!S::PageOption(pv, "detailedLog=1", pc) && !S::PageOption(pv, "hideSpell=skyrim.esm|12FCD", pc) && !S::PageOption(pv, "textSize", pc));
                pv.showCk = true;
                const auto pageBack = S::Parse(S::Serialize(pv));
                check(pageBack.textSize == 70 && pageBack.spellFilter == "so:name,sc:Alteration,lv:3,o:9" && pageBack.classFilter.empty() && pageBack.perkPlugins.size() == 1 &&
                    pageBack.perkPlugins[0] == "skyrim.esm" && pageBack.spellPlugins.empty() && pageBack.showCk && pageBack.pageImported);
                check(S::Parse("{}").textSize == 0 && !S::Parse("{}").showCk && !S::Parse("{}").pageImported && S::Parse("{\"textSize\": 85}").textSize == 0 && S::Parse("{\"textSize\": 250}").textSize == 0);
                const auto page = S::PageJson(pageBack);
                check(page.find("\"textSize\":70") != std::string::npos && page.find("\"perkPlugins\":[\"skyrim.esm\"]") != std::string::npos && page.find("\"imported\":true") != std::string::npos);
                std::string ckKey; bool ckOn = false;
                check(S::ParseOption("showCk=1", ckKey, ckOn) && ckKey == "showCk" && ckOn);
                check(S::ValidPageText("so:skill-desc,sc:,lv:0") && !S::ValidPageText("a b") && !S::ValidPageText(std::string(161, 'a')) && S::ValidPluginKey("my mod.esp") && !S::ValidPluginKey(""));
                check(Parse("1|4|setoption|-1|hideSpellPlugin=apocalypse - magic of skyrim.esp").has_value());
            }
            // 0.7.126 Stage L fixes (docs/REVIEW-0.7.125-STAGE-L.md rows 2, 4, 5, 6, 12).
            {
                namespace Q = NPCB::QsoTheme;
                namespace S = NPCB::Settings;
                // row 5: the player's in-game choice first, then [Look] iTheme of QSNO's main INI, then nothing (-1).
                const std::string_view player = "[Settings page]\niTheme=7\n", playerBugOnly = "[Bug report]\nsLastCrashSeen=crash-1.log\n";
                const std::string_view ini = "[General]\niTheme=9\n[Look]\n; 0 Thalmor\niTheme=12\n[Crime]\n", iniNone = "[Look]\n";
                check(Q::Pick(&player, &ini).id == 7 && Q::Pick(&player, &ini).source == Q::Source::Player);
                check(Q::Pick(&playerBugOnly, &ini).id == 12 && Q::Pick(&playerBugOnly, &ini).source == Q::Source::Ini);
                check(Q::Pick(nullptr, &ini).id == 12 && Q::Pick(nullptr, &ini).source == Q::Source::Ini);
                check(Q::Pick(&playerBugOnly, &iniNone).id == -1 && Q::Pick(&playerBugOnly, &iniNone).source == Q::Source::None);
                check(Q::Pick(nullptr, nullptr).id == -1 && Q::Pick(&player, nullptr).id == 7 && Q::Parse(ini, "Look") == 12 && Q::Parse(ini) == -1);
                check(std::string(Q::SourceName(Q::Source::Player)) == "player" && std::string(Q::SourceName(Q::Source::Ini)) == "ini" && std::string(Q::SourceName(Q::Source::None)).empty());
                // row 2: the "(no plugin)" row has a key both sides accept, kept through Settings.json.
                check(S::ValidPluginKey(S::kNoPluginKey) && !S::ValidPluginKey("a\x7F.esp") && !S::ValidPluginKey(std::string(201, 'a')) && S::ValidPluginKey(std::string(200, 'a')));
                S::Values nv; bool nc = false;
                check(S::PageOption(nv, "hidePerkPlugin=<no plugin>", nc) && nc && nv.perkPlugins.size() == 1 && S::PageOption(nv, "hideSpellPlugin=<no plugin>", nc) && nc);
                const auto nback = S::Parse(S::Serialize(nv));
                check(nback.perkPlugins.size() == 1 && nback.perkPlugins[0] == S::kNoPluginKey && nback.spellPlugins.size() == 1 && S::PageJson(nback).find("\"<no plugin>\"") != std::string::npos);
                check(S::PageOption(nv, "unhidePerkPlugin=<no plugin>", nc) && nc && nv.perkPlugins.empty() && S::PageOption(nv, "hidePerkPlugin=", nc) && !nc);
                // row 4: the open hotkey is never Enter, Space, Esc or a key the page steps with (without Ctrl / Alt).
                S::Values kv; // Q / E
                check(S::NavKeysOf(0x12, 0) == std::vector<std::string>{"E"} && S::NavKeysOf(0x12, NPCB::Hotkey::kShift) == std::vector<std::string>{"E"} && S::NavKeysOf(0x12, NPCB::Hotkey::kCtrl).empty() && S::NavKeysOf(0x12, NPCB::Hotkey::kAlt).empty());
                check(S::NavKeysOf(0x02, 0) == std::vector<std::string>{"1"} && S::NavKeysOf(0x4F, 0) == std::vector<std::string>{"1"} && S::NavKeysOf(0xC9, 0) == std::vector<std::string>{"PageUp"} &&
                    S::NavKeysOf(0x49, 0) == (std::vector<std::string>{"9", "PageUp"}) && S::NavKeysOf(0x3B, 0).empty() && S::NavKeysOf(0x1C, 0).empty());
                check(S::HotkeyConflict(0x12, 0, "E", kv).find("Next Actor key") != std::string::npos && S::HotkeyConflict(0x10, NPCB::Hotkey::kShift, "Shift + Q", kv).find("Previous Actor key") != std::string::npos);
                check(S::HotkeyConflict(0x12, NPCB::Hotkey::kCtrl, "Ctrl + E", kv).empty() && S::HotkeyConflict(0x3B, 0, "F1", kv).empty() && S::HotkeyConflict(0x24, 0, "J", kv).empty());
                check(S::HotkeyConflict(0x1C, 0, "Enter", kv).find("Enter") == 0 && S::HotkeyConflict(0x9C, NPCB::Hotkey::kCtrl, "Ctrl + Num Enter", kv).find("Enter") == 0 &&
                    S::HotkeyConflict(0x39, 0, "Space", kv).find("Space") == 0 && S::HotkeyConflict(0x01, 0, "Esc", kv).find("Esc") == 0 && S::HotkeyConflict(0x12, 0, "E", kv).find("unchanged") != std::string::npos);
                kv.nextKey = "PageDown";
                check(S::HotkeyConflict(0x12, 0, "E", kv).empty() && !S::HotkeyConflict(0x51, 0, "Num 3", kv).empty() && !S::HotkeyConflict(0xD1, 0, "Page Down", kv).empty());
                // row 6: Settings.json is replaced in one step through Settings.json.tmp; a failed write keeps the old file.
                namespace fs = std::filesystem;
                std::error_code fe;
                const auto dir = fs::temp_directory_path(fe) / ("npcb-atomic-test-" + std::to_string(GetCurrentProcessId()));
                fs::create_directories(dir, fe);
                const auto file = dir / "Settings.json";
                const auto read = [](const fs::path& p) { std::ifstream in(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(in), {}); };
                check(NPCB::AtomicFile::Write(file, "{\"v\":1}") && read(file) == "{\"v\":1}" && !fs::exists(dir / "Settings.json.tmp"));
                check(NPCB::AtomicFile::Write(file, std::string(300000, 'x')) && read(file).size() == 300000);
                check(NPCB::AtomicFile::Write(file, "{\"v\":2}") && read(file) == "{\"v\":2}");
                fs::create_directories(dir / "Settings.json.tmp", fe); // the temp file cannot be made: the old file must stay
                check(!NPCB::AtomicFile::Write(file, "{\"v\":3}") && read(file) == "{\"v\":2}");
                fs::remove_all(dir, fe);
            }
            // 0.7.79 Hide spell / Hidden spells: Settings.json keeps "<plugin>|<form ID inside it>" keys for every save.
            {
                namespace S = NPCB::Settings;
                check(S::ValidSpellKey("skyrim.esm|12FCD") && S::ValidSpellKey("light.esl|345") && S::ValidSpellKey("mod spells.esp|801") && !S::ValidSpellKey("mod | spells.esp|801"));
                check(!S::ValidSpellKey("Skyrim.esm|12FCD") && !S::ValidSpellKey("skyrim.esm|") && !S::ValidSpellKey("|12FCD") && !S::ValidSpellKey("skyrim.esm|1234567") &&
                    !S::ValidSpellKey("skyrim.esm|12fcd") && !S::ValidSpellKey("sky\"rim.esm|1") && !S::ValidSpellKey("skyrim.esm") && !S::ValidSpellKey(std::string(201, 'a') + "|1"));
                S::Values hv; bool changed = false; std::string message;
                check(S::HideSpellOption(hv, "hideSpell=skyrim.esm|12FCD", changed, message) && changed && hv.hiddenSpells.size() == 1 && message.find("hidden") != std::string::npos);
                check(S::HideSpellOption(hv, "hideSpell=skyrim.esm|12FCD", changed, message) && !changed && message.find("Nothing changed") != std::string::npos);
                check(S::HideSpellOption(hv, "hideSpell=Bad|xyz", changed, message) && !changed && hv.hiddenSpells.size() == 1);
                check(S::HideSpellOption(hv, "hideSpell=light.esl|345", changed, message) && changed && hv.hiddenSpells.size() == 2);
                const auto hround = S::Parse(S::Serialize(hv));
                check(hround.hiddenSpells == hv.hiddenSpells && S::HiddenSpellsJson(hv) == "[\"skyrim.esm|12FCD\",\"light.esl|345\"]");
                check(hround.prevKey == "Q" && hround.hotkey == 0 && S::Parse("{\"hiddenSpells\": [\"a.esp|1\", \"BAD|1\", 7, \"a.esp|1\"], \"hotkey\": 65}").hiddenSpells.size() == 1);
                check(S::Parse("{\"hiddenSpells\": [\"a.esp|1\", \"b.esp|2\"], \"hotkey\": 65}").hotkey == 65 && S::Parse("{\"hiddenSpells\": \"x\"}").hiddenSpells.empty());
                check(S::HideSpellOption(hv, "unhideSpell=skyrim.esm|12FCD", changed, message) && changed && hv.hiddenSpells == std::vector<std::string>{"light.esl|345"});
                check(S::HideSpellOption(hv, "unhideSpell=skyrim.esm|12FCD", changed, message) && !changed && message.find("not hidden") != std::string::npos);
                check(S::HideSpellOption(hv, "unhideSpell=*", changed, message) && changed && hv.hiddenSpells.empty() && message.find("All 1 hidden spell is back") == 0);
                check(S::HideSpellOption(hv, "unhideSpell=*", changed, message) && !changed && !S::HideSpellOption(hv, "allVoices=1", changed, message));
                S::Values many; for (int i = 0; i < 2000; ++i) { many.hiddenSpells.push_back("big mod.esp|" + std::format("{:X}", i + 1)); }
                check(S::Parse(S::Serialize(many)).hiddenSpells.size() == 2000 && S::HideSpellOption(many, "hideSpell=big mod.esp|FFFFF", changed, message) && !changed);
                std::string optionKey; std::string optionValue;
                check(!S::ParseKeyOption("hideSpell=skyrim.esm|12FCD", optionKey, optionValue));
                check(Parse("1|4|setoption|-1|hideSpell=mod spells.esp|801").has_value() && Parse("1|4|setoption|-1|hideSpell=mod spells.esp|801")->text == "hideSpell=mod spells.esp|801");
            }
            // 0.7.80 Keep this NPC's current look: controller 0.3.51's version field carries the saved-look flags.
            {
                std::string looks;
                check(Roster::SplitLooks("0.3.51;looks=00000000000011000000", looks) == "0.3.51" && looks == "00000000000011000000");
                check(Roster::SplitLooks("0.3.50", looks) == "0.3.50" && looks.empty());
                check(Roster::SplitLooks("0.3.51;looks=0101", looks) == "0.3.51" && looks.empty() && Roster::SplitLooks("0.3.51;looks=0000000000001100000x", looks) == "0.3.51" && looks.empty());
                check(!Parse("1|4|keeplook|12|").has_value() && !Parse("1|4|keeplook|-1|").has_value()); // 0.7.94: the verb is gone
            }
            // 0.7.81 automatic look keeping: what counts as "another tool changed the look".
            {
                namespace L = NPCB::Looks;
                L::Fingerprint a; a.valid = true; a.parts = {0x13F00, 0x2A3B, 0x51A0}; L::Sort(a.parts); a.hairColor = 0xE8F; a.faceData = true; a.weight = L::Thousandths(50.0F);
                a.morphs[0] = L::Thousandths(0.25F); a.presets = {1, 2, 0, 3};
                L::Fingerprint b = a;
                check(L::Differences(a, b).empty());
                b.parts = {0x2A3B, 0x13F00, 0x51A0}; L::Sort(b.parts); check(L::Differences(a, b).empty()); // order never counts
                b.parts.push_back(0x99999); L::Sort(b.parts); check(L::Differences(a, b) == "head parts");
                b = a; b.hairColor = 0x1234; b.morphs[3] = 500; check(L::Differences(a, b) == "hair colour, face sliders");
                b = a; b.presets[1] = 7; b.weight = L::Thousandths(100.0F); check(L::Differences(a, b) == "face presets, weight");
                b = a; b.overlays = {0x5}; check(L::Differences(a, b) == "head parts");
                b = a; b.morphs[0] = L::Thousandths(0.2500001F); check(L::Differences(a, b).empty()); // float noise below 1/1000
                check(L::Thousandths(std::numeric_limits<float>::quiet_NaN()) == 0 && L::Thousandths(-0.5F) == -500);
                check(L::kRecord == 'LOOK' && L::kVersion == 1);
            }
            // 0.7.84 (S1): the DLL's own load-time restore decisions (same order and answers as the old Papyrus restore).
            {
                namespace R = NPCB::LookRestore;
                R::Inputs in; in.ready = true; in.hasAssignment = true; in.loaded3D = true; in.raceMatches = true; in.presetExists = true; in.force = true; in.hasFace = true;
                check(R::Decide(in) == R::Outcome::Apply, std::source_location::current()); // first restore after a load: even with a face
                in.force = false; check(R::Decide(in) == R::Outcome::FacePresent);           // later in the session: healthy head left alone
                in.hasFace = false; check(R::Decide(in) == R::Outcome::Apply);               // lost head: repaired
                auto t = in; t.ready = false; check(R::Decide(t) == R::Outcome::NotReady);
                t = in; t.hasAssignment = false; check(R::Decide(t) == R::Outcome::NoAssignment);
                t = in; t.loaded3D = false; check(R::Decide(t) == R::Outcome::Deferred);
                t = in; t.deadOrDisabled = true; check(R::Decide(t) == R::Outcome::Deferred);
                t = in; t.applying = true; check(R::Decide(t) == R::Outcome::Applying);      // per-NPC busy: only this NPC
                t = in; t.raceMatches = false; check(R::Decide(t) == R::Outcome::RaceDiffers);
                t = in; t.keptByOther = true; check(R::Decide(t) == R::Outcome::KeptByOther); // 0.7.81 kept
                t = in; t.keptByOther = true; t.raceMatches = false; check(R::Decide(t) == R::Outcome::RaceDiffers); // old order
                t = in; t.presetExists = false; check(R::Decide(t) == R::Outcome::SnapshotMissing);
                t = in; t.externalHeads = true; check(R::Decide(t) == R::Outcome::SnapshotMissing);
                check(std::string(R::Message(R::Outcome::Apply)) == "Appearance restoration applied." &&
                    std::string(R::Message(R::Outcome::KeptByOther)) == "Look changed by another tool after Actor Builder's. Actor Builder keeps that look." &&
                    std::string(R::Message(R::Outcome::NoAssignment)) == "No appearance assignment for slot.");
                check(R::Settles(R::Outcome::NoAssignment) && R::Settles(R::Outcome::RaceDiffers) && R::Settles(R::Outcome::KeptByOther) &&
                    !R::Settles(R::Outcome::NotReady) && !R::Settles(R::Outcome::Deferred) && !R::Settles(R::Outcome::Applying) &&
                    !R::Settles(R::Outcome::SnapshotMissing) && !R::Settles(R::Outcome::Apply) && !R::Settles(R::Outcome::FacePresent));
                std::uint32_t id = 1;
                check(R::ParseFormID("", id) && id == 0 && R::ParseFormID("80709", id) && id == 0x13B45);
                check(R::ParseFormID("-1358954496", id) && id == 0xAF000000u); // load index 0xAF: Papyrus GetFormID is negative
                check(R::ParseFormID("-1", id) && id == 0xFFFFFFFFu && R::ParseFormID("4294967295", id) && id == 0xFFFFFFFFu);
                check(!R::ParseFormID("12x", id) && !R::ParseFormID("-", id) && !R::ParseFormID("99999999999", id) && !R::ParseFormID("-2147483649", id));
                std::vector<std::string> fields(42);
                fields[0] = "ready"; fields[2 + 17] = "NPCB_Start_KhajiitFemale"; fields[22 + 17] = std::to_string(0x13745);
                fields[2 + 3] = "NPCB_A0123"; // a key without a race: not an assignment
                auto table = R::Parse(fields);
                check(table.valid && table.ready && !table.external && table.Has(17) && table.races[17] == 0x13745 && !table.Has(3) && !table.Has(0) && !table.Has(20) && !table.Has(-1));
                fields[1] = "external"; check(R::Parse(fields).external);
                fields[22 + 5] = "abc"; check(!R::Parse(fields).valid);
                check(!R::Parse(std::vector<std::string>(41)).valid && !R::Parse({}).valid);
                check(R::IsBeastRaceID(0x13740) && R::IsBeastRaceID(0x13745) && !R::IsBeastRaceID(0x13746));
                check(R::IsBeastRaceID(0x088845) && R::IsBeastRaceID(0x08883A) && !R::IsBeastRaceID(0x088794) && !R::IsBeastRaceID(0x0A82B9)); // 0.7.95
                // 0.7.86 regression (0.7.84 bug, user's save 2026-11-23): the game's real answer, recorded through DevBench.
                // Papyrus' shared string table gave back "Ready" and re-cased preset keys; 0.7.84 read "not set up".
                const std::vector<std::string> real{"Ready", "", "NPCB_A43b3732108703c48b4ce098d74fb37ef", "", "", "", "",
                    "NPCB_Accd75c848054cb4d8b0d578dd12ce680", "", "NPCB_Start_HighElfmale", "", "", "", "", "NPCB_Start_Bretonfemale", "",
                    "NPCB_Start_HighElffemale", "", "NPCB_Ac95499f929eff847af6fd11bd81645fa", "NPCB_Start_Khajiitfemale",
                    "NPCB_Start_Redguardfemale", "", "79686", "", "", "", "", "79686", "", "79683", "", "", "", "", "79681", "", "79683", "",
                    "79686", "79685", "79688", ""};
                auto saved = R::Parse(real);
                int looked = 0;
                for (int i = 0; i < 20; ++i) { looked += saved.Has(i) ? 1 : 0; }
                check(saved.valid && saved.ready && !saved.external && looked == 8, std::source_location::current());
                check(saved.Has(17) && saved.races[17] == 0x13745 && saved.presets[17] == "NPCB_Start_Khajiitfemale"); // NPC 18, Khajiit
                check(R::SameText("READY", "ready") && R::SameText("ready", "ready") && R::SameText("eXtErNaL", "external"));
                check(!R::SameText("", "ready") && !R::SameText("read", "ready") && !R::SameText("readyy", "ready") && !R::SameText("Ready ", "ready"));
                auto upper = real; upper[0] = "READY"; upper[1] = "External";
                check(R::Parse(upper).ready && R::Parse(upper).external);
                // Load-time guard: "not set up" + a listed look -> the controller decides; nothing settles on NotReady.
                R::Inputs g; g.ready = false; g.hasAssignment = true;
                check(R::AskControllerInstead(g) && !R::Settles(R::Decide(g)));
                g.hasAssignment = false; check(!R::AskControllerInstead(g));
                g.ready = true; g.hasAssignment = true; check(!R::AskControllerInstead(g));
                // 1.1.0-test36 (item 166): a game in which Actor Builder is set up after the load-time answer said "not set up".
                {
                    R::Table fresh = R::Parse(std::vector<std::string>(43));
                    check(fresh.valid && !fresh.ready);
                    const auto blackFace = [&fresh] {
                        R::Inputs in; in.ready = fresh.ready; in.hasAssignment = fresh.Has(0); in.externalHeads = fresh.external;
                        in.loaded3D = in.raceMatches = in.hasFace = in.presetExists = in.tintMissing = in.ownLook = true;
                        return in;
                    };
                    fresh.Note(0, "", 0, false); check(!fresh.ready && !fresh.Has(0));                 // no look: proves nothing
                    fresh.Note(0, "NPCB_A0123", 0, false); check(!fresh.ready && !fresh.Has(0));       // a key without a race
                    fresh.Note(20, "NPCB_A0123", 0x13746, false); fresh.Note(-1, "NPCB_A0123", 0x13746, false); check(!fresh.ready);
                    fresh.Note(0, "NPCB_A0123", 0x13746, true); check(!fresh.ready && fresh.Has(0));   // still being given
                    check(R::AskControllerInstead(blackFace()));
                    fresh.Note(0, "NPCB_A0123", 0x13746, false); check(fresh.ready && fresh.Has(0) && !fresh.Has(1));
                    check(!R::AskControllerInstead(blackFace()) && R::Decide(blackFace()) == R::Outcome::Apply); // repaired
                    auto other = blackFace(); other.ownLook = false;
                    check(R::Decide(other) == R::Outcome::FacePresent);                                // another tool's look stays
                    fresh.external = true; check(R::Decide(blackFace()) == R::Outcome::SnapshotMissing); // still respected
                    fresh.Note(0, "", 0, false); check(fresh.ready && !fresh.Has(0) && R::Decide(blackFace()) == R::Outcome::NoAssignment);
                }
                // 0.7.92 (S2): the controller's 43rd field (0.3.55); 42 still accepted from older controllers.
                auto s2 = real; s2.push_back("legacy");
                check(R::Parse(s2).valid && R::Parse(s2).legacy && !R::Parse(s2).legacyMissing && R::Parse(s2).presets == R::Parse(real).presets);
                s2.back() = "Missing"; check(R::Parse(s2).valid && R::Parse(s2).legacyMissing && !R::Parse(s2).legacy);
                s2.back() = ""; check(R::Parse(s2).valid && !R::Parse(s2).legacy && !R::Parse(s2).legacyMissing);
                check(!R::Parse(real).legacy && R::Parse(real).valid);
                s2.push_back("x"); check(!R::Parse(s2).valid); // 44 fields: unknown shape
                // 1.1.0-test16: the 28 race starters (20 adult, 8 child), any letter case; nothing else is one.
                {
                    int adults = 0, children = 0;
                    for (const char* race : {"Argonian", "Khajiit", "Breton", "DarkElf", "HighElf", "Imperial", "Nord", "Orc", "Redguard", "WoodElf"}) {
                        for (const char* sex : {"Male", "Female", "male", "FEMALE"}) {
                            const auto starterKey = std::string("NPCB_Start_") + race + sex;
                            const std::string canonical = std::string("NPCB_Start_") + race + (R::SameText(sex, "male") ? "Male" : "Female");
                            check(R::Starter(starterKey) == canonical && R::AdultStarter(starterKey) == canonical && R::ChildStarter(starterKey).empty());
                            check(R::LookFits(false, starterKey) && !R::LookFits(true, starterKey)); // an adult's head never on a child
                            ++adults;
                        }
                    }
                    for (const char* race : {"Nord", "Imperial", "Redguard", "Breton"}) {
                        for (const char* sex : {"Male", "Female", "male", "FEMALE"}) {
                            const auto starterKey = std::string("npcb_start_") + race + "child" + sex;
                            const std::string canonical = std::string("NPCB_Start_") + race + "Child" + (R::SameText(sex, "male") ? "Male" : "Female");
                            check(R::Starter(starterKey) == canonical && R::ChildStarter(starterKey) == canonical && R::AdultStarter(starterKey).empty());
                            check(R::LookFits(true, starterKey) && !R::LookFits(false, starterKey)); // a child's head never on an adult
                            ++children;
                        }
                    }
                    check(adults == 40 && children == 16);
                    for (const char* starterKey : {"", "NPCB_Start_", "NPCB_Start_Nord", "NPCB_Start_NordChild", "NPCB_Start_OrcChildMale", "NPCB_Start_NordVampireMale",
                             "NPCB_Start_NordChildMale2", "xNPCB_Start_NordMale", "NPCB_Legacy_01", "NPCB_A43b3732108703c48b4ce098d74fb37ef"}) {
                        check(R::Starter(starterKey).empty() && R::ChildStarter(starterKey).empty());
                        check(!R::LookFits(true, starterKey) && R::LookFits(false, starterKey)); // own, legacy and unknown looks belong to adults only
                    }
                    // The load-time decision: a look that does not fit the kind of race is never sent, whatever else says yes.
                    R::Inputs c; c.ready = true; c.hasAssignment = true; c.loaded3D = true; c.raceMatches = true; c.presetExists = true; c.force = true; c.hasFace = true;
                    check(R::Decide(c) == R::Outcome::Apply);
                    c.lookFits = false; check(R::Decide(c) == R::Outcome::RaceDiffers);
                    c.hasFace = false; check(R::Decide(c) == R::Outcome::RaceDiffers);
                    c.force = false; check(R::Decide(c) == R::Outcome::RaceDiffers);
                    // The controller's answer for a child slot: the child starter and Actor Builder's child race, whose load
                    // index may be regular (0x80+ = negative in Papyrus) or light (FE...: negative too).
                    auto kids = real;
                    kids[2 + 4] = "npcb_start_nordchildmale"; kids[22 + 4] = std::to_string(static_cast<std::int32_t>(0x9A001510u));
                    kids[2 + 5] = "NPCB_Start_BretonChildFemale"; kids[22 + 5] = std::to_string(static_cast<std::int32_t>(0xFE123513u));
                    const auto withKids = R::Parse(kids);
                    check(withKids.valid && withKids.Has(4) && withKids.races[4] == 0x9A001510u && R::LookFits(true, withKids.presets[4]));
                    check(withKids.Has(5) && withKids.races[5] == 0xFE123513u && R::LookFits(true, withKids.presets[5]));
                    check(withKids.presets[17] == saved.presets[17] && withKids.races[17] == saved.races[17]); // adults unchanged
                    // THE RULE (user 2026-12-11): a face worn while the Actor is a child never becomes its own stored look.
                    const auto look = [](std::initializer_list<const char*> ids) {
                        std::string text = "{\"headParts\": [";
                        for (const char* id : ids) { text += std::string(text.back() == '[' ? "" : ", ") + "{\"formId\": 1, \"formIdentifier\": \"" + id + "\", \"type\": 0}"; }
                        return text + "], \"tintInfo\": null}";
                    };
                    const auto adult = look({"Skyrim.esm|05140E", "Skyrim.esm|05162F", "Skyrim.esm|051631", "Skyrim.esm|0E7AEE"});
                    check(!R::HoldsChildHead(adult) && R::MayKeepLook(false, adult));
                    check(!R::MayKeepLook(true, adult));                                   // on a child race: never, even an adult's head
                    for (const char* part : {"Skyrim.esm|051401", "skyrim.esm|0511CA", "Skyrim.esm|0511cb", "Skyrim.esm|51401"}) {
                        const auto mixed = look({"Skyrim.esm|05162F", part, "Skyrim.esm|0E7AEE"});
                        check(R::HoldsChildHead(mixed) && !R::MayKeepLook(false, mixed) && !R::MayKeepLook(true, mixed)); // one child part is enough
                    }
                    check(!R::HoldsChildHead(look({"Other.esp|051401"})) && !R::HoldsChildHead("") && !R::HoldsChildHead("{\"headParts\": []}")); // another mod's record
                }
                // Legacy keys: NPCB_Legacy_01 .. 20, any letter case (Papyrus may hand back another spelling).
                check(R::LegacyKey(0) == "NPCB_Legacy_01" && R::LegacyKey(9) == "NPCB_Legacy_10" && R::LegacyKey(19) == "NPCB_Legacy_20" && R::LegacyKey(20).empty());
                check(R::LegacySlot("NPCB_Legacy_07") == 6 && R::LegacySlot("npcb_legacy_20") == 19 && R::LegacySlot("NPCB_Legacy_21") == -1 &&
                    R::LegacySlot("NPCB_Legacy_7") == -1 && R::LegacySlot("NPCB_Start_NordMale") == -1 && R::LegacySlot("") == -1);
                // W1: a legacy look goes back at load only over the plugin's new face, or no face; another face stays.
                R::Inputs w; w.ready = true; w.hasAssignment = true; w.loaded3D = true; w.raceMatches = true; w.presetExists = true;
                w.force = true; w.legacyLook = true; w.hasFace = true; w.showsPluginFace = true;
                check(R::Decide(w) == R::Outcome::Apply);
                w.showsPluginFace = false; check(R::Decide(w) == R::Outcome::OtherLook && R::Settles(R::Outcome::OtherLook));
                // 1.0.1-test10 (item 116): a face without a tint texture (black) is no other tool's look: put back.
                w.tintMissing = true; check(R::Decide(w) == R::Outcome::Apply);
                w.force = false; check(R::Decide(w) == R::Outcome::FacePresent);               // black, but not Actor Builder's look: left alone
                // 1.1.0-test30 (item 154): a black face after a cell change is repaired while it is Actor Builder's own look.
                w.ownLook = true; check(R::Decide(w) == R::Outcome::Apply);
                w.legacyLook = false; check(R::Decide(w) == R::Outcome::Apply); w.legacyLook = true;        // every look, not only a legacy one
                w.keptByOther = true; check(R::Decide(w) == R::Outcome::KeptByOther); w.keptByOther = false;
                w.applying = true; check(R::Decide(w) == R::Outcome::Applying); w.applying = false;
                w.tintMissing = false; check(R::Decide(w) == R::Outcome::FacePresent);                      // healthy: never touched
                w.ownLook = false; w.force = true;
                w.hasFace = false; check(R::Decide(w) == R::Outcome::Apply);                   // no face: put back
                w.hasFace = true; w.force = false; check(R::Decide(w) == R::Outcome::FacePresent); // later cell loads, as before
                w.force = true; w.keptByOther = true; check(R::Decide(w) == R::Outcome::KeptByOther); // the 0.7.81 mark still first
                w.keptByOther = false; w.legacyLook = false; check(R::Decide(w) == R::Outcome::Apply); // Actor Builder's own looks: as before
                check(std::string(R::Message(R::Outcome::OtherLook)) == "Not Actor Builder's new starting face: another tool's look is kept.");
                // The old plugin skin tone a legacy look carries (NPCB_Legacy_01: 4289169018 = FFA7867A).
                std::uint32_t argb = 0;
                const std::string jslot = "{\n   \"tintInfo\": [\n      {\n         \"color\": 4289169018,\n         \"index\": 1\n      }\n   ]\n}";
                check(R::LegacySkinTone(jslot, argb) && argb == 0xFFA7867Au);
                check(!R::LegacySkinTone("{\"tintInfo\": [], \"other\": {\"color\": 5}}", argb) && !R::LegacySkinTone("{\"headParts\": []}", argb) &&
                    !R::LegacySkinTone("{\"tintInfo\": [{\"color\": 99999999999}]}", argb) && !R::LegacySkinTone("{\"tintInfo\": [{\"color\": \"x\"}]}", argb));
                // 0.7.95 keep-face skin fix: an NPC capture's "tintInfo": null gets the NPC's current body tone.
                {
                    const std::string captured = "{\n   \"headParts\": [\n      {\n         \"formIdentifier\": \"Skyrim.esm|0E7AEE\",\n         \"type\": 2\n      },\n"
                        "      {\n         \"formIdentifier\": \"Skyrim.esm|05162F\",\n         \"type\": 1\n      }\n   ],\n   \"tintInfo\": null,\n   \"version\": 3\n}";
                    const auto toned = R::WithSkinTone(captured, 0xFF4A3B2Cu);
                    check(toned != captured && toned.find("\"tintInfo\": [{\"color\": 4283054892, \"index\": 1, \"texture\": \"Actors\\\\Character\\\\Character Assets\\\\TintMasks\\\\SkinTone.dds\"}]") != std::string::npos);
                    check(R::LegacySkinTone(toned, argb) && argb == 0xFF4A3B2Cu);         // reads back
                    check(toned.find("\"version\": 3") != std::string::npos && toned.find("null") == std::string::npos && toned.find("\"headParts\"") != std::string::npos); // still whole
                    check(R::WithSkinTone(jslot, 0xFF000000u) == jslot);                  // an existing tintInfo stays
                    check(R::WithSkinTone("{\"headParts\": []}", 0xFF000000u) == "{\"headParts\": []}");
                    check(R::WithSkinTone("{\"tintInfo\": nullish}", 1) == "{\"tintInfo\": nullish}");
                    // 0.7.95 vampire eyes: the eyes of the look Actor Builder last gave the NPC, from its preset.
                    // 0.7.97: a preset's head part entries in order (RaceMenu's "type" field is not the head part type).
                    check((R::PresetHeadPartIds(captured) == std::vector<std::string>{"Skyrim.esm|0E7AEE", "Skyrim.esm|05162F"}));
                    check(R::PresetHeadPartIds("{\"tintInfo\": null}").empty() && (R::PresetHeadPartIds("{\"headParts\": [ {\"type\": 0}, {\"formIdentifier\": \"A.esp|1\"} ]}") == std::vector<std::string>{"", "A.esp|1"}));
                    std::string plugin;
                    std::uint32_t local = 0;
                    check(R::SplitFormIdentifier("Skyrim.esm|0E7AEE", plugin, local) && plugin == "Skyrim.esm" && local == 0x0E7AEE);
                    // 0.7.96 (fix B): the race look: every entry of one type rewritten; the key is the same every session.
                    // 0.7.97: rewrite one entry by its position.
                    const auto vampireLook = R::WithHeadPartAt(captured, 0, 0x06006F88u, "Dawnguard.esm|006F88");
                    check((R::PresetHeadPartIds(vampireLook) == std::vector<std::string>{"Dawnguard.esm|006F88", "Skyrim.esm|05162F"}));
                    check(R::LegacySkinTone(R::WithSkinTone(vampireLook, 0xFF112233u), argb) && argb == 0xFF112233u);
                    check(R::WithHeadPartAt(captured, 2, 1, "A.esp|1") == captured && R::WithHeadPartAt("{\"tintInfo\": null}", 0, 1, "A.esp|1") == "{\"tintInfo\": null}");
                    const std::string twoEyes = "{\"actor\": {\"hairColor\": 5328185, \"weight\": 50}, \"headParts\": [{\"formId\": 33582980, \"formIdentifier\": \"Dawnguard.esm|006F84\", \"type\": 0}, {\"formId\": 2, \"formIdentifier\": \"Skyrim.esm|000002\", \"type\": 1}]}";
                    const auto second = R::WithHeadPartAt(twoEyes, 1, 100691848u, "B.esp|000009");
                    check(second.find("\"formId\": 100691848, \"formIdentifier\": \"B.esp|000009\", \"type\": 1") != std::string::npos &&
                        second.find("\"formId\": 33582980, \"formIdentifier\": \"Dawnguard.esm|006F84\"") != std::string::npos);
                    // 0.7.101: the head texture set in a snapshot (dropped when it is a race default and the setting is on).
                    {
                        const std::string plain = "{\"actor\": {\"hairColor\": 5, \"weight\": 50}, \"headParts\": []}";
                        check(R::HeadTextureOf(plain).empty() && R::HeadTextureOf("{\"headParts\": []}").empty());
                        const auto textured = R::WithHeadTexture(plain, "Skyrim.esm|0A7EEB");
                        check(R::HeadTextureOf(textured) == "Skyrim.esm|0A7EEB" && textured.find("\"actor\": {\"headTexture\": \"Skyrim.esm|0A7EEB\", \"hairColor\"") != std::string::npos);
                        check(R::HeadTextureOf(R::WithHeadTexture(textured, "Skyrim.esm|000123")) == "Skyrim.esm|000123");
                        check(R::WithHeadTexture(textured, "") == plain && R::WithHeadTexture(plain, "") == plain);
                        const std::string last = "{\"actor\": {\"weight\": 50, \"headTexture\": \"A.esp|1\"}}";
                        check(R::WithHeadTexture(last, "") == "{\"actor\": {\"weight\": 50}}" && R::WithHeadTexture("{\"actor\": {\"headTexture\": \"A.esp|1\"}}", "") == "{\"actor\": {}}");
                        check(R::WithHeadTexture("{\"actor\": {}}", "A.esp|2") == "{\"actor\": {\"headTexture\": \"A.esp|2\"}}" && R::WithHeadTexture("{\"headParts\": []}", "A.esp|2") == "{\"headParts\": []}");
                        check(R::HeadTextureOf("{\"headParts\": [], \"headTexture\": \"A.esp|3\"}").empty()); // only inside "actor"
                    }
                    // 0.7.100: the hair colour a snapshot keeps (Keep current face lost it after a starter face).
                    {
                        const std::string captured2 = "{\n   \"actor\": {\n      \"hairColor\": 5328185,\n      \"weight\": 50\n   },\n   \"headParts\": []\n}";
                        std::uint32_t rgb = 0;
                        check(R::HairColorOf(captured2, rgb) && rgb == 0x514D39u);
                        const auto dark = R::WithHairColor(captured2, 0x272623u);
                        check(R::HairColorOf(dark, rgb) && rgb == 0x272623u && dark.find("\"weight\": 50") != std::string::npos && dark.find("5328185") == std::string::npos);
                        check(!R::HairColorOf("{\"actor\": {\"weight\": 50}}", rgb) && R::WithHairColor("{\"actor\": {\"weight\": 50}}", 1) == "{\"actor\": {\"weight\": 50}}");
                        check(!R::HairColorOf("{\"headParts\": [], \"hairColor\": 5}", rgb)); // only inside "actor"
                        // 0.7.117: RaceMenu's own snapshot of a record without a hair colour (0815 NPC 20).
                        const std::string noHair = "{\n   \"actor\" : {\n      \"weight\" : 50\n   },\n   \"headParts\" : []\n}";
                        const auto added = R::WithHairColorAdded(noHair, 4338989u);
                        check(R::HairColorOf(added, rgb) && rgb == 4338989u && added.find("\"weight\" : 50") != std::string::npos && added.find("\"headParts\"") != std::string::npos);
                        check(added.find("\"hairColor\": 4338989, ") != std::string::npos);
                        check(R::HairColorOf(R::WithHairColorAdded(captured2, 0x272623u), rgb) && rgb == 0x272623u);
                        const auto emptyActor = R::WithHairColorAdded("{\"actor\": {}}", 7);
                        check(emptyActor == "{\"actor\": {\"hairColor\": 7}}");
                        check(R::WithHairColorAdded("{\"headParts\": []}", 7) == "{\"headParts\": []}");
                    }
                    const auto derived = R::DerivedKey("NPCB_Start_NordMale", {0x06006F88u});
                    check(derived.size() == 38 && derived.rfind("NPCB_A", 0) == 0 && derived == R::DerivedKey("npcb_start_nordmale", {0x06006F88u}));
                    check(derived != R::DerivedKey("NPCB_Start_NordMale", {0x0E7AEBu}) && derived != R::DerivedKey("NPCB_Start_NordFemale", {0x06006F88u}));
                    check(derived.find_first_not_of("0123456789abcdef", 6) == std::string::npos);
                    check(R::SplitFormIdentifier("Kala.esp|a2f", plugin, local) && local == 0xA2F && !R::SplitFormIdentifier("Skyrim.esm0E7AEE", plugin, local) &&
                        !R::SplitFormIdentifier("|12", plugin, local) && !R::SplitFormIdentifier("A.esp|xyz", plugin, local) && !R::SplitFormIdentifier("A.esp|123456789", plugin, local));
                }
            }
            // 0.7.95 (vampires): the shared race table (docs/PLAN-VAMPIRISM-BUILD.md section 1).
            {
                namespace T = NPCB::RaceTable;
                const auto keys = T::Keys();
                check(keys.size() == 20 && T::kCount == 20 && keys[0] == "Argonian" && keys[1] == "ArgonianVampire" && keys[12] == "Nord" && keys[13] == "NordVampire" && keys[19] == "WoodElfVampire");
                const std::pair<const char*, std::uint32_t> pairs[] = {{"Nord", 0x088794}, {"Breton", 0x08883C}, {"DarkElf", 0x08883D}, {"HighElf", 0x088840},
                    {"Imperial", 0x088844}, {"Redguard", 0x088846}, {"WoodElf", 0x088884}, {"Orc", 0x0A82B9}, {"Khajiit", 0x088845}, {"Argonian", 0x08883A}};
                for (const auto& [raceKey, vampire] : pairs) {
                    const auto normal = T::RaceOf(raceKey);
                    check(normal >= 0x13740 && normal <= 0x13749 && T::RaceOf(std::string(raceKey) + "Vampire") == vampire);
                    check(T::VampireOf(normal) == vampire && T::NormalOf(vampire) == normal && T::NormalOf(T::VampireOf(normal)) == normal && T::NormalOf(normal) == normal);
                    check(T::IsVampire(vampire) && !T::IsVampire(normal) && T::IsMenuRace(vampire) && T::IsMenuRace(normal));
                    check(T::KeyOf(normal) == raceKey && T::KeyOf(vampire) == std::string(raceKey) + "Vampire");
                }
                int beasts = 0;
                for (const auto& tableKey : keys) { beasts += T::IsBeast(T::RaceOf(tableKey)) ? 1 : 0; check(T::ValidKey(tableKey)); }
                // 0.7.101: Remove the vampire face applies to the eight human, elf and orc vampire races only.
                int optional = 0;
                for (const auto& tableKey : keys) { optional += T::FaceOptionalKey(tableKey) ? 1 : 0; }
                check(optional == 8 && T::FaceOptional(0x08883D) && T::FaceOptionalKey("NordVampire") && !T::FaceOptionalKey("Nord") &&
                    !T::FaceOptionalKey("KhajiitVampire") && !T::FaceOptionalKey("ArgonianVampire") && !T::FaceOptional(0x13742) && !T::FaceOptional(0));
                check(beasts == 4 && T::IsBeast(0x13740) && T::IsBeast(0x13745) && T::IsBeast(0x088845) && T::IsBeast(0x08883A) && !T::IsBeast(0x13746) && !T::IsBeast(0));
                check(T::RaceOf("Vampire") == 0 && T::RaceOf("KhajiitRaceVampire") == 0 && T::RaceOf("") == 0 && T::KeyOf(0x99) == "" && !T::IsMenuRace(0x0A82BA)); // ElderRaceVampire: not offered
                check(T::Label(0x08883D) == "Dark Elf vampire" && T::Label(0x13742) == "Dark Elf" && T::Label(0x088844, "Imperial") == "Imperial vampire" &&
                    T::Label(0x0A82B9, "Orsimer") == "Orsimer vampire" && T::Label(0x99, "Custom") == "Custom");
                // Vampiric Drain: the vanilla NPC tiers by template level (1, 6, 12, 20, 28, 38, 48, 60).
                check(T::DrainTier(1) == 0 && T::DrainTier(5) == 0 && T::DrainTier(6) == 1 && T::DrainTier(11) == 1 && T::DrainTier(12) == 2 && T::DrainTier(27) == 3 &&
                    T::DrainTier(28) == 4 && T::DrainTier(47) == 5 && T::DrainTier(48) == 6 && T::DrainTier(59) == 6 && T::DrainTier(60) == 7 && T::DrainTier(200) == 7 && T::DrainTier(0) == 0);
                // Extras: a vampire race adds what is missing, a normal race removes what is there, a missing record is skipped.
                std::vector<T::Extra> owned{{11, false}, {12, true}, {0, false}, {14, true}, {15, false}};
                auto plan = T::PlanExtras(owned, {0, 1, 2, 4});
                check((plan.add == std::vector<std::uint32_t>{11, 15}) && (plan.remove == std::vector<std::uint32_t>{14}) && plan.skipped == 1);
                plan = T::PlanExtras(owned, {});
                check(plan.add.empty() && (plan.remove == std::vector<std::uint32_t>{12, 14}) && plan.skipped == 0);
                owned = {{21, true}, {22, true}, {23, false}};
                plan = T::PlanExtras(owned, {0, 1, 2}); // level-up: the old drain tier stays only if still wanted
                check((plan.add == std::vector<std::uint32_t>{23}) && plan.remove.empty());
                plan = T::PlanExtras(owned, {0, 2});
                check((plan.add == std::vector<std::uint32_t>{23}) && (plan.remove == std::vector<std::uint32_t>{22}));
                // Overlay eyes: the race list's eyes (and a differing mouth) on an overlay race, nothing on a normal race.
                const std::vector<T::Part> raceList{{0x051631, T::kMisc}, {0x006F8A, T::kFace}, {0x006F88, T::kEyes}};
                const std::vector<T::Part> own{{0x05140E, 3}, {0x05162F, T::kFace}, {0x051631, T::kMisc}, {0x0E7AEE, T::kEyes}, {0x051508, 6}};
                auto swaps = T::OverlaySwaps(true, raceList, own);
                check(swaps.size() == 1 && swaps[0].from.id == 0x0E7AEE && swaps[0].to.id == 0x006F88 && swaps[0].to.type == T::kEyes); // same mouth: only the eyes
                check(T::OverlaySwaps(false, raceList, own).empty());                    // no overlay flag: nothing
                const std::vector<T::Part> fangs{{0x0BEEF1, T::kMisc}, {0x006F88, T::kEyes}};
                swaps = T::OverlaySwaps(true, fangs, own);
                check(swaps.size() == 2 && swaps[1].from.id == 0x051631 && swaps[1].to.id == 0x0BEEF1);  // a differing mouth too
                const std::vector<T::Part> twoMisc{{0x1, T::kMisc}, {0x2, T::kMisc}, {0x0E7AEE, T::kEyes}};
                check(T::OverlaySwaps(true, fangs, twoMisc).size() == 1);                 // mouth left alone when unclear
                const std::vector<T::Part> vampireEyes{{0x006F88, T::kEyes}};
                check(T::OverlaySwaps(true, raceList, vampireEyes).empty());               // already the race's eyes
                check(T::OverlaySwaps(true, raceList, {}).size() == 1 && T::OverlaySwaps(true, raceList, {})[0].from.id == 0); // no eyes of its own
                check(T::OverlaySwaps(true, {}, own).empty());
                // 0.7.96 sun penalty left behind: only a shortfall, at most what the sun abilities can take.
                check(T::SunLeftoverFix(-50.0F, 0.0F, 100.0F) == 50.0F && T::SunLeftoverFix(-75.0F, -25.0F, 100.0F) == 50.0F);
                check(T::SunLeftoverFix(0.0F, 0.0F, 100.0F) == 0.0F && T::SunLeftoverFix(-0.4F, 0.0F, 100.0F) == 0.0F);   // clean
                check(T::SunLeftoverFix(20.0F, 0.0F, 100.0F) == 0.0F);                                                  // a gain: not ours
                check(T::SunLeftoverFix(-150.0F, 0.0F, 100.0F) == 0.0F && T::SunLeftoverFix(-100.0F, 0.0F, 100.0F) == 100.0F); // more than the sun can take: not ours
                check(T::SunLeftoverFix(-100.0F, -100.0F, 100.0F) == 0.0F);                                             // the penalty is real (active)
            }
            // 0.7.92 (S2, W1): the plugin's starting face is recognised by head parts and sliders; the log fingerprint.
            {
                namespace L = NPCB::Looks;
                L::Fingerprint p; p.valid = true; p.parts = {0x24259, 0x51410}; p.faceData = true; p.morphs[0] = -200; p.presets[1] = 3;
                L::Fingerprint q = p; q.hairColor = 0x55; q.weight = 50000;
                check(L::SameFace(p, q));                         // weight / hair colour don't matter
                q = p; q.parts.push_back(0x99999); check(!L::SameFace(p, q));
                q = p; q.morphs[4] = 300; check(!L::SameFace(p, q));
                q = p; q.presets[0] = 1; check(!L::SameFace(p, q));
                q = p; q.overlays = {0x1}; check(!L::SameFace(p, q));
                check(!L::SameFace(L::Fingerprint{}, L::Fingerprint{})); // nothing recorded is never "the plugin's face"
                check(L::Summary(p) == L::Summary(p) && L::Summary(p) != L::Summary(q) && L::Summary(L::Fingerprint{}) == "no record");
                check(L::Summary(p).rfind("head parts ", 0) == 0 && L::Summary(p).find("(2)") != std::string::npos);
            }
            // 0.7.82: NPA's "Revert to vanilla" right after Reset changes only the hair colour: still Actor Builder's look.
            {
                namespace L = NPCB::Looks;
                L::Fingerprint a; a.valid = true; a.parts = {0x2A3B, 0x51A0}; a.hairColor = 0xE8F; a.faceData = true;
                L::Fingerprint b = a; b.hairColor = 0x1234;
                check(!L::ChangedByOtherTool(a, true, b) && L::ChangedByOtherTool(a, false, b)); // only after Reset
                check(!L::ChangedByOtherTool(a, true, a) && !L::ChangedByOtherTool(a, false, a));
                b.weight = 500; check(L::ChangedByOtherTool(a, true, b)); // hair colour + more = another tool
                b = a; b.parts.push_back(0x99999); check(L::ChangedByOtherTool(a, true, b));
                b = a; b.morphs[2] = 300; check(L::ChangedByOtherTool(a, true, b));
                check(L::kOriginalRecord == 'LKOR' && L::kOriginalVersion == 1 && L::kOriginalRecord != L::kRecord);
                // Reset pop-ups: the NPA note only with NPA installed, and only when Actor Builder cannot vouch for the look.
                check(!L::ResetNeedsNpaNote(false, true, true, true) && !L::ResetNeedsNpaNote(false, false, false, false));
                check(!L::ResetNeedsNpaNote(true, false, true, false));
                check(L::ResetNeedsNpaNote(true, true, false, false) && L::ResetNeedsNpaNote(true, false, false, false) && L::ResetNeedsNpaNote(true, false, true, true));
            }
            // 0.7.79 SKSE Menu Framework page: the next key while it waits for a hotkey.
            {
                namespace H = NPCB::Hotkey;
                check(H::CaptureStep(0x2A) == H::Capture::Ignore && H::CaptureStep(0x1D) == H::Capture::Ignore && H::CaptureStep(0xB8) == H::Capture::Ignore);
                check(H::CaptureStep(1) == H::Capture::Cancel && H::CaptureStep(0x4C) == H::Capture::Set && H::CaptureStep(0x41) == H::Capture::Set && H::CaptureStep(0x29) == H::Capture::Set && !H::Valid(0x29));
            }
            // 0.7.63 hotkey: key names, combos, settings, commands.
            {
                namespace H = NPCB::Hotkey;
                check(H::Text(0x41, 0) == "F7" && H::Text(0x41, H::kCtrl | H::kShift) == "Ctrl + Shift + F7" && H::Text(0x25, H::kAlt) == "Alt + K");
                check(H::Text(0x02, 0) == "1" && H::Text(0x2C, 0) == "Z" && H::Text(0x58, 0) == "F12" && H::Text(0xD3, 0) == "Delete" && H::Text(0xC8, 0) == "Up");
                check(H::Text(0, 0).empty() && H::Text(1, 0).empty() && H::Text(0x29, 0).empty() && H::Text(0x1D, 0).empty() && H::Text(0x36, H::kCtrl).empty());
                check(H::ModifierOf(0x9D) == H::kCtrl && H::ModifierOf(0x2A) == H::kShift && H::ModifierOf(0xB8) == H::kAlt && H::ModifierOf(0x41) == 0);
                check(H::KeyName(0x60) == "Key 60" && H::Valid(0x3B) && !H::Valid(0x100));
                const auto hk = NPCB::Settings::Parse("{\"hotkey\": 65, \"hotkeyModifiers\": 3}");
                check(hk.hotkey == 65 && hk.hotkeyModifiers == 3 && NPCB::Settings::Parse("{}").hotkey == 0);
                check(NPCB::Settings::Parse("{\"hotkey\": 999, \"hotkeyModifiers\": 3}").hotkey == 0 && NPCB::Settings::Parse("{\"hotkey\": 999, \"hotkeyModifiers\": 3}").hotkeyModifiers == 0);
                check(NPCB::Settings::Parse("{\"hotkey\": 65, \"hotkeyModifiers\": 9}").hotkeyModifiers == 0 && NPCB::Settings::Parse("{\"hotkey\": -5}").hotkey == 0);
                NPCB::Settings::Values hv;
                hv.hotkey = 65; hv.hotkeyModifiers = 4;
                check(NPCB::Settings::Parse(NPCB::Settings::Serialize(hv)).hotkey == 65 && NPCB::Settings::Parse(NPCB::Settings::Serialize(hv)).hotkeyModifiers == 4);
                check(Parse("1|4|hotkeycapture|-1|").has_value() && Parse("1|4|hotkeyclear|-1|").has_value() && !Parse("1|4|hotkeycapture|2|") && !Parse("1|4|hotkeyclear|-1|x"));
            }
            // 0.7.60 Requiem perks: SPID rule lines as Requiem Auto NPC Patcher writes them.
            check(Parse("1|4|perksinfo|3|").has_value() && !Parse("1|4|perksinfo|-1|") && !Parse("1|4|perksinfo|3|x"));
            {
                namespace R = NPCB::RequiemRules;
                const std::string ini = "\xEF\xBB\xBF;comment\r\n"
                    "Keyword = reqRebalanceUsesMagic|reqClassIsBattleMage,reqClassIsPureMage\r\n"
                    "Keyword = reqRebalanceUsesWeapons|reqClassIsBattleMage,reqClassIsWarrior\r\n"
                    "Keyword = reqRebalanceDerivedPlayable|reqRaceIsDefaultRace+ActorRebalancedForRequiem,-Vampire\r\n"
                    "Keyword = reqRebalanceDerivedPlayable|ElderRace+ActorRebalancedForRequiem,-Vampire\r\n"
                    "Keyword = reqClassIsWarrior|ActorRebalancedForRequiem|0x13176~Skyrim.esm,0x1CE16~Skyrim.esm\r\n"
                    "Keyword = reqClassIsBattleMage|ActorRebalancedForRequiem|0x13177~Skyrim.esm\r\n"
                    "Keyword = reqClassIsPureMage|ActorRebalancedForRequiem|0x1CE14~Skyrim.esm\r\n"
                    "Keyword = reqRaceIsDefaultRace|-Vampire|0x13740~Skyrim.esm,0x13746~Skyrim.esm\r\n"
                    "Spell = 0x88C~RequiemPatcherKeyword.esp|reqClassIsWarrior+reqRebalanceDerivedPlayable,-reqRebalanceIgnoreHealth\r\n"
                    "Spell = 0x8AB~RequiemPatcherKeyword.esp|reqClassIsPureMage+reqRebalanceDerivedPlayable,-reqRebalanceIgnoreHealth\r\n"
                    "Perk = 0x18A66F~Requiem.esp|reqRebalanceUsesMagic+reqRebalanceDerivedPlayable,-reqRebalanceIgnorePerks\r\n"
                    "Perk = 0x79355~Skyrim.esm|reqRebalanceUsesWeapons+reqRebalanceDerivedPlayable,-reqRebalanceIgnorePerks\r\n"
                    "Perk = 0xBCD2A~Skyrim.esm|reqRebalanceDerivedPlayable,-reqRebalanceIgnorePerks\r\n"
                    "Perk = 0x8D9~RequiemPatcherKeyword.esp|ActorRebalancedForRequiem,-reqRebalanceIgnorePerks|FalmerRace|NONE|NONE|NONE|NONE\r\n"
                    "Perk = 0x8D2~RequiemPatcherKeyword.esp|reqRaceIsFalmerRace,-reqRebalanceIgnorePerks\r\n"
                    "Perk = 0x1~X.esp|ActorRebalancedForRequiem|NONE|5/20\r\n"
                    "Item = 0x2~X.esp|NONE\r\n"
                    "Perk = 0x79355~Skyrim.esm|ActorRebalancedForRequiem"; // no newline at the end, duplicate perk
                const auto parsed = R::Parse(ini);
                check(parsed.rules.size() == 16 && parsed.unsupported == 1 && parsed.ignored == 1);
                check(parsed.rules[0].kind == R::Kind::Keyword && parsed.rules[0].strings.any.size() == 2 && parsed.rules[2].strings.any[0].size() == 2 &&
                    parsed.rules[2].strings.none.size() == 1 && parsed.rules[2].strings.none[0][0] == "Vampire" && parsed.rules[4].forms.any.size() == 2);
                check(parsed.rules[13].forms.any.size() == 1 && parsed.rules[13].forms.any[0][0] == "FalmerRace" && parsed.rules[15].line == 19);
                auto rnpc = [](std::string cls, std::string race, std::set<std::string> keywords) {
                    R::Npc rn;
                    rn.keywords = std::move(keywords);
                    rn.formMatches = [cls, race](const std::string& token) { return token == cls || R::Lower(token) == R::Lower(race); };
                    return rn;
                };
                const std::vector<std::string> forced{"ActorRebalancedForRequiem"};
                // Barbarian Nord: Requiem warrior: weapon perks + the all-playable perk + the warrior health ability, no mage perk.
                const auto warrior = R::Evaluate(parsed.rules, rnpc("0x1CE16~Skyrim.esm", "0x13746~Skyrim.esm", {"actortypenpc"}), forced);
                check(R::Category(warrior) == "Warrior" && warrior.keywords.contains("reqrebalancederivedplayable") && warrior.keywords.contains("reqrebalanceusesweapons"));
                check((warrior.perks == std::vector<std::string>{"0x79355~Skyrim.esm", "0xBCD2A~Skyrim.esm"}) && (warrior.spells == std::vector<std::string>{"0x88C~RequiemPatcherKeyword.esp"}));
                // Spellsword: battle mage: weapon and magic perks, no attribute ability in this sample.
                const auto battle = R::Evaluate(parsed.rules, rnpc("0x13177~Skyrim.esm", "0x13740~Skyrim.esm", {}), forced);
                check(R::Category(battle) == "Battle mage" && battle.perks.size() == 3 && battle.perks[0] == "0x18A66F~Requiem.esp" && battle.spells.empty());
                const auto mage = R::Evaluate(parsed.rules, rnpc("0x1CE14~Skyrim.esm", "0x13746~Skyrim.esm", {}), forced);
                check(R::Category(mage) == "Pure mage" && mage.perks.size() == 3 && mage.spells.size() == 1 && mage.spells[0] == "0x8AB~RequiemPatcherKeyword.esp");
                // Vampire keyword: not "derived playable": no class perks; the ignore keywords: no perks or abilities from those rules.
                const auto vampire = R::Evaluate(parsed.rules, rnpc("0x1CE16~Skyrim.esm", "0x13746~Skyrim.esm", {"vampire"}), forced);
                check(!vampire.keywords.contains("reqrebalancederivedplayable") && (vampire.perks == std::vector<std::string>{"0x79355~Skyrim.esm"}));
                // 0.7.95 (user 2026-11-25/26): an Actor on a vampire race is evaluated with its NORMAL race (RequiemPerks.cpp
                // RuleRace): no Vampire keyword, so the same class perks and attribute abilities as on the normal race.
                {
                    const auto normalRace = std::format("0x{:X}~Skyrim.esm", NPCB::RaceTable::NormalOf(0x088794));
                    const auto substituted = R::Evaluate(parsed.rules, rnpc("0x1CE16~Skyrim.esm", normalRace, {"actortypenpc"}), forced);
                    check(normalRace == "0x13746~Skyrim.esm" && substituted.perks == warrior.perks && substituted.spells == warrior.spells && R::Category(substituted) == "Warrior");
                    const std::string vampireRule = "Keyword = reqRaceIsDefaultRace|-Vampire|0x13746~Skyrim.esm\r\nSpell = 0x8A5~RequiemPatcherKeyword.esp|Vampire+ActorRebalancedForRequiem\r\n";
                    const auto vparsed = R::Parse(vampireRule);
                    const auto asNormal = R::Evaluate(vparsed.rules, rnpc("0x1CE16~Skyrim.esm", normalRace, {}), forced);
                    const auto asVampire = R::Evaluate(vparsed.rules, rnpc("0x1CE16~Skyrim.esm", "0x88794~Skyrim.esm", {"vampire"}), forced);
                    check(asNormal.spells.empty() && (asVampire.spells == std::vector<std::string>{"0x8A5~RequiemPatcherKeyword.esp"})); // 0x8A5 only with Vampire
                }
                const auto ignored = R::Evaluate(parsed.rules, rnpc("0x1CE16~Skyrim.esm", "0x13746~Skyrim.esm", {"reqrebalanceignoreperks", "reqrebalanceignorehealth"}), forced);
                check(ignored.perks.size() == 1 && ignored.spells.empty());
                // Without the forced keyword (an NPC Requiem's patcher never saw): nothing, as in the game before 0.7.60.
                const auto nothing = R::Evaluate(parsed.rules, rnpc("0x1CE16~Skyrim.esm", "0x13746~Skyrim.esm", {}), {});
                check(nothing.perks.empty() && nothing.spells.empty() && R::Category(nothing).empty());
                // A race by editor ID; a class on no list: no category.
                const auto falmer = R::Evaluate(parsed.rules, rnpc("0x99~X.esp", "FalmerRace", {}), forced);
                check((falmer.perks == std::vector<std::string>{"0x8D9~RequiemPatcherKeyword.esp", "0x79355~Skyrim.esm"}) && R::Category(falmer).empty());
                // 0.7.76 "Guess from skills": a class on no list gets a type from its skill weights, then the base rules apply.
                {
                    const std::uint8_t warriorClass[18]{3, 2, 0, 2, 1, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};     // Alusannah - Warrior style
                    const std::uint8_t mageClass[18]{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 2, 2, 3, 1, 1, 1};
                    const std::uint8_t spellsword[18]{2, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 2, 0, 1, 0};      // 4 weapon/armour, 4 magic
                    const std::uint8_t mostlyWeapons[18]{3, 0, 0, 2, 0, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0};   // magic 2 of 10 = 20%
                    const std::uint8_t mostlyMagic[18]{1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 3, 0, 0, 0};     // magic 5 of 6
                    const std::uint8_t thief[18]{0, 0, 0, 0, 0, 0, 0, 3, 3, 3, 1, 2, 0, 0, 0, 0, 0, 1};
                    check(R::GuessFromSkills(warriorClass).category == "Warrior" && R::GuessFromSkills(warriorClass).keyword == "reqClassIsWarrior");
                    check(R::GuessFromSkills(mageClass).category == "Pure mage" && R::GuessFromSkills(mageClass).keyword == "reqClassIsPureMage");
                    check(R::GuessFromSkills(spellsword).category == "Battle mage" && R::GuessFromSkills(spellsword).keyword == "reqClassIsBattleMage");
                    check(R::GuessFromSkills(mostlyWeapons).category == "Warrior" && R::GuessFromSkills(mostlyMagic).category == "Pure mage");
                    check(R::GuessFromSkills(thief).category.empty() && R::GuessFromSkills(thief).keyword.empty());
                    const auto guess = R::GuessFromSkills(warriorClass);
                    const auto guessed = R::Evaluate(parsed.rules, rnpc("0x840~Requiem - More Unique Enemies.esp", "0x13746~Skyrim.esm", {}),
                        {"ActorRebalancedForRequiem", guess.keyword});
                    check(R::Category(guessed) == "Warrior" && (guessed.perks == warrior.perks) && (guessed.spells == warrior.spells));
                }
                check(R::ParseFilter("NONE").Empty() && R::ParseFilter(" ").Empty() && R::ParseFilter("a+b,-c,d").any.size() == 2);
                R::Npc partial;
                partial.keywords = {"reqrebalanceusesmagic"};
                check(R::StringPartMatches("*usesmag", partial, {}) && !R::StringPartMatches("usesmag", partial, {}));
                std::uint32_t fid = 0;
                std::string plugin;
                check(R::SplitFormID("0x18A66F~Requiem.esp", fid, plugin) && fid == 0x18A66F && plugin == "Requiem.esp" && !R::SplitFormID("ElderRace", fid, plugin) && !R::SplitFormID("0x~A.esp", fid, plugin));
                check(R::FillPlaceholders("Heals <mag> points over <DUR> s.", "5", "10") == "Heals 5 points over 10 s.");
                check(NPCB::Settings::Parse("{}").requiemPerks && !NPCB::Settings::Parse("{\"requiemPerks\": false}").requiemPerks &&
                    NPCB::Settings::Serialize({}).find("\"requiemPerks\": true") != std::string::npos);
                std::string optKey;
                bool optOn = true;
                check(NPCB::Settings::ParseOption("requiemPerks=0", optKey, optOn) && optKey == "requiemPerks" && !optOn && !NPCB::Settings::ParseOption("requiem=1", optKey, optOn));
            }
        }
        // ---- 0.7.78 batch ----
        {
            // A1: the spelling Actor Builder gave comes first among equally long names (FixNow lists wantedNames first).
            namespace N = NPCB::Casing;
            check(N::Fix("Actor 3 renamed to delphine.", {"Delphine", "delphine"}) == "Actor 3 renamed to Delphine.");
            check(N::Fix("Actor 3 renamed to DELPHINE.", {"Delphine"}) == "Actor 3 renamed to Delphine.");
            // A2: previous / next NPC keys in Settings.json.
            namespace S = NPCB::Settings;
            check(S::Parse("{}").prevKey == "Q" && S::Parse("{}").nextKey == "E");
            const auto keys = S::Parse("{\"prevKey\": \"PageUp\", \"nextKey\": \"7\"}");
            check(keys.prevKey == "PageUp" && keys.nextKey == "7");
            check(S::Parse("{\"prevKey\": \"q\", \"nextKey\": \"Enter\"}").prevKey == "Q" && S::Parse("{\"prevKey\": \"q\", \"nextKey\": \"Enter\"}").nextKey == "E");
            check(S::Parse("{\"prevKey\": \"E\", \"nextKey\": \"E\"}").prevKey == "Q" && S::Parse("{\"prevKey\": \"E\", \"nextKey\": \"E\"}").nextKey == "E");
            S::Values kv; kv.prevKey = "A"; kv.nextKey = "D";
            const auto kround = S::Parse(S::Serialize(kv));
            check(kround.prevKey == "A" && kround.nextKey == "D" && kround.requiemPerks);
            check(S::ValidNavKey("Z") && S::ValidNavKey("0") && S::ValidNavKey("PageDown") && !S::ValidNavKey("a") && !S::ValidNavKey("") &&
                !S::ValidNavKey("F1") && !S::ValidNavKey("QE") && !S::ValidNavKey(" "));
            std::string k, v;
            bool on = false;
            check(S::ParseKeyOption("prevKey=W", k, v) && k == "prevKey" && v == "W" && S::ParseKeyOption("nextKey=PageUp", k, v) && v == "PageUp");
            check(!S::ParseKeyOption("prevKey=w", k, v) && !S::ParseKeyOption("prevKey=", k, v) && !S::ParseKeyOption("hotkey=Q", k, v) && !S::ParseKeyOption("prevKey", k, v));
            check(!S::ParseOption("prevKey=1", k, on));
            // A4: codes from Papyrus in another case still come out in words.
            namespace B = NPCB::BugReport;
            check(B::BehaviourText("p1A1C3M0S2") == "Essential, Aggressive, Brave, Any crime, Helps friends and allies" && B::BehaviourText("p0") == "Essential (default)");
            check(B::FollowerText("f1m0r3t0w0") == "can recruit, Ally" && B::BehaviourText("pzz") == "pzz" && B::Upper("aZ9-") == "AZ9-");
            // A4: a voice sample played shortly before a crash.
            check(B::StampSeconds("2026-11-22-16-03-22") - B::StampSeconds("2026-11-22-16-03-20") == 2);
            check(B::StampSeconds("2026-03-01-00-00-00") - B::StampSeconds("2026-02-28-23-59-59") == 1);
            check(B::StampSeconds("2024-03-01-00-00-00") - B::StampSeconds("2024-02-28-00-00-00") == 2 * 86400);
            check(B::StampSeconds("2027-01-01-00-00-00") - B::StampSeconds("2026-12-31-23-59-00") == 60);
            check(B::StampSeconds("2026-11-22 16-03-22") == -1 && B::StampSeconds("2026-13-22-16-03-22") == -1 && B::StampSeconds("short") == -1);
            check(B::SampleBeforeCrash("crash-2026-11-19-17-42-24.log", "2026-11-19-17-42-21|LucienVoice\r") ==
                "A voice sample (Play sample, voice LucienVoice) was played 3 s before this crash.");
            check(B::SampleBeforeCrash("crash-2026-11-19-17-42-24.log", "2026-11-19-17-42-24") == "A voice sample (Play sample) was played 0 s before this crash.");
            check(B::SampleBeforeCrash("crash-2026-11-19-17-42-24.log", "2026-11-19-17-30-00|X").empty());   // 12 min before
            check(B::SampleBeforeCrash("crash-2026-11-19-17-42-24.log", "2026-11-19-17-42-30|X").empty());   // after the crash
            check(B::SampleBeforeCrash("crash-2026-11-19-17-42-24.log", "").empty() && B::SampleBeforeCrash("other.log", "2026-11-19-17-42-24|X").empty());
            // B5: greeting lines an Actor could say.
            namespace G = NPCB::Greetings;
            using GK = G::Kind;
            using GO = G::Op;
            int voiceA = 0, voiceB = 0, listAB = 0;
            const auto isA = [&](const void* p) { return p == &voiceA || p == &listAB; };
            const auto item = [](GK kind, GO op, float value, bool isOR = false, const void* voice = nullptr) { G::Item i; i.kind = kind; i.op = op; i.value = value; i.isOR = isOR; i.voice = voice; return i; };
            check(G::CouldPass({}, isA));                                                                             // no conditions
            check(G::CouldPass({item(GK::Voice, GO::kEqualTo, 1, false, &voiceA)}, isA));                             // GetIsVoiceType A == 1
            check(!G::CouldPass({item(GK::Voice, GO::kEqualTo, 1, false, &voiceB)}, isA));                            // written for voice B
            check(G::CouldPass({item(GK::Voice, GO::kEqualTo, 1, false, &listAB)}, isA));                             // a list holding A
            check(!G::CouldPass({item(GK::Voice, GO::kEqualTo, 0, false, &voiceA)}, isA) && G::CouldPass({item(GK::Voice, GO::kNotEqualTo, 1, false, &voiceB)}, isA));
            check(!G::CouldPass({item(GK::Voice, GO::kEqualTo, 1, false, &voiceA), item(GK::Specific, GO::kEqualTo, 1)}, isA)); // + GetIsID Serana == 1
            check(G::CouldPass({item(GK::Voice, GO::kEqualTo, 1, false, &voiceA), item(GK::Specific, GO::kEqualTo, 0)}, isA));  // + GetIsID X == 0
            check(!G::CouldPass({item(GK::Specific, GO::kGreaterThanOrEqualTo, 10)}, isA) && G::CouldPass({item(GK::Specific, GO::kLessThan, 10)}, isA)); // GetStage
            check(G::CouldPass({item(GK::Generic, GO::kEqualTo, 1), item(GK::Voice, GO::kEqualTo, 1, false, &voiceA)}, isA));
            // OR groups: (B or A) and (GetIsID or B) -> second group fails; (B or A) and generic -> passes.
            check(!G::CouldPass({item(GK::Voice, GO::kEqualTo, 1, true, &voiceB), item(GK::Voice, GO::kEqualTo, 1, false, &voiceA),
                item(GK::Specific, GO::kEqualTo, 1, true), item(GK::Voice, GO::kEqualTo, 1, false, &voiceB)}, isA));
            check(G::CouldPass({item(GK::Voice, GO::kEqualTo, 1, true, &voiceB), item(GK::Voice, GO::kEqualTo, 1, false, &voiceA), item(GK::Generic, GO::kEqualTo, 1)}, isA));
            check(G::CouldPass({item(GK::Specific, GO::kEqualTo, 1, true), item(GK::Voice, GO::kEqualTo, 1, false, &voiceA)}, isA));
            check(!G::CouldPass({item(GK::Specific, GO::kEqualTo, 1, true), item(GK::Voice, GO::kEqualTo, 1, false, &voiceB)}, isA));
            check(G::NamesVoice({item(GK::Voice, GO::kEqualTo, 1, false, &voiceA), item(GK::Specific, GO::kEqualTo, 1)}, isA) && !G::NamesVoice({item(GK::Generic, GO::kEqualTo, 1)}, isA));
            check(G::KindOf(G::Function::kGetIsID, true, false) == GK::Specific && G::KindOf(G::Function::kGetIsID, false, false) == GK::Generic);
            check(G::KindOf(G::Function::kGetIsVoiceType, true, false) == GK::Voice && G::KindOf(G::Function::kGetIsVoiceType, false, false) == GK::Generic);
            check(G::KindOf(G::Function::kGetStage, false, false) == GK::Specific && G::KindOf(G::Function::kGetIsID, true, true) == GK::Generic && G::KindOf(1, true, false) == GK::Generic);
            check(G::KindOf(G::Function::kGetInFaction, true, false) == GK::Specific && G::KindOf(G::Function::kGetIsAliasRef, true, false) == GK::Specific);
            // Part 1 E: Dawnguard's werewolf greeting (GetIsVoiceType X == 0, GetIsRace WerewolfBeastRace == 1, GetIsID .. == 0)
            // was open to every voice; a non-playable race reads 0 for an Actor.
            check(G::RaceKind(true, false, false) == GK::Specific && G::RaceKind(true, false, true) == GK::Generic && G::RaceKind(false, false, false) == GK::Generic && G::RaceKind(true, true, false) == GK::Generic);
            const std::vector<G::Item> werewolf{item(GK::Voice, GO::kEqualTo, 0, false, &voiceB), item(G::RaceKind(true, false, false), GO::kEqualTo, 1),
                item(GK::Specific, GO::kEqualTo, 0), item(GK::Specific, GO::kEqualTo, 0)};
            check(!G::CouldPass(werewolf, isA));
            check(G::CouldPass({item(G::RaceKind(true, false, true), GO::kEqualTo, 1), item(GK::Voice, GO::kEqualTo, 1, false, &voiceA)}, isA)); // GetIsRace Nord == 1
            // Full LoreRim Part 2: conditions the game checked now (player, other references, globals) decide; an OR group of
            // voice types and a check on the player (Skyrim Revoiced's magic-flames comment) fails when the player check is false.
            G::Item knownFalse = item(GK::Known, GO::kEqualTo, 1), knownTrue = item(GK::Known, GO::kEqualTo, 1, true);
            knownFalse.known = false; knownTrue.known = true;
            check(!G::CouldPass({item(GK::Voice, GO::kEqualTo, 1, true, &voiceB), knownFalse}, isA) && G::CouldPass({knownTrue, item(GK::Voice, GO::kEqualTo, 1, false, &voiceB)}, isA));
            check(!G::CouldPass({knownFalse}, isA) && G::KindOf(G::Function::kGetIsCurrentPackage, true, false) == GK::Specific);
            // 0.7.83 (unique voices): recruit lines read with follower-state conditions open; per-voice counts for NPC
            // Builder's own-line lists.
            check(G::FollowerStateKind(GK::Specific, true) == GK::Generic && G::FollowerStateKind(GK::Specific, false) == GK::Specific);
            check(G::NeedsOwnLines(0) && !G::NeedsOwnLines(1) && G::NeedsOwnLines(-1));
            {
                // Vanilla recruit line: PotentialHireling == 0, voice in VoicesFollower == 1, PlayerFollowerCount == 0,
                // CurrentFollowerFaction == 0, PotentialFollowerFaction == 1, relationship >= 1. Read as a greeting, the
                // faction check fails for everyone (GetInFaction on the speaker reads 0); with follower state open it passes.
                const auto recruit = [&](GK faction) {
                    return std::vector<G::Item>{item(GK::Specific, GO::kEqualTo, 0), item(GK::Voice, GO::kEqualTo, 1, false, &listAB),
                        item(GK::Generic, GO::kEqualTo, 0), item(GK::Specific, GO::kEqualTo, 0), item(faction, GO::kEqualTo, 1), item(GK::Generic, GO::kGreaterThanOrEqualTo, 1)};
                };
                check(!G::CouldPass(recruit(GK::Specific), isA) && G::CouldPass(recruit(G::FollowerStateKind(GK::Specific, true)), isA));
                int voiceC = 0, voiceD = 0, listCD = 0;
                const auto matches = [&](const void* param, const void* voice) {
                    return param == voice || (param == &listAB && (voice == &voiceA || voice == &voiceB)) || (param == &listCD && (voice == &voiceC || voice == &voiceD));
                };
                const std::vector<const void*> voices{&voiceA, &voiceB, &voiceC, &voiceD};
                const std::vector<std::vector<G::Item>> lines{
                    {},                                                                                      // open to all
                    {item(GK::Voice, GO::kEqualTo, 1, false, &voiceA)},                                      // A only
                    {item(GK::Voice, GO::kEqualTo, 1, false, &listAB), item(GK::Specific, GO::kEqualTo, 1)}, // AB, but a particular NPC
                    {item(GK::Voice, GO::kEqualTo, 1, false, &listCD)},                                      // C, D
                    {item(GK::Voice, GO::kEqualTo, 0, false, &voiceC)},                                      // everyone but C
                    {item(GK::Voice, GO::kEqualTo, 1, true, &voiceB), item(GK::Voice, GO::kEqualTo, 1, false, &voiceD)}, // B or D
                    {item(GK::Voice, GO::kEqualTo, 1, false, &voiceA), item(GK::Voice, GO::kEqualTo, 0, false, &listAB)}, // never
                    recruit(GK::Generic)};                                                                   // A, B
                const auto fast = G::CountPerVoice(lines, voices, matches);
                bool same = fast.size() == voices.size();
                for (std::size_t vi = 0; same && vi < voices.size(); ++vi) {
                    int slow = 0;
                    for (const auto& l : lines) { if (G::CouldPass(l, [&](const void* p) { return matches(p, voices[vi]); })) { ++slow; } }
                    same = fast[vi] == slow;
                }
                check(same, std::source_location::current());
                check(fast == std::vector<int>{4, 4, 2, 4}); // by hand: A = lines 0 1 4 7, B = 0 4 5 7, C = 0 3, D = 0 3 4 5
                check(G::CountPerVoice({}, voices, matches) == std::vector<int>(4, 0) && G::CountPerVoice(lines, {}, matches).empty());
            }
        }
        // 0.7.88 front door: the follower router's rules (docs/RESEARCH-ONE-PLACE-TO-RECRUIT.md option E, step 1).
        {
            namespace R = FollowerRoute;
            using C = R::Command;
            using S = R::Step;
            check(R::Parse("recruit") == C::Recruit && R::Parse("wait") == C::Wait && R::Parse("follow") == C::Follow && R::Parse("dismiss") == C::Dismiss);
            check(!R::Parse("") && !R::Parse("recruit ") && !R::Parse("trade") && !R::Parse("dismis") && !R::Parse("dismisss"));
            // 0.7.123: Papyrus may hand over another mod's capitals ("Dismiss" in test 0822).
            check(R::Parse("Dismiss") == C::Dismiss && R::Parse("RECRUIT") == C::Recruit && R::Parse("Wait") == C::Wait && R::Parse("fOLLOW") == C::Follow);
            check(R::IsFollowerSeat(0) && !R::IsFollowerSeat(1) && R::IsFollowerSeat(2) && R::IsFollowerSeat(8) && !R::IsFollowerSeat(9) && !R::IsFollowerSeat(-1));
            R::Facts none;
            check(R::WhoLeads(none) == R::Leader::Nobody);
            R::Facts sff; sff.sffInstalled = true; sff.seat = 3; sff.teammate = true;
            check(R::WhoLeads(sff) == R::Leader::SFF);
            R::Facts van; van.seat = 0; van.teammate = true;
            check(R::WhoLeads(van) == R::Leader::Vanilla);
            R::Facts extraNoSff; extraNoSff.seat = 4; extraNoSff.teammate = true; // an SFF seat without SFF: not vanilla's seat
            check(R::WhoLeads(extraNoSff) == R::Leader::Nobody);
            R::Facts nff = sff; nff.nffSeat = true;
            check(R::WhoLeads(nff) == R::Leader::NFF);
            R::Facts sa; sa.saClaims = true; sa.teammate = true;
            check(R::WhoLeads(sa) == R::Leader::SeverActions);
            // Recruit: SFF when installed (it checks its own limit), vanilla when its seat is free, else the limit message.
            R::Facts free; free.sffInstalled = true;
            check(R::Plan(C::Recruit, free) == S::CallSFF);
            R::Facts vfree; check(R::Plan(C::Recruit, vfree) == S::CallVanilla);
            R::Facts vfull; vfull.vanillaSeatTaken = true; check(R::Plan(C::Recruit, vfull) == S::CapReached);
            check(R::Plan(C::Recruit, sff) == S::Already && R::Plan(C::Recruit, van) == S::Already && R::Plan(C::Recruit, sa) == S::Already);
            R::Facts orphan; orphan.sffInstalled = true; orphan.teammate = true; // a teammate nobody leads is seated
            check(R::Plan(C::Recruit, orphan) == S::CallSFF);
            R::Facts dead = free; dead.unavailable = true;
            check(R::Plan(C::Recruit, dead) == S::Unavailable && R::Plan(C::Dismiss, dead) == S::Unavailable);
            // Commands: SFF only when SFF seats this NPC (the wrong-follower fix); vanilla only on alias 0; else direct.
            for (auto c : {C::Wait, C::Follow, C::Dismiss}) {
                check(R::Plan(c, sff) == S::CallSFF && R::Plan(c, van) == S::CallVanilla);
                check(R::Plan(c, sa) == S::SetDirect && R::Plan(c, nff) == S::SetDirect && R::Plan(c, orphan) == S::SetDirect);
                check(R::Plan(c, none) == S::NotFollowing && R::Plan(c, free) == S::NotFollowing);
                R::Facts busy = sff; busy.dialogueWithOther = true; // SFF would pick the NPC in the dialogue window
                check(R::Plan(c, busy) == S::SetDirect);
            }
            // Took effect?
            R::Facts joined; joined.teammate = true; joined.seat = 2;
            check(R::TookEffect(C::Recruit, joined) && !R::TookEffect(C::Recruit, none) && !R::TookEffect(C::Recruit, orphan));
            R::Facts waiting; waiting.waiting = true;
            check(R::TookEffect(C::Wait, waiting) && !R::TookEffect(C::Wait, none) && R::TookEffect(C::Follow, none) && !R::TookEffect(C::Follow, waiting));
            check(R::TookEffect(C::Dismiss, none) && !R::TookEffect(C::Dismiss, joined));
            { // 1.1.0 (review finding 6): the honest dismiss message, decided by who led BEFORE the dismissal
                R::Facts nffLeft; nffLeft.nffSeat = true;
                R::Facts saLeft; saLeft.saClaims = true;
                check(R::StillListedBy(R::Leader::NFF, nffLeft) && !R::StillListedBy(R::Leader::NFF, none));
                check(R::StillListedBy(R::Leader::SeverActions, saLeft) && !R::StillListedBy(R::Leader::SeverActions, none));
                // Tracking mode: SeverActions' mark stays set, but it never led, so no false warning.
                check(!R::StillListedBy(R::Leader::SFF, saLeft) && !R::StillListedBy(R::Leader::Nobody, saLeft) && !R::StillListedBy(R::Leader::Vanilla, nffLeft));
                check(R::StillListedMessage(R::Leader::NFF, "Anna").find("Nether's Follower Framework still lists them") != std::string::npos);
            }
            check(R::CapMessage("Lydia") == "Lydia can't join: you already have as many followers as you can lead.");
            check(R::NoResponseMessage("Lydia").rfind("Lydia didn't respond", 0) == 0);
            check(std::string(R::Name(C::Dismiss)) == "dismiss" && std::string(R::Name(R::Leader::SFF)) == "Simple Follower Framework");
            // The menu envelope and the queue.
            check(Parse("1|2|follower|5|wait").has_value() && Parse("1|2|follower|5|wait")->text == "wait");
            check(!Parse("1|2|follower|5|") && !Parse("1|2|follower|-1|wait") && !Parse("1|2|follower|20|wait"));
            int fcode = 0; std::vector<int> fslots; std::string fcmd;
            check(Actions::ParseGroup("F:dismiss:0,4", fcode, fslots, fcmd) && fcode == 12 && fcmd == "dismiss" && fslots.size() == 2 && fslots[1] == 4);
            check(!Actions::ParseGroup("F:trade:0", fcode, fslots, fcmd) && !Actions::ParseGroup("F:wait:", fcode, fslots, fcmd) && !Actions::ParseGroup("F:0,1", fcode, fslots, fcmd));
            check(!Actions::ParseGroup("F:wait:0", fcode, fslots)); // the short form never hands out code 12 without its command
            // 0.7.89: the real the vanilla test setup state from the 0.7.88 test log (20:51:08): SFF's plugin is light, so the
            // plugin check alone missed it; its extra seats in the follower quest (4 filled) and its functions still show it.
            check(R::SffPresent(false, true, false) && R::SffPresent(false, false, true) && R::SffPresent(true, false, false) && !R::SffPresent(false, false, false));
            R::Facts vtl; vtl.sffInstalled = R::SffPresent(false, true, true); vtl.vanillaSeatTaken = true; // 4 SFF followers, one in alias 0
            check(R::Plan(C::Recruit, vtl) == S::CallSFF);
            R::Facts unknown; unknown.vanillaSeatTaken = true; unknown.scriptReplaced = true; // a framework Actor Builder doesn't know
            check(R::Plan(C::Recruit, unknown) == S::CallVanilla); // never refused on its behalf: SetFollower, then the check
            R::Facts plain; plain.vanillaSeatTaken = true; // plain vanilla: one follower, the seat is taken
            check(R::Plan(C::Recruit, plain) == S::CapReached);
            // 0.7.91 step 2: a dismissal leaves no follower seat behind.
            R::Facts seatNoMate; seatNoMate.sffInstalled = true; seatNoMate.seat = 0;
            check(!R::TookEffect(C::Dismiss, seatNoMate) && R::TookEffect(C::Dismiss, none));
            // 0.7.91 step 2: the orphan sweep (chat hand-over, half-dismissed NPCs, SeverActions mode switches).
            using F = R::Fix;
            const auto sw = [](R::Facts f, R::SaMode mode, std::uint32_t bits, bool cff = false, bool rec = false, bool dis = false) {
                R::SweepFacts s; s.facts = f; s.saInstalled = mode != R::SaMode::Unknown || bits != 0; s.saMode = mode; s.saBits = bits;
                s.currentFollower = cff; s.chatRecruitRecent = rec; s.chatDismissRecent = dis;
                return s;
            };
            const auto T = R::SaMode::Tracking, L = R::SaMode::Leads, U = R::SaMode::Unknown;
            R::Facts loose; loose.sffInstalled = true;                 // not seated, not a teammate
            R::Facts mate = loose; mate.teammate = true;               // a teammate nobody leads
            // Chat recruit in Tracking: on the roster, no teammate, no seat -> seated, but only right after the event.
            check(R::SweepFix(sw(loose, T, 1024, false, true)) == F::Seat);
            check(R::SweepFix(sw(loose, T, 1024)) == F::None); // the few seconds after an SFF dismissal: SA still lists them
            check(R::SweepFix(sw(loose, L, 1024, false, true)) == F::None); // SeverActions' own mode: it leads them itself
            check(R::SweepFix(sw(loose, U, 1024, false, true)) == F::None); // mode unreadable: never guess
            // Mode 0 -> Tracking: SeverActions lets go of a follower it led; the teammate flag stays -> seated.
            check(R::SweepFix(sw(mate, T, 1024, true)) == F::Seat && R::SweepFix(sw(mate, L, 1024, true)) == F::None);
            // Chat dismiss of an SFF follower: seat cleared, teammate left on, off the roster -> finished.
            check(R::SweepFix(sw(mate, T, 0, true)) == F::FinishDismiss && R::SweepFix(sw(mate, L, 0, false, false, true)) == F::FinishDismiss);
            // 0.7.92: also without CurrentFollowerFaction (it leaves with the seat SeverActions cleared): found at load too.
            auto unread = sw(mate, U, 0); unread.saInstalled = true; // SeverActions installed, its mode unreadable
            check(R::SweepFix(sw(mate, T, 0)) == F::FinishDismiss && R::SweepFix(unread) == F::FinishDismiss);
            R::SweepFacts noSa; noSa.facts = mate; noSa.currentFollower = true; // without SeverActions: left alone
            check(R::SweepFix(noSa) == F::None);
            // Seated followers: normal when a teammate; seat without the teammate flag -> cleared through the framework.
            check(R::SweepFix(sw(sff, T, 1024, true)) == F::None && R::SweepFix(sw(van, U, 0, true)) == F::None);
            check(R::SweepFix(sw(seatNoMate, T, 0)) == F::ClearSeat && R::SweepFix(sw(seatNoMate, T, 1024)) == F::None);
            R::SweepFacts seatAlone; seatAlone.facts = seatNoMate; // also without SeverActions
            check(R::SweepFix(seatAlone) == F::ClearSeat);
            // Never touched: led by NFF or SeverActions, held by SeverActions for something else, unloaded, or busy.
            check(R::SweepFix(sw(nff, T, 1024, true)) == F::None && R::SweepFix(sw(sa, L, 1025, true)) == F::None);
            check(R::SweepFix(sw(mate, T, 1024 | 2, true)) == F::None && R::SweepFix(sw(mate, T, 4, true)) == F::None);
            check(R::SaHoldsForSomethingElse(2) && R::SaHoldsForSomethingElse(1024 | 256) && !R::SaHoldsForSomethingElse(1025) && !R::SaHoldsForSomethingElse(0));
            R::Facts far = mate; far.unavailable = true;
            check(R::SweepFix(sw(far, T, 1024, true)) == F::None);
            auto running = sw(mate, T, 1024, true); running.jobRunning = true;
            check(R::SweepFix(running) == F::None);
            // 0.7.104: SeverActions' busy bit 1 is only a claim. The 2026-11-29 LoreRim state (Erinyes): Tracking mode,
            // chat "Follow" -> bit 1, no teammate, no seat. Nobody leads her: recruit seats her through SFF.
            {
                R::Facts erinyes; erinyes.sffInstalled = true; erinyes.saClaims = true; erinyes.vanillaSeatTaken = true;
                for (auto m : {T, U, L}) {
                    erinyes.saMode = m; // without the teammate flag bit 1 never counts, whatever the mode
                    check(R::WhoLeads(erinyes) == R::Leader::Nobody && !R::SaReallyLeads(erinyes));
                    check(R::Plan(C::Recruit, erinyes) == S::CallSFF);
                    for (auto c : {C::Wait, C::Follow, C::Dismiss}) { check(R::Plan(c, erinyes) == S::NotFollowing); }
                }
                R::Facts noSffClaim; noSffClaim.saClaims = true; noSffClaim.saMode = T; // without SFF: vanilla's seat
                check(R::Plan(C::Recruit, noSffClaim) == S::CallVanilla);
                // A teammate SeverActions claims: it leads in its own mode (and when the mode can't be read), never in Tracking.
                R::Facts claimedMate = erinyes; claimedMate.teammate = true;
                claimedMate.saMode = L; check(R::WhoLeads(claimedMate) == R::Leader::SeverActions && R::Plan(C::Recruit, claimedMate) == S::Already);
                claimedMate.saMode = U; check(R::WhoLeads(claimedMate) == R::Leader::SeverActions && R::Plan(C::Recruit, claimedMate) == S::Already);
                claimedMate.saMode = T; check(R::WhoLeads(claimedMate) == R::Leader::Nobody && R::Plan(C::Recruit, claimedMate) == S::CallSFF);
                check(R::Plan(C::Wait, claimedMate) == S::SetDirect); // a teammate nobody leads: set directly, as before
                // Wrong-follower protections still hold: a seat wins over the claim, and SFF's commands need SFF's seat.
                R::Facts seatedClaim = claimedMate; seatedClaim.seat = 3;
                check(R::WhoLeads(seatedClaim) == R::Leader::SFF && R::Plan(C::Recruit, seatedClaim) == S::Already);
                seatedClaim.dialogueWithOther = true; check(R::Plan(C::Wait, seatedClaim) == S::SetDirect);
                R::Facts nffClaim = claimedMate; nffClaim.nffSeat = true; check(R::WhoLeads(nffClaim) == R::Leader::NFF);
                // Recruit took effect only with the teammate flag and a seat (a claim alone is not success).
                R::Facts after = erinyes; after.saMode = U;
                check(!R::TookEffect(C::Recruit, after));
                after.teammate = true; after.seat = 2; check(R::TookEffect(C::Recruit, after));
                R::Facts saOwn; saOwn.saClaims = true; saOwn.teammate = true; // SeverActions' own recruit (mode unknown in Verify)
                check(R::TookEffect(C::Recruit, saOwn));
                // Sweep: seated only right after SeverActions' chat "Follow" or "recruit" (two reads 4 s apart in the DLL),
                // only in Tracking mode, never while SeverActions holds them for something else, never dismissed.
                R::Facts claimed = erinyes; claimed.saMode = U; // SweepFix takes the mode from SweepFacts
                auto fol = sw(claimed, T, 1); fol.chatFollowRecent = true;
                check(R::SweepFix(fol) == F::Seat);
                check(R::SweepFix(sw(claimed, T, 1, false, true)) == F::Seat);         // chat recruit
                check(R::SweepFix(sw(claimed, T, 1 | 1024, false, true)) == F::Seat); // also on its roster
                check(R::SweepFix(sw(claimed, T, 1)) == F::None);                      // no chat event: e.g. its wheel Dismiss
                check(R::SweepFix(sw(claimed, T, 1, false, false, true)) == F::None);  // right after a chat dismiss
                auto folL = fol; folL.saMode = L; check(R::SweepFix(folL) == F::None); // its own mode: never
                auto folU = fol; folU.saMode = U; check(R::SweepFix(folU) == F::None); // mode unreadable: never guess
                auto folHeld = fol; folHeld.saBits = 1 | 2; check(R::SweepFix(folHeld) == F::None);   // waiting for SA
                folHeld.saBits = 1 | 256; check(R::SweepFix(folHeld) == F::None);                     // schedule hold
                auto folBusy = fol; folBusy.jobRunning = true; check(R::SweepFix(folBusy) == F::None);
                auto folFar = fol; folFar.facts.unavailable = true; check(R::SweepFix(folFar) == F::None);
                // A claimed teammate: left to SeverActions in its own mode; in Tracking, seated after a chat event, never
                // dismissed (0.7.103 would have read it as led; a plain teammate nobody leads still gets FinishDismiss).
                auto mateClaim = sw(claimedMate, T, 1); check(R::SweepFix(mateClaim) == F::None);
                mateClaim.chatFollowRecent = true; check(R::SweepFix(mateClaim) == F::Seat);
                check(R::SweepFix(sw(claimedMate, L, 1, true, true)) == F::None && R::SweepFix(sw(claimedMate, U, 1, true, true)) == F::None);
                check(std::string(R::Name(T)) == "Tracking" && std::string(R::Name(U)) == "unknown");
            }
            // 0.7.107: SkyrimNet's accompany package is dropped only when SkyrimNet is loaded and HasPackage says 1
            // (0 = none, -1 = None actor, anything else = not a yes).
            check(std::string(R::kAccompanyPackage) == "FollowPlayer");
            // 0.7.110: an override left behind by a rename (HasPackage 0 while SkyrimNet's follow package runs) is flushed.
            check(R::FlushOrphanAccompany(true, 0, true));
            // 0.7.111: Wait here / Dismiss on an NPC who only accompanied you.
            check(R::StoppedAccompanyMessage("D", false) == "D stopped accompanying you." && R::StoppedAccompanyMessage("D", true) == "D stopped accompanying you and stays here.");
            // 0.7.112: held by SkyrimNet (HasPackage 1) counts while the answer is fresh, even before the package runs.
            check(R::AccompanyingNow(true, -1, false) && R::AccompanyingNow(false, 1, true) && !R::AccompanyingNow(false, 1, false) &&
                !R::AccompanyingNow(false, 0, true) && !R::AccompanyingNow(false, -1, true));
            check(!R::FlushOrphanAccompany(false, 0, true) && !R::FlushOrphanAccompany(true, 1, true) && !R::FlushOrphanAccompany(true, 0, false) && !R::FlushOrphanAccompany(true, -1, true));
            check(R::DropAccompany(true, 1) && !R::DropAccompany(true, 0) && !R::DropAccompany(true, -1) && !R::DropAccompany(false, 1) && !R::DropAccompany(true, 2));
            // 0.7.107: an NPC out in the world that Actor Builder counts backstage. The DLL asks the controller only about
            // NPCs outside both Actor Builder cells, enabled and alive, with a parent cell (unloaded exteriors have none).
            check(R::OutsideNpcbCells(false, false, true, false, false));
            check(!R::OutsideNpcbCells(true, false, true, false, false) && !R::OutsideNpcbCells(false, true, true, false, false));
            check(!R::OutsideNpcbCells(false, false, false, false, false));
            check(!R::OutsideNpcbCells(false, false, true, true, false) && !R::OutsideNpcbCells(false, false, true, false, true));
            // Adopted only when both answers 4 s apart name a wrong state ("" = in order, e.g. a Recall finished meanwhile).
            check(R::AdoptStray("Backstage", "Backstage") && R::AdoptStray("Retired", "Retired") && R::AdoptStray("Backstage", "Retired"));
            check(!R::AdoptStray("Backstage", "") && !R::AdoptStray("", "Backstage") && !R::AdoptStray("Deployed", "Deployed") && !R::AdoptStray("", ""));
            // 0.7.109 (vanilla test Save84): the same state on the 4 s recheck adopts, whatever case Papyrus returns it in.
            check(R::AdoptStray("backstage", "backstage") && R::AdoptStray("Backstage", "backstage") && R::AdoptStray("BACKSTAGE", "Backstage"));
            check(R::AdoptStray("retired", "Retired") && R::AdoptStray("backstage", "retired"));
            check(!R::AdoptStray("backstage", "deployed") && !R::AdoptStray("backstage", "") && !R::AdoptStray("backstag", "backstage"));
            // 0.7.109: SeverActions' casual follow ends with an order only for a pool-seated casual, never a roster companion.
            check(R::EndSaCasual(true, false, true));
            check(!R::EndSaCasual(false, false, true) && !R::EndSaCasual(true, true, true) && !R::EndSaCasual(true, false, false));
            check(R::StrayAdopted("now counted deployed (was Backstage)") && R::StrayAdopted("Now Counted Deployed (was backstage)"));
            check(!R::StrayAdopted("left alone: the backstage faction was not added by Actor Builder") && !R::StrayAdopted("") && !R::StrayAdopted("now counted"));
            check(R::StrayMessage("C") == "C was out in the world while Actor Builder counted them as backstage. They now count as deployed.");
            // 0.7.108: Actor Builder's abilities live on the base spell list (BaseAbilities.h), as Spell Perk Item Distributor
            // gives them; po3 Tweaks' "Cast Added Spells on Load" no longer matters for them.
            {
                namespace B = NPCB::BaseAbilities;
                const auto plan = [](bool want, bool ours, bool onBase, bool onRace, bool added) {
                    B::SpellState s; s.want = want; s.ours = ours; s.onBase = onBase; s.onRace = onRace; s.added = added;
                    return B::PlanSpell(s);
                };
                auto st = plan(true, false, false, false, false);   // new: onto the base list
                check(st.addBase && !st.dropAdded && !st.removeBase && !st.forget);
                st = plan(true, false, false, false, true);         // old save (AddSpell copy): moved to the base list
                check(st.addBase && st.dropAdded && !st.removeBase);
                st = plan(true, true, true, false, false);          // already ours on the base list: nothing to do
                check(!st.addBase && !st.dropAdded && !st.removeBase && !st.forget);
                st = plan(true, false, true, false, false);         // the record or SPID has it: not added, not ours
                check(!st.addBase && !st.removeBase);
                st = plan(true, false, false, true, false);         // the race has it: not added
                check(!st.addBase);
                st = plan(false, true, true, false, false);         // no longer wanted (Reset, normal race, Requiem off): removed
                check(st.removeBase && !st.addBase);
                st = plan(false, false, true, false, false);        // not wanted but the record's / another mod's: never touched
                check(!st.removeBase && !st.dropAdded);
                st = plan(false, false, false, true, false);        // the race's: never touched
                check(!st.removeBase && !st.dropAdded);
                st = plan(false, false, false, false, true);        // old copy no longer wanted: removed from the reference
                check(st.dropAdded && !st.removeBase && !st.addBase);
                st = plan(true, true, false, false, false);         // ours but the list was replaced: forgotten, added again
                check(st.forget && st.addBase);
                st = plan(false, true, false, false, false);        // ours, list replaced, not wanted: just forgotten
                check(st.forget && !st.removeBase);
                // Cast on the loaded NPC only when a wanted spell was (re)placed.
                check(B::NeedsCast(true, true, false) && B::NeedsCast(true, false, true) && B::NeedsCast(true, true, true));
                check(!B::NeedsCast(true, false, false) && !B::NeedsCast(false, true, true) && !B::NeedsCast(false, false, true));
                // 0.7.127: a stat ability no longer given: old running effects end only when no list gives it any more.
                check(B::EndLeftovers(false, false, false, false));
                check(!B::EndLeftovers(false, true, false, false) && !B::EndLeftovers(false, false, true, false) && !B::EndLeftovers(false, false, false, true));
                check(!B::EndLeftovers(true, false, false, false));
                // An old AddSpell copy of a stat ability: dropped (never moved to the base list), nothing added back, no cast.
                st = plan(false, false, false, false, true);
                check(st.dropAdded && !st.addBase && !B::NeedsCast(false, false, true));
            }
            // 0.7.127 (RESEARCH-ACTOR-STATS-VS-PLAYER.md option 1): which of the patcher's abilities are STAT abilities.
            // Effect data as read from LoreRim's records (tools/esp_records.py, 2026-12-05).
            {
                namespace R = NPCB::RequiemRules;
                const R::EffectFacts health{R::kArchetypeValueModifier, R::kAvHealth}, magicka{0, 25}, stamina{0, 26};
                const R::EffectFacts peakHealth{R::kArchetypePeakValueModifier, R::kAvHealth};
                const R::EffectFacts damageResist{34, 39}, script{1, -1}, oneHanded{0, 135}, noEffect{};
                // Fortify Health/Magicka/Stamina per Level (80 conditional effects each) and the Negative health offsets.
                check(R::IsStatAbility(true, std::vector<R::EffectFacts>(80, health)));
                check(R::IsStatAbility(true, std::vector<R::EffectFacts>(80, magicka)) && R::IsStatAbility(true, std::vector<R::EffectFacts>(79, stamina)));
                check(R::IsStatAbility(true, {health, magicka, stamina}) && R::IsStatAbility(true, {peakHealth}));
                // Requiem's natural-armour traits (Damage Resist + scripts) and the Falmer weapon-damage trait stay.
                check(!R::IsStatAbility(true, {damageResist, script, script}) && !R::IsStatAbility(true, {damageResist}));
                check(!R::IsStatAbility(true, {oneHanded, oneHanded, oneHanded}));
                // Mixed: one stat effect with anything else stays (only pure stat abilities go).
                check(!R::IsStatAbility(true, {health, damageResist}) && !R::IsStatAbility(true, {health, noEffect}));
                // Not an ability, no effects, other archetypes on Health (e.g. absorb, archetype 4): not a stat ability.
                check(!R::IsStatAbility(false, {health}) && !R::IsStatAbility(true, {}) && !R::IsStatAbility(true, {R::EffectFacts{4, R::kAvHealth}}));
                check(R::IsStatEffect(health) && !R::IsStatEffect(noEffect) && !R::IsStatEffect(R::EffectFacts{0, 27}));
            }
            check(std::string(R::Name(F::FinishDismiss)) == "finish the dismissal");
        }
        std::cout << checks << " Prisma protocol/shared queue checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}