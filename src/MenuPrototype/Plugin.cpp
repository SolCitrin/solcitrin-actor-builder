#include "MenuUI.h"
#include "StartupState.h"
#include "PrismaUI.h"
#include "AppearancePersistence.h"
#include "Spells.h"
#include "CopyNpcGame.h"
#include "Behaviour.h"
#include "NotificationLog.h"
#include "BugReportGame.h"
#include "CasingGame.h"
#include "RequiemPerks.h"
#include "VoicePreview.h"
#include "FollowerRouter.h"
#include "ChildCombat.h" // 1.0.1-test7
#include "ChildLook.h" // 1.1.0-test22
#include "ChildClothesTokens.h" // 1.2.1-test1 (roadmap 167)

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <fstream>
#include <string>

using UInt32 = std::uint32_t;
using UInt64 = std::uint64_t;
#include "PluginAPI.h"

#ifndef NPCB_MENU_TESTING
#include <ShlObj.h>
#include <filesystem>
#endif

#ifndef NPCB_MENU_TESTING
namespace NPCB::Startup {
    void InitializeRuntime(const void* skse);
    void __stdcall OnFrameworkEvent(SKSEMenuFramework::Model::EventType event);
}
#endif

namespace
{
    // 0.7.113 (release build 1 of 3): one DLL for Skyrim 1.6.1170 (LoreRim) and the newest Steam build, 1.7.104. Every
    // engine address comes from Address Library IDs (CommonLibSSE-NG v16.12.0 reads both the 1.6 and the 1.7.99+ "format
    // 5" files), so no runtime is named here. Runtimes before 1.6.629 (SE 1.5.97, Skyrim VR 1.4.15) are refused: the
    // structure layouts are the post-629 ones. Packed the way SKSE packs RUNTIME_VERSION_x_y_z: major<<24 | minor<<16 |
    // build<<4.
    constexpr UInt32 runtime1170 = 0x01064920;
    constexpr UInt32 runtimeMinimum = 0x01062750; // 1.6.629
    constexpr bool SupportedRuntime(UInt32 runtime) noexcept { return runtime >= runtimeMinimum; }
    static_assert(SupportedRuntime(runtime1170) && SupportedRuntime(0x01070680) && !SupportedRuntime(0x01050610) &&
        !SupportedRuntime(0x010400F0), "1.6.1170 and 1.7.104 accepted; 1.5.97 and VR 1.4.15 refused");

    std::string RuntimeText(UInt32 runtime)
    {
        return std::to_string(runtime >> 24) + "." + std::to_string((runtime >> 16) & 0xFF) + "." +
            std::to_string((runtime >> 4) & 0xFFF);
    }
    constexpr char pluginName[] = "NPCBMenu";

#ifndef NPCB_MENU_TESTING
    std::filesystem::path LogFolder()
    {
        PWSTR documents = nullptr;
        std::filesystem::path folder;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents))) {
            folder = std::filesystem::path(documents) / L"My Games/Skyrim Special Edition/SKSE";
        }
        CoTaskMemFree(documents);
        return folder;
    }

    // 0.7.56 (user 2026-11-14): NPCBMenu.log starts fresh each launch; the previous launch's log is kept as
    // NPCBMenu-previous.log (the one before that is dropped). It was 11.8 MB and never cleared.
    void StartFreshLog() noexcept
    {
        try {
            // Only inside the game: the native tests load this DLL too and must not rotate the player's log.
            if (!GetModuleHandleW(L"SkyrimSE.exe")) { return; }
            const auto folder = LogFolder();
            if (folder.empty()) { return; }
            std::error_code error;
            if (std::filesystem::exists(folder / L"NPCBMenu.log", error)) {
                std::filesystem::rename(folder / L"NPCBMenu.log", folder / L"NPCBMenu-previous.log", error);
                if (error) { std::filesystem::remove(folder / L"NPCBMenu.log", error); }
            }
        } catch (...) {
        }
    }
