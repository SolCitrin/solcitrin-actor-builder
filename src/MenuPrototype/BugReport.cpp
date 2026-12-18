#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "ActorLabel.h"
#include "BugReport.h"
#include "BugReportGame.h"
#include "Settings.h"
#include "RosterState.h"
#include "PrismaProtocol.h"
#include "RequiemPerks.h"
#include "Hotkey.h"
#include "ReportZip.h"
#include "QsoTheme.h"
#include "AtomicFile.h"
#include <ShlObj.h>
#include <shellapi.h>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

// 0.7.56 Options page and bug report, game side (user design 2026-11-14). Settings: Data/SKSE/Plugins/NPCB/Settings.json
// (MO2 Overwrite). Reports: Documents/My Games/Skyrim Special Edition/SKSE/NPCB Reports/<date time>/ next to the logs
// (user chose that over Data 2026-11-14: Mod Organizer's virtual Data folder cannot be opened from Explorer).
namespace NPCB::BugReport
{
    namespace
    {
        namespace fs = std::filesystem;
        std::mutex mutex; // settings, notice, controller version
        Settings::Values settings;
        std::string notice, noticeCrash, controllerVersion;
        unsigned int skseVersion = 0;
        bool creating = false;
        bool pageDirty = false; // 0.7.126: a quiet page option changed settings; FlushPageSettings writes Settings.json

        void Log(const std::string& message) { Startup::LogBridge(("[NPCB REPORT] " + message).c_str()); }

