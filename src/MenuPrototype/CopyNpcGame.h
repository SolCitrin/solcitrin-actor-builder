#pragma once
#include <string>

// 0.7.43 Copy NPC, game side (CopyNpc.cpp). Pure helpers are in CopyNpc.h.
namespace NPCB::CopyNpc
{
    void DataLoaded();                                // registers the crosshair memory (SKSE crosshair events)
    std::string TargetJson();                         // main thread: {"ref":"0001A2B3","name":".."} or null
    std::string InfoJson(const std::string& refText); // main thread: the Copy NPC page readout (read-only)
    std::string Capture(const std::string& refText);  // main thread: writes the captured preset; result line
}