#endif

    void Log(const char* message) noexcept
    {
        OutputDebugStringA(message);
#ifndef NPCB_MENU_TESTING
        try {
            static const auto folder = LogFolder();
            if (!folder.empty()) {
                const auto path = folder / L"NPCBMenu.log";
                std::filesystem::create_directories(path.parent_path());
                std::ofstream stream(path, std::ios::app);
                // 0.7.50: local clock time with milliseconds on every line (menu opening speed is measured from it).
                SYSTEMTIME now{};
                GetLocalTime(&now);
                char stamp[24]{};
                std::snprintf(stamp, sizeof stamp, "[%02u:%02u:%02u.%03u] ", now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
                stream << stamp << message << '\n';
            }
        } catch (...) {
            // A logging failure must not prevent loading or affect gameplay.
        }
#endif
    }

    FARPROC ResolveFramework(HMODULE module, const char* name)
    {
        return GetProcAddress(module, name);
    }

#ifndef NPCB_MENU_TESTING
    // Public 1.0.2: an error in one start-up step is written to the log and the next step still runs. Nothing above this
    // catches it, so until 1.0.1 it ended the game before the main menu (a file name in another alphabet did that).
    void Step(const char* name, void (*run)())
    {
        try {
            run();
        } catch (const std::exception& error) {
            Log((std::string("Start-up step \"") + name + "\" stopped with an error; the rest goes on: " + error.what()).c_str());
        } catch (...) {
            Log((std::string("Start-up step \"") + name + "\" stopped with an unknown error; the rest goes on.").c_str());
        }
    }
#endif

    void OnMessage(SKSEMessagingInterface::Message* message)
    {
        if (!message) {
            return;
        }
        if (message->type == SKSEMessagingInterface::kMessage_PostPostLoad) {
            const bool available = NPCB::Framework::Available(GetMenuFrameworkModule(), ResolveFramework);
            const auto api = available ? NPCB::Menu::OfficialAPI() : NPCB::Menu::API{};
            if (NPCB::Menu::Register(api)) {
                Log("Registered SolCitrin Actor Builder/Overview in SKSE Menu Framework (settings and hotkey page).");
#ifndef NPCB_MENU_TESTING
                if (!NPCB::Framework::Subscribe(NPCB::Startup::OnFrameworkEvent)) {
                    NPCB::Startup::status.store(NPCB::Startup::Status::Unavailable);
                    Log("Framework RegisterEventPriority export missing; startup disabled.");
                }
#endif
            } else {
                Log("Menu unavailable: framework DLL or required exports missing. NPCB hotkeys unchanged.");
            }
#ifndef NPCB_MENU_TESTING
            // 1.0.2-test13 (item 120, input rule R1): child Actor code patches before the game's threads run; still after
            // every plugin's kPostLoad, so Slayable / Savage Offspring's patches are seen. Forms come at kDataLoaded.
            NPCB::ChildCombat::InstallPatches();
#endif
        }
#ifndef NPCB_MENU_TESTING
        else if (message->type == SKSEMessagingInterface::kMessage_InputLoaded) {
            // 1.0.2-test13 (item 120, as public 1.0.1): written before the main menu, while no input runs yet (shared input
            // rule R1); it still wraps (runs before) Wheeler's and SKSE Menu Framework's hooks, written at plugin load.
            NPCB::Prisma::InstallInputHook();
        }
        else if (message->type == SKSEMessagingInterface::kMessage_DataLoaded) {
            Step("child Actors", &NPCB::ChildCombat::DataLoaded); // 1.0.1-test7 child Actors (route C); 1.0.2-test13: forms only, patches at kPostPostLoad
            Step("clothes tokens", &NPCB::ChildClothesTokens::DataLoaded); // 1.2.1-test1 (roadmap 167): token handed to a child Actor -> its outfit
            Step("child looks", &NPCB::ChildLook::DataLoaded); // 1.1.0-test22 (item 136): the installed child mod's look
            Step("menu page", &NPCB::Prisma::Initialize);
            Step("looks", &NPCB::Appearance::DataLoaded);
            Step("spells", &NPCB::Spells::DataLoaded);
            Step("behaviour", &NPCB::Behaviour::DataLoaded);
            Step("copy NPC", &NPCB::CopyNpc::DataLoaded); // 0.7.43 crosshair memory
            Step("bug report", &NPCB::BugReport::DataLoaded); // 0.7.56 Settings.json + newest crash check
            Step("race names", &NPCB::Casing::DataLoaded); // 0.7.57 race names as the records spell them
            Step("Requiem perks", &NPCB::RequiemPerks::DataLoaded); // 0.7.60 Requiem Auto NPC Patcher's rules for Actors
            NPCB::Prisma::OpenInputGate(); // 1.0.2-test13 (input rule R2): LAST, the input hook acts only from here on
        }
#endif
        else if (message->type == SKSEMessagingInterface::kMessage_NewGame ||
                   message->type == SKSEMessagingInterface::kMessage_PostLoadGame) {
            const bool loaded = message->type == SKSEMessagingInterface::kMessage_NewGame ||
                message->data != nullptr;
            // 0.7.37: the notification log keeps lines since launch; this line separates saves.
            NPCB::NotificationLog::Separator(message->type == SKSEMessagingInterface::kMessage_NewGame ? "New game started" :
                loaded ? "Save loaded" : "Save load failed");
            NPCB::Startup::Reset(loaded);
#ifndef NPCB_MENU_TESTING
            NPCB::Prisma::Reset();
            NPCB::Appearance::Loaded(loaded);
            NPCB::Behaviour::Loaded(loaded);
            if (loaded) { NPCB::FollowerRouter::Loaded(); } // 0.7.91 front door step 2
            NPCB::VoicePreview::GameLoaded(); // 0.7.78
#endif
            Log(loaded ? "Game available; menu activation can be requested." : "Game load failed; activation disabled.");
        } else if (message->type == SKSEMessagingInterface::kMessage_PreLoadGame) {
            NPCB::Startup::Reset(false);
#ifndef NPCB_MENU_TESTING
            NPCB::Prisma::Reset();
            NPCB::Appearance::Reset();
#endif
        } else if (message->type == SKSEMessagingInterface::kMessage_SaveGame) {
#ifndef NPCB_MENU_TESTING
            NPCB::ChildCombat::BeforeSave(); // 1.0.1-test11: lean-spot flags never go into a save
#endif
        }
    }

    constexpr SKSEPluginVersionData VersionData()
    {
        SKSEPluginVersionData version{};
        version.dataVersion = SKSEPluginVersionData::kVersion;
        version.pluginVersion = 0x01020010; // 1.2.1 (major<<24 | minor<<16 | patch<<4, as SKSE packs versions)
        for (std::size_t i = 0; i < sizeof(pluginName); ++i) {
            version.name[i] = pluginName[i];
        }
        constexpr char author[] = "SolCitrin";
        for (std::size_t i = 0; i < sizeof(author); ++i) {
            version.author[i] = author[i];
        }
        version.versionIndependence = SKSEPluginVersionData::kVersionIndependent_AddressLibraryPostAE |
            SKSEPluginVersionData::kVersionIndependent_StructsPost629;
        // 0.7.113: the 1.7.99+ Address Library encoding ("format 5") is read by CommonLibSSE-NG v16.12.0. SKSE 2.3 (Skyrim
        // 1.7) refuses a plugin without this flag ("must be recompiled for new address library"); SKSE 2.2.6 (1.6.1170)
        // ignores it. No compatibleVersions entry: the plugin is version independent (Address Library), and
        // SKSEPlugin_Load refuses anything before 1.6.629.
        version.versionIndependenceEx = SKSEPluginVersionData::kVersionIndependentEx_AddressLibraryV5;
        return version;
    }
    static_assert(VersionData().dataVersion == 1, "SKSE metadata must be constant initialized");
}

