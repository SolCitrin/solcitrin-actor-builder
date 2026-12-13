#pragma once
#include <string>

// 0.7.73 voice window and voice preview (user 2026-11-17). Main thread unless noted.
namespace NPCB::VoicePreview
{
    void DataLoaded();                                   // starts the background index of recorded voice lines
    std::string InfoJson(int slot);                      // voice window rows for this NPC's sex
    std::string Play(int slot, const std::string& key);  // plays one short line of that voice; JSON answer
    void GameLoaded();                                   // 0.7.78: greetings are read again (quests, globals, player change)
    void Stop();                                         // stops the preview (also when the menu closes)
    bool Playing();                                      // 1.1.0-test19: a sample is sounding now (the menu's Stop button)
    bool OwnLinesInstalled();
    void RegisterDialogueProbe();                        // 0.7.87: logs Actor Builder's dialogue conditions when an Actor's dialogue window opens                            // 0.7.83: NPCBuilder.esp has Actor Builder's own silent greeting / follower lines
}
