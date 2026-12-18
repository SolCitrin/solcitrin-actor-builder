#pragma once
#include <array>
#include <string>

// 0.7.22 behaviour (user design 2026-11-08): personality (aggression, confidence, morality,
// assistance) and essential / protected / mortal. The menu shows the TRUE live state and names
// who set it: the engine's flags on the reference, the base record flag, and every quest alias the
// NPC holds (with the quest's plugin). NPCB's own essential/protected come from NPCBBehaviourQuest
// aliases (NPCBuilder.esp 0.3.27), applied by the Papyrus controller. Main thread only.
namespace NPCB::Behaviour
{
    void Initialize();   // registers NPCBAppearance.OriginalPersonality / OtherEssentialSources / LeftoverBaseEssential
    void DataLoaded();   // records the plugin's personality values and base flags (before any save)
    void Loaded(bool success); // asks the controller to put NPCB's alias choices back
    // {"dead":0,"essential":1,"protected":0,"baseEssential":0,"baseProtected":0,"recordEssential":0,
    //  "recordProtected":0,"recordFile":"NPCBuilder.esp","follower":0,"sff":1,
    //  "aliases":[["NPCBuilder.esp","NPCBBehaviourQuest","essential"],...],"av":[1,3,0,2],"record":[1,3,0,2]} or null.
    std::string SlotJson(int slot);

    // 0.7.23 (user 2026-11-08, option B): the menu stays open while behaviour is edited.
    // Personality is applied to the reference at once (one engine call, like Teach spell); survival needs the
    // Papyrus controller (quest aliases) and is kept pending. Both are handed to the controller when the menu
    // closes (Flush), which records NPCB's choice and applies survival. rosterChoice = the controller's
    // choice read when the menu opened ("P0", "P2A1C3M0S2", ...).
    std::string SetPersonality(int slot, char field, int value, const std::string& rosterChoice);
    std::string SetSurvival(int slot, int protection, const std::string& rosterChoice);
    std::string ChoiceText(int slot, const std::string& rosterChoice); // NPCB's choice incl. unsaved edits
    int PendingSurvival(int slot);                                     // 0 none, else 1-3 waiting for close
    void Flush(int skipSlot, const std::array<std::string, 20>& rosterChoices); // skipSlot: a queued Reset's slot, or -1
    void Forget(int slot); // 1.1.0-test35 (item 164): Reset or Load NPC runs on this NPC; the roster's value counts again
    void Discard();
    // "A2" -> field 'A', value 2 (A aggression 0-3, C confidence 0-4, M morality 0-3, S assistance 0-2).
    inline bool ParsePersonality(const std::string& text, char& field, int& value)
    {
        if (text.size() != 2 || text[1] < '0' || text[1] > '9') { return false; }
        const int maximum = text[0] == 'A' || text[0] == 'M' ? 3 : text[0] == 'C' ? 4 : text[0] == 'S' ? 2 : -1;
        value = text[1] - '0';
        field = text[0];
        return maximum >= 0 && value <= maximum;
    }
    // "1".."3" -> 1 essential, 2 protected, 3 mortal.
    inline bool ParseSurvival(const std::string& text, int& protection)
    {
        if (text.size() != 1 || text[0] < '1' || text[0] > '3') { return false; }
        protection = text[0] - '0';
        return true;
    }
    // 0.7.36 (user decision 2026-11-09, option B): a save that changed an NPCB base while the OLD plugin
    // (<= 0.3.24) made it essential keeps that flag: the save stores the base's whole ACBS block and it wins over
    // the plugin record on every load (ReSaver read of the vanilla test setup Save19, 2026-11-09). NPCB clears it only
    // for a Mortal / Protected choice or a Reset, and only when it is NPCB's own leftover.
    // -1 cannot tell (not an NPCB actor, plugin values not recorded), 0 no leftover, 1 leftover to clear.
    inline int LeftoverEssentialVerdict(bool npcbSlot, bool recorded, bool baseEssential, bool recordEssential, bool sffFollower)
    {
        if (!npcbSlot || !recorded) { return -1; }
        // Simple Follower Framework sets the same base flag while the NPC follows: its flag, never cleared here.
        return baseEssential && !recordEssential && !sffFollower ? 1 : 0;
    }
}