        fs::path FromUtf8(const std::string& text) { return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size())); }

        std::string Utf8(const fs::path& path)
        {
            const auto text = path.u8string();
            return std::string(reinterpret_cast<const char*>(text.data()), text.size());
        }

        fs::path Known(REFKNOWNFOLDERID id)
        {
            PWSTR raw = nullptr;
            fs::path result;
            if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw))) { result = raw; }
            CoTaskMemFree(raw);
            return result;
        }

        fs::path GameDocuments() { const auto d = Known(FOLDERID_Documents); return d.empty() ? d : d / L"My Games" / L"Skyrim Special Edition"; }
        fs::path SkseFolder() { const auto d = GameDocuments(); return d.empty() ? d : d / L"SKSE"; }
        fs::path PapyrusFolder() { const auto d = GameDocuments(); return d.empty() ? d : d / L"Logs" / L"Script"; }
        fs::path ReportsFolder() { const auto d = SkseFolder(); return d.empty() ? d : d / L"NPCB Reports"; }
        const fs::path& SettingsFile() { static const fs::path file("Data/SKSE/Plugins/NPCB/Settings.json"); return file; }
        // 0.7.78: when the last ▶ Play sample started (local time stamp, as in Crash Logger's file names) and its voice.
        const fs::path& SampleFile() { static const fs::path file("Data/SKSE/Plugins/NPCB/LastSample.txt"); return file; }
        std::string UserName() { return Utf8(Known(FOLDERID_Profile).filename()); }
        // 0.7.125 Stage L: Quest Search and Notification Overlay's own settings file (its colour preset, iTheme).
        fs::path QsoSettingsFile() { const auto d = SkseFolder(); return d.empty() ? d : d / L"QuestSearchOverlay_Settings.ini"; }
        // 0.7.126 (review row 5): QSNO's main INI and DLL, through Mod Organizer's virtual Data folder like QSNO itself.
        const fs::path& QsoMainIni() { static const fs::path file("Data/SKSE/Plugins/QuestSearchOverlay.ini"); return file; }
        const fs::path& QsoDll() { static const fs::path file("Data/SKSE/Plugins/QuestSearchOverlay.dll"); return file; }

        bool ReadSmall(const fs::path& file, std::string& text)
        {
            text.clear();
            if (file.empty()) { return false; }
            std::ifstream in(file, std::ios::binary);
            if (!in) { return false; }
            text.assign(64 * 1024, '\0');
            in.read(text.data(), static_cast<std::streamsize>(text.size()));
            text.resize(static_cast<std::size_t>(in.gcount()));
            return true;
        }

        // The preset QSNO uses (QsoTheme::Pick: the player's in-game choice, else [Look] iTheme of its main INI, else
        // none), and whether QSNO is installed (any of its files found). Read each time the menu asks for its options
        // (every opening), so a preset changed in QSNO shows the next time Actor Builder's menu opens.
        QsoTheme::Choice QsoThemeChoice(bool& found)
        {
            std::string player, ini;
            const bool hasPlayer = ReadSmall(QsoSettingsFile(), player), hasIni = ReadSmall(QsoMainIni(), ini);
            std::error_code error;
            found = hasPlayer || hasIni || fs::exists(QsoDll(), error);
            const std::string_view playerView(player), iniView(ini);
            return QsoTheme::Pick(hasPlayer ? &playerView : nullptr, hasIni ? &iniView : nullptr);
        }

        // At most `limit` bytes from the end of the file (logs can be large); "" when unreadable.
        std::string ReadTail(const fs::path& file, std::size_t limit, bool& ok)
        {
            ok = false;
            std::ifstream in(file, std::ios::binary);
            if (!in) { return {}; }
            in.seekg(0, std::ios::end);
            const auto size = static_cast<std::size_t>(std::max<std::streamoff>(0, in.tellg()));
            const auto start = size > limit ? size - limit : 0;
            in.seekg(static_cast<std::streamoff>(start));
            std::string text(size - start, '\0');
            in.read(text.data(), static_cast<std::streamsize>(text.size()));
            text.resize(static_cast<std::size_t>(in.gcount()));
            ok = true;
            if (start) {
                const auto line = text.find('\n');
                text = "[... first " + std::to_string(start) + " bytes left out ...]\r\n" + (line == std::string::npos ? text : text.substr(line + 1));
            }
            return text;
        }

        bool Write(const fs::path& file, const std::string& text)
        {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            out << text;
            return static_cast<bool>(out);
        }

        // 0.7.126 (review row 6): written to Settings.json.tmp, then put in place in one step (AtomicFile.h); the old
        // file stays if that fails. Only if the replace itself is refused (a file system without it) is the file
        // written in place, as before 0.7.126.
        void SaveSettingsLocked()
        {
            pageDirty = false;
            std::error_code error;
            fs::create_directories(SettingsFile().parent_path(), error);
            const auto text = Settings::Serialize(settings);
            if (AtomicFile::Write(SettingsFile(), text)) { return; }
            static bool told = false;
            if (!std::exchange(told, true)) { Log("Settings.json could not be replaced through Settings.json.tmp; writing it in place."); }
            if (!Write(SettingsFile(), text)) { Log("Settings.json could not be written."); }
        }

        // Newest first.
        std::vector<fs::path> CrashFiles(std::size_t count)
        {
            std::vector<fs::path> files;
            std::error_code error;
            const auto folder = SkseFolder();
            if (folder.empty() || !fs::is_directory(folder, error)) { return files; }
            fs::directory_iterator it(folder, error); // 1.1.0-test18: stepped with increment(error), so it cannot throw
            for (const fs::directory_iterator end; !error && it != end; it.increment(error)) {
                std::error_code entryError;
                if (it->is_regular_file(entryError) && CrashFileName(Utf8(it->path().filename()))) { files.push_back(it->path()); }
            }
            std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) { return a.filename() > b.filename(); });
            if (files.size() > count) { files.resize(count); }
            return files;
        }

        std::string Clock(const char* format)
        {
            const auto raw = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            std::tm local{};
            localtime_s(&local, &raw);
            char buffer[40]{};
            std::strftime(buffer, sizeof buffer, format, &local);
            return buffer;
        }

        std::string FileStamp(const fs::path& file)
        {
            std::error_code error;
            const auto size = fs::file_size(file, error);
            if (error) { return "not found"; }
            const auto time = fs::last_write_time(file, error);
            if (error) { return std::format("{} bytes", size); }
            const auto system = std::chrono::clock_cast<std::chrono::system_clock>(time);
            return std::format("{} bytes, modified {:%Y-%m-%d %H:%M} UTC", size, std::chrono::floor<std::chrono::minutes>(system));
        }

        struct GameInfo
        {
            std::string game, esp, controller, roster, skse, player;
            bool detailedLog = false;
        };
    }

    void DataLoaded()
    {
        std::string text;
        {
            std::ifstream in(SettingsFile(), std::ios::binary);
            if (in) { text.assign(std::istreambuf_iterator<char>(in), {}); }
        }
        const auto newest = CrashFiles(1);
        std::scoped_lock lock(mutex);
        settings = Settings::Parse(text);
        Settings::detailedLog.store(settings.detailedLog);
        Settings::requiemPerks.store(settings.requiemPerks);
        Settings::allClasses.store(settings.allClasses);
        Settings::allStyles.store(settings.allStyles);
        Settings::allVoices.store(settings.allVoices);
        Settings::hotkey.store(Hotkey::Valid(static_cast<std::uint32_t>(settings.hotkey)) ? settings.hotkey : 0);
        Settings::hotkeyModifiers.store(settings.hotkeyModifiers);
        Log(settings.hotkey ? "Settings: hotkey " + Hotkey::Text(static_cast<std::uint32_t>(settings.hotkey), settings.hotkeyModifiers) + "." : std::string("Settings: no hotkey."));
        Log(std::format("Settings: detailed log {} ({}).", settings.detailedLog ? "on" : "off", text.empty() ? "no Settings.json yet, defaults" : "Settings.json read"));
        if (newest.empty()) { return; }
        const auto name = Utf8(newest.front().filename());
        if (name == settings.lastCrashSeen) { return; }
        bool ok = false;
        const auto crash = ReadTail(newest.front(), 8u << 20, ok);
        const auto check = Check(crash);
        Log(std::format("Newest crash log {}: Actor Builder in the call stack: {}; among the relevant objects: {}.", name,
            check.inStack.empty() ? "no" : "yes", check.inObjects.empty() ? "no" : "yes"));
        noticeCrash = name;
        notice = check.Involved() ? Notice(check, name) : "";
    }

    std::string TakeCrashNotice()
    {
        std::scoped_lock lock(mutex);
        if (noticeCrash.empty()) { return {}; }
        settings.lastCrashSeen = noticeCrash;
        noticeCrash.clear();
        SaveSettingsLocked();
        return std::exchange(notice, {});
    }

    void SetSkseVersion(unsigned int packed)
    {
        std::scoped_lock lock(mutex);
        skseVersion = packed;
    }

    void SetControllerVersion(std::string version)
    {
        std::scoped_lock lock(mutex);
        controllerVersion = version.empty() ? "0.3.44 or older (no version reported)" : std::move(version);
    }

    std::string OptionsJson(const std::string& message)
    {
        using Prisma::Protocol::Quote;
        bool detailed = false, busy = false, requiem = true, allClasses = false, allStyles = false, allVoices = false;
        int key = 0, keyModifiers = 0;
        std::string page;
        {
            std::scoped_lock lock(mutex);
            page = Settings::PageJson(settings);
            detailed = settings.detailedLog;
            allClasses = settings.allClasses;
            allStyles = settings.allStyles;
            allVoices = settings.allVoices;
            requiem = settings.requiemPerks;
            key = settings.hotkey;
            keyModifiers = settings.hotkeyModifiers;
            busy = creating;
        }
        std::error_code error;
        const auto settingsFile = fs::absolute(SettingsFile(), error);
        bool qsoFound = false;
        const auto qso = QsoThemeChoice(qsoFound);
        // 0.7.126 (review row 4): the previous / next key names the open hotkey equals, so the page refuses them too.
        const auto hotkeyNav = Hotkey::Valid(static_cast<std::uint32_t>(key)) ? Settings::ListJson(Settings::NavKeysOf(static_cast<std::uint32_t>(key), keyModifiers)) : std::string("[]");
        return "{\"detailedLog\":" + std::string(detailed ? "true" : "false") +
            ",\"requiemPerks\":" + (requiem ? "true" : "false") + ",\"requiemAvailable\":" + (RequiemPerks::Available() ? "true" : "false") +
            ",\"requiemStatus\":" + Quote(RequiemPerks::StatusText()) +
            ",\"hotkey\":" + Quote(Hotkey::Text(static_cast<std::uint32_t>(key), keyModifiers)) +
            ",\"hotkeyNavKeys\":" + hotkeyNav +
            ",\"capturing\":" + (Settings::hotkeyCapture.load() ? "true" : "false") +
            ",\"allClasses\":" + (allClasses ? "true" : "false") + ",\"allStyles\":" + (allStyles ? "true" : "false") +
            ",\"allVoices\":" + (allVoices ? "true" : "false") +
            ",\"navKeys\":" + NavKeysJson() +
            ",\"hiddenSpells\":" + HiddenSpellsJson() +
            ",\"page\":" + page +
            ",\"qsoFound\":" + (qsoFound ? "true" : "false") + ",\"qsoTheme\":" + std::to_string(qso.id) +
            ",\"qsoSource\":" + Quote(QsoTheme::SourceName(qso.source)) +
            ",\"log\":" + Quote(Utf8(SkseFolder() / L"NPCBMenu.log")) +
            ",\"previousLog\":" + Quote(Utf8(SkseFolder() / L"NPCBMenu-previous.log")) +
            ",\"papyrus\":" + Quote(Utf8(PapyrusFolder())) +
            ",\"crashes\":" + Quote(Utf8(SkseFolder())) +
            ",\"reports\":" + Quote(Utf8(ReportsFolder())) +
            ",\"settings\":" + Quote(Utf8(error ? SettingsFile() : settingsFile)) +
            ",\"busy\":" + (busy ? "true" : "false") +
            ",\"message\":" + Quote(message) + '}';
    }

    void SamplePlaying(const std::string& voice)
    {
        const auto now = std::time(nullptr);
        std::tm local{};
        if (localtime_s(&local, &now) != 0) { return; }
        char stamp[32]{};
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d-%H-%M-%S", &local);
        std::error_code error;
        fs::create_directories(SampleFile().parent_path(), error);
        std::ofstream out(SampleFile(), std::ios::binary | std::ios::trunc);
        if (out) { out << stamp << '|' << voice << "\r\n"; out.flush(); }
    }

    std::string HiddenSpellsJson()
    {
        std::scoped_lock lock(mutex);
        return Settings::HiddenSpellsJson(settings);
    }

    // 0.7.128 (open item 80): the QSNO preset for the state the menu gets at every opening, so the page has its colours
    // before it is shown (the options answer alone came too late or not at all; colours then waited for Settings).
    std::string QsoThemeJson()
    {
        bool found = false;
        const auto qso = QsoThemeChoice(found);
        return "{\"found\":" + std::string(found ? "true" : "false") + ",\"theme\":" + std::to_string(qso.id) +
            ",\"source\":" + Prisma::Protocol::Quote(QsoTheme::SourceName(qso.source)) + "}";
    }

    std::string NavKeysJson()
    {
        using Prisma::Protocol::Quote;
        std::scoped_lock lock(mutex);
        return "[" + Quote(settings.prevKey) + "," + Quote(settings.nextKey) + "]";
    }

    std::string SetOption(const std::string& text)
    {
        std::string key, value;
        bool on = false;
        // 0.7.78 previous / next NPC keys (the menu checks them too; refused here as well if both would be one key).
        if (Settings::ParseKeyOption(text, key, value)) {
            std::scoped_lock lock(mutex);
            const bool prev = key == "prevKey";
            if ((prev ? settings.nextKey : settings.prevKey) == value) {
                return std::format("{} is already the key for the {} actor. Nothing changed.", value, prev ? "next" : "previous");
            }
            // 0.7.126 (review row 4): the open hotkey also closes the menu, so it cannot step through the Actors as well.
            if (Hotkey::Valid(static_cast<std::uint32_t>(settings.hotkey))) {
                const auto same = Settings::NavKeysOf(static_cast<std::uint32_t>(settings.hotkey), settings.hotkeyModifiers);
                if (std::find(same.begin(), same.end(), value) != same.end()) {
                    return std::format("{} is the hotkey that opens and closes Actor Builder, so it cannot also be the {} Actor key. Nothing changed.",
                        Hotkey::Text(static_cast<std::uint32_t>(settings.hotkey), settings.hotkeyModifiers), prev ? "Previous" : "Next");
                }
            }
            (prev ? settings.prevKey : settings.nextKey) = value;
            SaveSettingsLocked();
            Log(std::format("{} Actor key set to {}.", prev ? "Previous" : "Next", value));
            return std::format("{} Actor key: {}.", prev ? "Previous" : "Next", value);
        }
        // 0.7.125 Stage L: the page's own settings (text size, filters, hidden plugins), quiet: no result line.
        // 0.7.126 (review row 6): only marked here; FlushPageSettings writes them once (next page poll or menu close).
        {
            std::scoped_lock lock(mutex);
            bool changed = false;
            if (Settings::PageOption(settings, text, changed)) {
                if (changed) { pageDirty = true; }
                return {};
            }
        }
        // 0.7.79 Hide spell / Hidden spells (Teach spells).
        {
            std::scoped_lock lock(mutex);
            bool changed = false;
            std::string message;
            if (Settings::HideSpellOption(settings, text, changed, message)) {
                if (changed) {
                    SaveSettingsLocked();
                    Log(std::format("Hidden spells: {} ({} hidden).", text, settings.hiddenSpells.size()));
                }
                return message;
            }
        }
        if (!Settings::ParseOption(text, key, on)) { return "Unknown option. Nothing changed."; }
        std::scoped_lock lock(mutex);
        if (key == "requiemPerks") {
            settings.requiemPerks = on;
            Settings::requiemPerks.store(on);
            SaveSettingsLocked();
            Log(std::format("Requiem perks for Actors turned {}.", on ? "on" : "off"));
            if (!RequiemPerks::Available()) { return std::string("Requiem perks ") + (on ? "on" : "off") + ": Requiem Auto NPC Patcher's rule files are not in this load order, so nothing changes."; }
            return on ? "Requiem perks on: every Actor now gets the perks and abilities Requiem gives an NPC of its class and race (not the health, magicka and stamina per-level abilities: the class already grows those)." :
                "Requiem perks off: Actor Builder took back the Requiem perks and abilities it gave (perks other mods gave stay).";
        }
        // 0.7.68: show every class / combat style / voice in the load order (choices already made keep working when off).
        if (key == "allClasses" || key == "allStyles" || key == "allVoices") {
            const bool classes = key == "allClasses", styles = key == "allStyles";
            (classes ? settings.allClasses : styles ? settings.allStyles : settings.allVoices) = on;
            (classes ? Settings::allClasses : styles ? Settings::allStyles : Settings::allVoices).store(on);
            SaveSettingsLocked();
            const char* what = classes ? "classes" : styles ? "combat styles" : "voices";
            Log(std::format("Show all {} turned {}.", what, on ? "on" : "off"));
            return on ? std::format("Every {} in your load order is now offered, below Actor Builder's own list.", classes ? "class" : styles ? "combat style" : "adult voice") :
                std::format("Only Actor Builder's own {} are offered again. NPCs that already have another one keep it.", what);
        }
        if (key == "showCk") { // 0.7.125 decision 16: the combat style window's raw numbers, now a Settings switch
            settings.showCk = on;
            SaveSettingsLocked();
            return on ? "Show CK values on: the combat style window adds the raw Creation Kit numbers and flags." : "Show CK values off.";
        }
        settings.detailedLog = on;
        Settings::detailedLog.store(on);
        SaveSettingsLocked();
        Log(std::format("Detailed log turned {}.", on ? "on" : "off"));
        return on ? "Detailed log on: NPCBMenu.log gets extra detail (menu timing, head parts, dialogue conditions)." : "Detailed log off.";
    }

    void FlushPageSettings()
    {
        std::scoped_lock lock(mutex);
        if (pageDirty) { SaveSettingsLocked(); }
    }

    std::string StartHotkeyCapture()
    {
        Settings::hotkeyCapture.store(true);
        return "Press the key or combination for the hotkey (Ctrl, Shift and Alt can be held with it). Esc cancels.";
    }

    std::string SetHotkey(std::uint32_t code, int modifiers)
    {
        Settings::hotkeyCapture.store(false);
        Settings::frameworkCapture.store(false);
        if (!Hotkey::Valid(code)) { return "That key cannot be the hotkey (the console key opens the console). Hotkey unchanged."; }
        const auto text = Hotkey::Text(code, modifiers);
        std::scoped_lock lock(mutex);
        // 0.7.126 (review row 4): the hotkey also closes the menu, so not Enter, Space, Esc or an Actor key the menu uses.
        // Checked here, so both the menu's Settings page and the SKSE Menu Framework page refuse it.
        if (const auto why = Settings::HotkeyConflict(code, modifiers, text, settings); !why.empty()) {
            Log("Hotkey " + text + " refused: " + why);
            return why;
        }
        settings.hotkey = static_cast<int>(code);
        settings.hotkeyModifiers = modifiers;
        Settings::hotkey.store(static_cast<int>(code));
        Settings::hotkeyModifiers.store(modifiers);
        SaveSettingsLocked();
        Log("Hotkey set to " + text + ".");
        return "Hotkey set: " + text + ". It opens Actor Builder during normal play.";
    }

    std::string ClearHotkey()
    {
        Settings::hotkeyCapture.store(false);
        Settings::frameworkCapture.store(false);
        std::scoped_lock lock(mutex);
        settings.hotkey = 0;
        settings.hotkeyModifiers = 0;
        Settings::hotkey.store(0);
        Settings::hotkeyModifiers.store(0);
        SaveSettingsLocked();
        Log("Hotkey removed.");
        return "Hotkey removed. Open Actor Builder from SKSE Menu Framework.";
    }

    namespace { std::string frameworkMessage; } // guarded by mutex

    std::string StartFrameworkCapture()
    {
        Settings::frameworkCapture.store(true);
        Log("SKSE Menu Framework page: waiting for a hotkey.");
        return "Press the key or combination for the hotkey now (Ctrl, Shift and Alt can be held with it). Esc cancels.";
    }

    std::string CancelFrameworkCapture()
    {
        Settings::frameworkCapture.store(false);
        return "Hotkey unchanged.";
    }

    void SetFrameworkMessage(std::string message)
    {
        std::scoped_lock lock(mutex);
        frameworkMessage = std::move(message);
    }

    std::string FrameworkMessage()
    {
        std::scoped_lock lock(mutex);
        return frameworkMessage;
    }

    // 0.7.79 emergency page (docs/DESIGN-SKSE-PAGE.md): bug report, crash notice and log places.
    namespace { std::string pageReportMessage; } // guarded by mutex

    void CreateFromPage()
    {
        {
            std::scoped_lock lock(mutex);
            pageReportMessage = "Writing the bug report...";
        }
        // The page draws on SKSE Menu Framework's render call; Create reads the game on the main thread.
        SKSE::GetTaskInterface()->AddTask([] {
            Create([](std::string result) {
                Log("SKSE Menu Framework page: " + result);
                std::scoped_lock lock(mutex);
                pageReportMessage = std::move(result);
            });
        });
    }

    std::string PageReportMessage()
    {
        std::scoped_lock lock(mutex);
        return pageReportMessage;
    }

    std::string CrashNoticeWaiting()
    {
        std::scoped_lock lock(mutex);
        return noticeCrash.empty() ? std::string{} : notice;
    }

    std::vector<std::string> LogPlaces()
    {
        return {"Actor Builder's log (fresh at every game launch): " + Utf8(SkseFolder() / L"NPCBMenu.log"),
            "The previous launch's log: " + Utf8(SkseFolder() / L"NPCBMenu-previous.log"),
            "Papyrus logs (only when Papyrus logging is on): " + Utf8(PapyrusFolder()),
            "Crash Logger files (crash-<date>.log): " + Utf8(SkseFolder()),
            "Bug reports: " + Utf8(ReportsFolder())};
    }

    std::string OpenFolder(const std::string& which)
    {
        // 0.7.121: "github" opens the new-issue page in the default browser (behind the game).
        if (which == "github") {
            std::thread([] {
                const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                const std::string url = ReportZip::issueUrl;
                const auto wide = std::wstring(url.begin(), url.end());
                const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", wide.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
                if (result <= 32) { Log(std::format("Opening {} failed (ShellExecute {}).", url, result)); }
                if (SUCCEEDED(com)) { CoUninitialize(); }
            }).detach();
            return std::string("Opened ") + ReportZip::issueUrl + " in your web browser (click the game or press Alt+Tab to get back). Drag the bug report's .zip into the new issue.";
        }
        const auto folder = which == "reports" ? ReportsFolder() : which == "logs" ? SkseFolder() : fs::path();
        if (folder.empty()) { return "Unknown folder. Nothing opened."; }
        std::error_code error;
        fs::create_directories(folder, error);
        // Explorer can take a moment to start: never on the game's thread.
        std::thread([folder] {
            const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
            const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"explore", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
            if (result <= 32) { Log(std::format("Opening {} failed (ShellExecute {}).", Utf8(folder), result)); }
            if (SUCCEEDED(com)) { CoUninitialize(); }
        }).detach();
        return "Opened " + Utf8(folder) + " in Windows Explorer (click the game or press Alt+Tab to get back).";
    }

    void Create(std::function<void(std::string)> done)
    {
        GameInfo info;
        bool busy = false;
        {
            std::scoped_lock lock(mutex);
            busy = std::exchange(creating, true);
        }
        // 1.1.0-test33 (item 155 a): answered with the mutex free. CreateFromPage's answer locks the same mutex, so a second
        // press on the SKSE Menu Framework page while a report was being written could freeze or crash the game.
        if (busy) { done("A bug report is already being written."); return; }
        {
            std::scoped_lock lock(mutex);
            info.controller = controllerVersion.empty() ? "unknown (open the menu after loading a save)" : controllerVersion;
            info.detailedLog = settings.detailedLog;
            info.skse = SkseVersionText(skseVersion);
        }
        // Game side, main thread.
        info.game = REL::Module::get().version().string(".");
        if (auto* player = RE::PlayerCharacter::GetSingleton()) { // 1.1.0-test35: only to take the name out of the crash logs
            if (const char* name = player->GetName()) { info.player = name; }
        }
        if (auto* data = RE::TESDataHandler::GetSingleton()) {
            if (const auto* file = data->LookupModByName("NPCBuilder.esp")) {
                info.esp = file->IsLight() ? std::format("loaded as light plugin FE:{:03X}", file->smallFileCompileIndex) :
                    std::format("loaded at load order {:02X}", file->compileIndex);
            } else {
                info.esp = "NOT loaded";
            }
        }
        info.esp += "; Data/NPCBuilder.esp " + FileStamp("Data/NPCBuilder.esp");
        const auto roster = Roster::Read();
        if (!roster.available) {
            info.roster = "  (not read in this game session yet: open the menu after loading a save)\r\n";
        } else {
            for (std::size_t i = 0; i < 20; ++i) {
                info.roster += std::format("  {:9}: {} | {} | {} | {} | {}\r\n", ActorLabel(static_cast<int>(i)), roster.names[i], roster.states[i],
                    roster.races[i], FollowerText(roster.socials[i]), BehaviourText(roster.behaviours[i]));
            }
        }
        std::thread([info = std::move(info), done = std::move(done)] {
            std::string result;
            try {
                const auto root = ReportsFolder();
                if (root.empty()) { throw std::runtime_error("Documents folder not found"); }
                auto folder = root / FromUtf8(Clock("%Y-%m-%d %H.%M.%S"));
                std::error_code error;
                for (int n = 2; fs::exists(folder, error) && n < 100; ++n) { folder = root / FromUtf8(Clock("%Y-%m-%d %H.%M.%S") + std::format(" ({})", n)); }
                fs::create_directories(folder, error);
                if (error) { throw std::runtime_error("folder could not be created: " + error.message()); }
                const auto user = UserName();
                std::vector<std::string> written;
                std::string missing;
                const auto copy = [&](const fs::path& from, const std::string& to, std::size_t limit, bool crashLog = false) {
                    bool ok = false;
                    auto text = ReadTail(from, limit, ok);
                    if (!ok) { missing += "  " + to + ": not found or not readable\r\n"; return std::string{}; }
                    if (crashLog) { // 1.1.0-test35 (item 162): this log's own character (it may be an older one) and today's
                        auto names = PlayerNames(text);
                        names.push_back(info.player);
                        text = ScrubPlayer(std::move(text), names);
                    }
                    if (Write(folder / FromUtf8(to), ScrubUser(text, user))) { written.push_back(to); }
                    return text;
                };
                const auto skse = SkseFolder();
                copy(skse / L"NPCBMenu.log", "NPCBMenu.log", 16u << 20);
                copy(skse / L"NPCBMenu-previous.log", "NPCBMenu-previous.log", 16u << 20);
                std::string papyrusNote;
                for (int n = 0; n < 4; ++n) {
                    bool ok = false;
                    const auto name = std::format("Papyrus.{}.log", n);
                    const auto log = ReadTail(PapyrusFolder() / FromUtf8(name), 32u << 20, ok);
                    if (!ok) { papyrusNote += "  " + name + ": not found (Papyrus logging off, or fewer sessions)\r\n"; continue; }
                    std::size_t kept = 0;
                    const auto lines = PapyrusLines(log, kept);
                    const auto to = std::format("Papyrus.{}-NPCB-lines.log", n);
                    if (kept && Write(folder / FromUtf8(to), ScrubUser(lines, user))) { written.push_back(to); }
                    papyrusNote += std::format("  {}: {} Actor Builder entries{}\r\n", name, kept, n == 0 ? " (this game session)" : "");
                }
                std::string crashes, lastSample;
                {
                    std::ifstream in(SampleFile(), std::ios::binary);
                    if (in) { std::getline(in, lastSample); }
                }
                for (const auto& file : CrashFiles(3)) {
                    const auto name = Utf8(file.filename());
                    const auto text = copy(file, name, 8u << 20, true);
                    const auto c = Check(text);
                    crashes += "  " + name + "\r\n";
                    if (!c.hasCallStack) { crashes += "    No call stack in this file (Crash Logger stopped early, or another crash logger wrote it): the yes/no below cannot be trusted.\r\n"; }
                    crashes += std::string("    Actor Builder in the crash call stack: ") + (c.inStack.empty() ? "no" : "YES") + "\r\n";
                    if (const auto sample = SampleBeforeCrash(name, lastSample); !sample.empty()) { crashes += "    " + sample + "\r\n"; } // 0.7.78
                    for (const auto& line : c.inStack) { crashes += "      " + ScrubUser(line, user) + "\r\n"; }
                    crashes += std::string("    Actor, form or script among the possible relevant objects: ") + (c.inObjects.empty() ? "no" : "YES") + "\r\n";
                    for (const auto& line : c.inObjects) { crashes += "      " + ScrubUser(line, user) + "\r\n"; }
                }
                if (crashes.empty()) { crashes = "  No Crash Logger files (crash-*.log) found in the SKSE log folder.\r\n"; }
                bool ok = false;
                auto prisma = FirstLineWith(ReadTail(skse / L"PrismaUI.log", 64u << 10, ok), "PrismaUI ");
                const auto sksever = FirstLineWith(ReadTail(skse / L"skse64.log", 64u << 10, ok), "SKSE64 runtime");
                std::string summary = "SolCitrin Actor Builder bug report\r\n================================\r\n";
                summary += "Created: " + Clock("%Y-%m-%d %H:%M:%S") + "\r\n";
                summary += std::string(ReportZip::whereToSend) + "\r\n\r\n";
                summary += "Versions\r\n";
                summary += std::string("  Actor Builder menu (NPCBMenu.dll): ") + menuBuild + "\r\n";
                summary += "  Actor Builder controller scripts: " + info.controller + "\r\n";
                summary += "  NPCBuilder.esp: " + info.esp + "\r\n";
                summary += "  PrismaUI: " + (prisma.empty() ? std::string("unknown (PrismaUI.log not found)") : prisma) + "\r\n";
                summary += "  SKSE: " + (!info.skse.empty() ? info.skse : sksever.empty() ? std::string("unknown") : sksever) + "\r\n";
                summary += "  Skyrim: " + info.game + "\r\n";
                summary += std::string("  Settings: detailed log ") + (info.detailedLog ? "on" : "off") + "\r\n\r\n";
                summary += "Crash logs (newest first, up to 3; copied into this folder)\r\n" + crashes + "\r\n";
                summary += "Papyrus logs (only Actor Builder's lines are copied)\r\n" + papyrusNote + "\r\n";
                summary += "Actors at the last menu opening (name | state | race | follower | behaviour)\r\n" + ScrubUser(info.roster, user) + "\r\n";
                summary += "Files in this report\r\n";
                for (const auto& file : written) { summary += "  " + file + "\r\n"; }
                summary += missing + "\r\n";
                summary += "Privacy\r\n"
                    "  These files hold Windows paths; your Windows user name in them is replaced by <user>.\r\n"
                    "  Your character's name in the crash logs is replaced by <player>.\r\n"
                    "  Crash logs also list every loaded mod and DLL and your PC's CPU, GPU and memory.\r\n"
                    "  Nothing else is collected: no save files, no other mods' Papyrus lines.\r\n"
                    "  Read the files before you share them if you want to check.\r\n";
                if (!Write(folder / L"summary.txt", summary)) { throw std::runtime_error("summary.txt could not be written"); }
                Log("Bug report written: " + Utf8(folder) + std::format(" ({} files + summary.txt).", written.size()));
                // 0.7.121: the same files in ONE .zip next to the folder, then Explorer shows it selected.
                written.push_back("summary.txt");
                std::vector<ReportZip::Entry> entries;
                const auto prefix = Utf8(folder.filename()) + "/";
                for (const auto& name : written) {
                    std::ifstream in(folder / FromUtf8(name), std::ios::binary);
                    if (!in) { continue; }
                    entries.push_back({prefix + name, std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>())});
                }
                const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
                std::tm local{};
                localtime_s(&local, &now);
                const auto [dosTime, dosDate] = ReportZip::DosTime(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
                const auto archive = ReportZip::Build(entries, dosTime, dosDate);
                auto zip = folder;
                zip += L".zip";
                if (archive.empty() || !Write(zip, archive)) {
                    Log("Bug report .zip could not be written: " + Utf8(zip));
                    result = "Bug report created: " + Utf8(folder) + " (" + std::to_string(written.size()) + " files; the .zip could not be made). Open reports folder shows it.";
                } else {
                    Log(std::format("Bug report zip written: {} ({} files, {} bytes).", Utf8(zip), entries.size(), archive.size()));
                    std::thread([zip] {
                        const auto com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
                        const auto args = L"/select,\"" + zip.wstring() + L"\"";
                        const auto shown = reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL));
                        if (shown <= 32) { Log(std::format("Showing the zip in Explorer failed (ShellExecute {}).", shown)); }
                        if (SUCCEEDED(com)) { CoUninitialize(); }
                    }).detach();
                    result = "Bug report created: " + Utf8(zip) + " (" + std::to_string(entries.size()) +
                        " files). Windows Explorer shows it selected. Send that one file: Report on GitHub opens the page.";
                }
            } catch (const std::exception& e) {
                Log(std::string("Bug report failed: ") + e.what());
                result = std::string("The bug report could not be written (") + e.what() + ").";
            }
            {
                std::scoped_lock lock(mutex);
                creating = false;
            }
            done(result);
        }).detach();
    }
}