extern "C"
{
    __declspec(dllexport) SKSEPluginVersionData SKSEPlugin_Version = VersionData();

    __declspec(dllexport) bool SKSEPlugin_Query(const SKSEInterface* skse, PluginInfo* info)
    {
        if (!skse || !info) {
            return false;
        }
        info->infoVersion = PluginInfo::kInfoVersion;
        info->name = pluginName;
        info->version = 10;
        return !skse->isEditor && SupportedRuntime(skse->runtimeVersion);
    }

    __declspec(dllexport) bool SKSEPlugin_Load(const SKSEInterface* skse)
    {
        if (!skse || skse->isEditor || !skse->QueryInterface || !skse->GetPluginHandle) {
            return false;
        }
        // 0.7.113: before anything reads game memory or the Address Library (SKSE::Init comes later).
        if (!SupportedRuntime(skse->runtimeVersion)) {
#ifndef NPCB_MENU_TESTING
            StartFreshLog();
#endif
            Log(("Actor Builder " + std::string(NPCB::BugReport::menuBuild) + " needs Skyrim 1.6.629 or later (Anniversary "
                "Edition builds, including 1.7); this game is " + RuntimeText(skse->runtimeVersion) +
                ". Not loading: Skyrim SE 1.5.x and Skyrim VR are not supported.").c_str());
            return false;
        }
        auto* messaging = static_cast<SKSEMessagingInterface*>(skse->QueryInterface(kInterface_Messaging));
        if (!messaging || messaging->interfaceVersion < SKSEMessagingInterface::kInterfaceVersion ||
            !messaging->RegisterListener) {
            return false;
        }
        const auto handle = skse->GetPluginHandle();
        if (handle == kPluginHandle_Invalid || !messaging->RegisterListener(handle, "SKSE", OnMessage)) {
            return false;
        }
#ifndef NPCB_MENU_TESTING
        StartFreshLog();
        NPCB::BugReport::SetSkseVersion(skse->skseVersion); // 0.7.58
        NPCB::Startup::InitializeRuntime(skse);
#endif
        Log(("NPCBMenu " + std::string(NPCB::BugReport::menuBuild) + " loaded on Skyrim " + RuntimeText(skse->runtimeVersion) +
            " (SKSE " + RuntimeText(skse->skseVersion) + ").").c_str());
        return true;
    }
}

namespace NPCB::Startup
{
    void LogBridge(const char* message) noexcept { Log(message); }
}