#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// 0.7.56 Options page + bug report, game side (BugReport.cpp). Pure rules: BugReport.h and Settings.h.
namespace NPCB::BugReport
{
    inline constexpr const char* menuBuild = "1.2.2"; // Unlearn all keeps other mods' spells (roadmap 175) after public 1.2.1

    void DataLoaded();                       // reads Settings.json, checks the newest Crash Logger file once
    std::string TakeCrashNotice();           // main thread, once per launch: the notice text or "" (marks the crash seen)
    void SetSkseVersion(unsigned int packed);       // 0.7.58: from SKSEPlugin_Load (skse64.log is locked in full LoreRim)
    void SetControllerVersion(std::string version); // from the roster call ("" = a controller older than 0.3.45)
    std::string OptionsJson(const std::string& message); // the Options page data
    std::string SetOption(const std::string& text);      // "detailedLog=1": result line ("" = a quiet page option: no answer)
    // 0.7.126 (review row 6): the quiet page options only mark Settings.json changed; this writes it once (each page poll
    // and when the menu closes), so "Hide all" or the one-time import is one save, not one per plugin.
    void FlushPageSettings();
    std::string NavKeysJson();
    std::string QsoThemeJson(); // 0.7.128: {"found":bool,"theme":id,"source":text}
    std::string HiddenSpellsJson();                      // 0.7.79: ["skyrim.esm|012FCD", ...] spells hidden from Teach spells                           // 0.7.78: ["Q","E"] previous / next NPC keys (menu snapshot)
    void SamplePlaying(const std::string& voice);        // 0.7.78: right before Play sample starts (LastSample.txt, for the bug report)
    std::string OpenFolder(const std::string& which);    // "reports" / "logs": result line
    // 0.7.63 hotkey: start waiting for a key, record one (from the input sink), remove it. Result lines.
    std::string StartHotkeyCapture();
    std::string SetHotkey(std::uint32_t code, int modifiers);
    std::string ClearHotkey();
    // 0.7.79 SKSE Menu Framework page (the fallback when no hotkey works): wait for a key there, cancel, last result line.
    std::string StartFrameworkCapture();
    std::string CancelFrameworkCapture();
    void SetFrameworkMessage(std::string message);
    std::string FrameworkMessage();
    // 0.7.79 emergency page: start a bug report (any thread; runs on the main thread), its last result line, the crash
    // notice still waiting for the menu ("" when none; not marked seen), and where the logs are.
    void CreateFromPage();
    std::string PageReportMessage();
    std::string CrashNoticeWaiting();
    std::vector<std::string> LogPlaces();
    // Main thread: reads the game side (versions, roster), then writes the files on a worker thread and calls
    // done(result line) from that thread.
    void Create(std::function<void(std::string)> done);
}
