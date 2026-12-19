#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "FollowerRouter.h"
#include "AppearancePersistence.h"
#include "StartupState.h"
#include "TintPath.h"
#include "PathText.h" // public 1.0.2 crash fix
#include "VoiceCatalog.h"
#include "ChildVoices.h"
#include "CombatStyleCatalog.h"
#include "ClassCatalog.h"
#include "PrismaProtocol.h"
#include "RequiemPerks.h"
#include "Settings.h"
#include "ExtraRecords.h"
#include "VoicePreview.h"
#include "ExtraKey.h"
#include "CasingGame.h"
#include "Looks.h"
#include "LookRestore.h"
#include "ChildCombat.h" // 1.1.0-test16: is the Actor on one of Actor Builder's child races?
#include "ChildLook.h" // 1.1.0-test22: the installed child mod's look
#include "RaceTable.h"
#include "NotificationLog.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cmath>
#include <initializer_list>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <array>
#include <cstring>
#include <vector>
#include <string>
#include <format>
#include <thread>
#include <utility>
#include <objbase.h>
#include "ChildClothesTokens.h" // 1.2.1-test3: ChildBodyDrawn

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::Appearance
{
    namespace
    {
        std::atomic<bool> loaded{false};
        std::array<bool, 20> queued{};
        std::array<bool, 20> restoredOnLoad{};
        std::array<int, 20> settleTries{}; // 1.0.1-test11 (item 117): waits for an Actor to stand before its look
        std::array<int, 20> tintRepairs{}; // 1.1.0-test30 (item 154, main thread): repairs in a row that left a black face
        constexpr int kTintRepairs = 3;
        std::mutex queueMutex;
        void Log(const std::string& message) { Startup::LogBridge(("[NPCB APPEARANCE] " + message).c_str()); }
        bool Key(const std::string& key)
        {
            if (key.size() != 38 || key.substr(0, 6) != "NPCB_A") { return false; }
            for (std::size_t i = 6; i < key.size(); ++i) {
                const auto c = key[i];
                if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) { return false; }
            }
            return true;
        }
        std::filesystem::path PresetPath(const std::string& key, bool exported)
        {
            return std::filesystem::path("Data/SKSE/Plugins/CharGen") /
                (exported ? "Exported" : "Presets") / (key + ".jslot");
        }
        int Slot(RE::Actor* actor)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!actor || !data) { return -1; }
            for (int slot = 0; slot < 20; ++slot) {
                if (data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") == actor &&
                    data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") == actor->GetActorBase()) { return slot; }
            }
            return -1;
        }
        bool HasFace(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            if (Slot(actor) < 0) { return false; }
            auto* base = actor->GetActorBase();
            const bool overlay = base->HasOverlays();
            auto** parts = overlay ? base->GetBaseOverlays() : base->headParts;
            const auto count = overlay ? base->GetNumBaseOverlays() :
                static_cast<std::uint32_t>(base->numHeadParts > 0 ? base->numHeadParts : 0);
            if (!parts || count > 64) { return false; }
            for (std::uint32_t i = 0; i < count; ++i) {
                if (parts[i] && parts[i]->type == RE::BGSHeadPart::HeadPartType::kFace) { return true; }
            }
            return false;
        }
        // 0.7.27 (full LoreRim 2026-11-08): CharGen.SaveCharacterPreset writes NPCB's face snapshot into RaceMenu's own
        // preset folder, where RaceMenu and NPA list it as a user preset (NPA then wants a portrait for it after every
        // load). NPCB only ever reads its copy in CharGen/Exported, so the staging copy is moved (never deleted) into
        // NPCB's own folder, which neither RaceMenu nor NPA reads. Only NPCB_A<32 hex> files are ever touched.
        bool ParkStagingPreset(const std::filesystem::path& source)
        {
            std::error_code error;
            if (!std::filesystem::is_regular_file(source, error)) { return false; }
            const auto folder = std::filesystem::path("Data/SKSE/Plugins/NPCB/Snapshots");
            std::filesystem::create_directories(folder, error);
            auto target = folder / source.filename();
            for (int n = 1; std::filesystem::exists(target, error) && n < 100; ++n) {
                target = folder / std::filesystem::path(source.stem()).concat("-" + std::to_string(n)).concat(source.extension().native());
            }
            std::filesystem::rename(source, target, error);
            if (error) {
                std::error_code copyError;
                if (!std::filesystem::copy_file(source, target, std::filesystem::copy_options::none, copyError)) {
                    Log("Snapshot " + PathText(source.filename()) + " could not be moved out of RaceMenu's preset folder: " + error.message());
                    return false;
                }
                std::filesystem::remove(source, copyError);
            }
            return true;
        }
        void ParkStagingPreset(const std::string& key)
        {
            if (Key(key)) { ParkStagingPreset(PresetPath(key, false)); }
        }
        void ParkAllStagingPresets()
        {
            std::error_code error;
            const auto folder = std::filesystem::path("Data/SKSE/Plugins/CharGen/Presets");
            if (!std::filesystem::is_directory(folder, error)) { return; }
            std::vector<std::filesystem::path> found;
            std::filesystem::directory_iterator it(folder, error); // 1.1.0-test18: stepped with increment(error), so it cannot throw
            for (const std::filesystem::directory_iterator end; !error && it != end; it.increment(error)) {
                if (it->path().extension() == ".jslot" && Key(PathText(it->path().stem()))) { found.push_back(it->path()); }
            }
            int moved = 0;
            for (const auto& path : found) { moved += ParkStagingPreset(path) ? 1 : 0; }
            if (!found.empty()) {
                Log(std::format("Moved {} of {} NPCB face snapshot(s) out of RaceMenu's preset folder into SKSE/Plugins/NPCB/Snapshots.", moved, found.size()));
            }
        }
        std::string NewPresetKey(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            if (Slot(actor) < 0 || !HasFace(nullptr, actor)) { return {}; }
            GUID id{};
            if (FAILED(CoCreateGuid(&id))) { return {}; }
            // Unique immutable files avoid an older save inheriting a later
            // save's appearance. No NPC names or external assignment keys used.
            std::string key = "NPCB_A";
            const auto* bytes = reinterpret_cast<const unsigned char*>(&id);
            for (std::size_t i = 0; i < sizeof(id); ++i) { key += std::format("{:02x}", bytes[i]); }
            std::error_code error;
            std::filesystem::create_directories(PresetPath(key, false).parent_path(), error);
            if (error) { return {}; }
            return key;
        }
        // Read-only beast starters shipped in the NPCB mod (built from vanilla
        // Skyrim.esm commoners). Never written by NPCB; only loaded/checked.
        // Papyrus strings are case-INSENSITIVE and interned: "..." + "Male" can
        // arrive as "...male" when another script already holds "male". Compare
        // the way Papyrus does and hand back the canonical spelling.
        // 0.7.9: one starter per menu race and sex (20). 1.1.0-test16: one per child race and sex (8). LookRestore.h.
        std::string StarterKey(const std::string& key) { return LookRestore::Starter(key); }
        // 0.7.92 (S2): the 20 local legacy looks NPCB_Legacy_01..20 are read-only like the starters (never written by
        // Actor Builder; generated on the user's PC into the mod "NPCB Local - Legacy Looks").
        std::string ReadOnlyKey(const std::string& key)
        {
            const auto starter = StarterKey(key);
            if (!starter.empty()) { return starter; }
            const int legacy = LookRestore::LegacySlot(key);
            return legacy >= 0 ? LookRestore::LegacyKey(legacy) : std::string();
        }
        bool HasPreset(RE::StaticFunctionTag*, std::string key)
        {
            const auto starter = ReadOnlyKey(key);
            if (!Key(key) && starter.empty()) {
                Log("HasPreset refused unknown key '" + key + "'.");
                return false;
            }
            const auto canonical = starter.empty() ? key : starter;
            std::error_code error;
            const auto slot = PresetPath(canonical, true);
            const auto size = std::filesystem::file_size(slot, error);
            if (error || size < 32 || size > 16 * 1024 * 1024) {
                // 1.0.1 (item 104): a missing Legacy Looks preset is normal (public installs have none), so that case
                // is logged only with "Detailed log". Any other failure still logs.
                const bool missingLegacy = LookRestore::LegacySlot(canonical) >= 0 &&
                    error == std::make_error_condition(std::errc::no_such_file_or_directory);
                if (missingLegacy && !Settings::detailedLog.load()) { return false; }
                std::error_code cwdError;
                Log(std::format("HasPreset '{}': preset {} unusable (size={}, error={}); cwd={}", key, PathText(slot),
                    error ? 0 : size, error.message(), PathText(std::filesystem::current_path(cwdError))));
                return false;
            }
            const auto tint = std::filesystem::path("Data/Textures/CharGen/Exported") / (canonical + ".dds");
            const auto tintSize = std::filesystem::file_size(tint, error);
            if (error || tintSize < 128 || tintSize > 64 * 1024 * 1024) {
                std::error_code cwdError;
                Log(std::format("HasPreset '{}': tint {} unusable (size={}, error={}); cwd={}", key, PathText(tint),
                    error ? 0 : tintSize, error.message(), PathText(std::filesystem::current_path(cwdError))));
                return false;
            }
            return true;
        }
        std::string OwnPartsOnSnapshot(RE::Actor* actor, const std::string& content);
        std::string ShownHairColorOnSnapshot(RE::Actor* actor, const std::string& content);
        std::uint32_t SkyrimRaceID(const RE::TESRace* race); // 0.7.114
        // 1.1.0-test22 (item 136): does the preset hold the installed child mod's child face?
        bool HoldsModChildFace(const std::string& content)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            for (const auto& id : LookRestore::PresetHeadPartIds(content)) {
                std::string plugin;
                std::uint32_t local = 0;
                if (data && LookRestore::SplitFormIdentifier(id, plugin, local) && ChildLook::IsModFace(data->LookupForm<RE::BGSHeadPart>(local, plugin))) { return true; }
            }
            return false;
        }
        bool StagePreset(RE::StaticFunctionTag*, std::string key, RE::Actor* actor)
        {
            if (!Key(key)) { return false; }
            // 0.7.27: whatever happens below, the staging copy leaves RaceMenu's preset folder when this returns.
            struct Park { std::string key; ~Park() { ParkStagingPreset(key); } } park{key};
            if (!HasFace(nullptr, actor)) { return false; }
            const bool childRace = ChildCombat::IsScabChildRace(actor->GetRace());
            try {
                const auto source = PresetPath(key, false);
                const auto size = std::filesystem::file_size(source);
                if (size < 32 || size > 16 * 1024 * 1024) { return false; }
                const std::string content = [&] {
                    std::ifstream stream(source, std::ios::binary);
                    return std::string(std::istreambuf_iterator<char>(stream), {});
                }();
                if (content.size() != size || content.find("\"headParts\"") == std::string::npos ||
                    content.find("\"formId\"") == std::string::npos) { return false; }
                // 1.1.0-test16 (user 2026-12-11): a child's face is never kept as the Actor's own look.
                if (!LookRestore::MayKeepLook(childRace, content) || HoldsModChildFace(content)) {
                    Log(std::format("Capture refused: slot {} {}; its own adult look stays as it was stored.", Slot(actor) + 1,
                        childRace ? "is a child now" : "shows a child's head"));
                    return false;
                }
                // LoadCharacter maps an Exported/<key>.dds tint. Preserve the
                // NPC's existing texture instead of exporting the player's tint.
                auto* face = actor->GetFaceNode();
                // 0.7.95: on a vampire race (race flag "overlay head part list") GetCurrentHeadPartByType gives the race's
                // overlay head, but the head RaceMenu built is the NPC's own: look its own face part up first.
                auto* facePart = actor->GetActorBase()->GetHeadPartByType(RE::BGSHeadPart::HeadPartType::kFace);
                if (!facePart || !face || !face->GetObjectByName(facePart->formEditorID)) {
                    facePart = actor->GetActorBase()->GetCurrentHeadPartByType(RE::BGSHeadPart::HeadPartType::kFace);
                }
                auto* object = face && facePart ? face->GetObjectByName(facePart->formEditorID) : nullptr;
                auto* geometry = object ? object->AsGeometry() : nullptr;
                auto* property = geometry ? geometry->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
                auto* shader = property ? netimmerse_cast<RE::BSLightingShaderProperty*>(property) : nullptr;
                auto* material = shader && shader->material && shader->material->GetType() == RE::BSShaderMaterial::Type::kLighting ?
                    static_cast<RE::BSLightingShaderMaterialBase*>(shader->material) : nullptr;
                const char* liveTint = material && material->textureSet ?
                    material->textureSet->GetTexturePath(RE::BSTextureSet::Texture::kMultilayer) : nullptr;
                std::string tint = liveTint ? liveTint : "";
                if (tint.empty()) {
                    // 0.7.26: full LoreRim replaces the default heads (e.g. 00KLH_FemaleHeadNord) and the live face then
                    // carries no tint path. An NPC NPCB has not changed yet still wears its plugin face, whose tint
                    // NPCB ships as FaceGen: use that file. Never export the player's tint.
                    const int slot = Slot(actor);
                    // 0.7.114 (beast keep face): that FaceGen tint is the plugin's Nord face; never put it under a
                    // Khajiit or Argonian head. Keep current face is then refused (the controller says so).
                    if (auto* race = actor->GetRace(); race && RaceTable::IsBeast(SkyrimRaceID(race))) {
                        Log(std::format("Capture refused: the beast face of slot {} has no tint path, and Actor Builder's own FaceGen tint is a human one.", slot + 1));
                        return false;
                    }
                    const auto fallback = slot >= 0 ? std::format("textures/actors/character/facegendata/facetint/npcbuilder.esp/{:08x}.dds", 0x800 + slot) : std::string{};
                    std::error_code missing;
                    const auto head = facePart && facePart->formEditorID.c_str() ? facePart->formEditorID.c_str() : "?";
                    if (!fallback.empty() && std::filesystem::is_regular_file(std::filesystem::path("Data") / fallback, missing)) {
                        Log(std::format("Live face (head {}) has no tint path; using NPCB's own FaceGen tint {}.", head, fallback));
                        tint = fallback;
                    } else {
                        Log(std::format("Capture refused: live face (head {}) has no tint path and no NPCB FaceGen tint file exists for slot {}. Never export player appearance as an NPC.", head, slot + 1));
                        return false;
                    }
                }
                const auto normalized = NormalizeTintPath(tint.c_str());
                if (!normalized) {
                    Log("Capture refused: unsafe or unsupported NPC tint path.");
                    return false;
                }
                const auto tintSource = std::filesystem::path("Data") / *normalized;
                Log("NPC tint capture source: " + PathText(tintSource));
                const auto tintDestination = std::filesystem::path("Data/Textures/CharGen/Exported") / (key + ".dds");
                std::filesystem::create_directories(tintDestination.parent_path());
                if (!std::filesystem::copy_file(tintSource, tintDestination, std::filesystem::copy_options::none)) { return false; }
                const auto destination = PresetPath(key, true);
                std::filesystem::create_directories(destination.parent_path());
                // 0.7.95 keep-face skin fix: RaceMenu writes "tintInfo": null for an NPC; the capture carries the NPC's
                // current body tone instead, so the face keeps its skin colour on the new race and after every load.
                const auto tone = actor->GetActorBase()->bodyTintColor;
                const std::uint32_t argb = 0xFF000000u | (static_cast<std::uint32_t>(tone.red) << 16) |
                    (static_cast<std::uint32_t>(tone.green) << 8) | static_cast<std::uint32_t>(tone.blue);
                // 0.7.96 (fix B): on a vampire race the NPC wears its race's eyes through the race look; its own look
                // (the snapshot) keeps the NPC's own eyes and mouth.
                const auto own = ShownHairColorOnSnapshot(actor, OwnPartsOnSnapshot(actor, content));
                const auto withTone = LookRestore::WithSkinTone(own, argb);
                // Exclusive write: never replace a preset referenced by a save.
                std::error_code exists;
                if (std::filesystem::exists(destination, exists)) { return false; }
                {
                    std::ofstream out(destination, std::ios::binary);
                    out.write(withTone.data(), static_cast<std::streamsize>(withTone.size()));
                    if (!out) { return false; }
                }
                Log(std::format("Captured immutable RaceMenu NPC preset/tint {}; no player export or external-head mode{}.", key,
                    withTone == own ? std::string() : std::format("; skin tone {:02X}{:02X}{:02X} written into it", tone.red, tone.green, tone.blue)));
                return HasPreset(nullptr, key);
            } catch (const std::exception& e) { Log(std::string("Preset staging failed: ") + e.what()); return false; }
        }
        // Body skin tone (TESNPC QNAM) as NPCBuilder.esp defines it. Recorded at
        // kDataLoaded, before any save applies its changes (NPA does the same for
        // its revert). RaceMenu sets this tone only from a preset's tintInfo, and
        // presets saved from NPCs have none, so a beast starter's tone would stay.
        std::array<RE::Color, 20> originalSkin{};
        std::atomic<bool> skinRecorded{false};
        void RecordOriginalSkinTones()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            int found = 0;
            for (int slot = 0; slot < 20; ++slot) {
                if (auto* base = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp")) {
                    originalSkin[slot] = base->bodyTintColor;
                    ++found;
                }
            }
            skinRecorded.store(found == 20);
            Log(std::format("Recorded original skin tones for {}/20 NPCB bases.", found));
        }
        bool PresetHasSkinTone(const std::string& key)
        {
            const auto starter = ReadOnlyKey(key);
            if (!Key(key) && starter.empty()) { return false; }
            std::ifstream stream(PresetPath(starter.empty() ? key : starter, true), std::ios::binary);
            const std::string content((std::istreambuf_iterator<char>(stream)), {});
            const auto at = content.find("\"tintInfo\"");
            if (at == std::string::npos) { return false; }
            const auto value = content.find_first_not_of(" \t\r\n:", at + 10);
            return value != std::string::npos && content[value] == '[';
        }
        // 0.7.92 (S2): in a save made before the Actors had their own starting faces ("legacy" in the controller's
        // answer), the original skin tone is the OLD plugin's, carried by the legacy look's tintInfo; else NPCBuilder.esp's.
        bool LegacySave();
        bool LegacySkin(int slot, RE::Color& color)
        {
            static std::mutex skinMutex;
            static std::array<int, 20> state{}; // 0 not read, 1 read, -1 unreadable
            static std::array<RE::Color, 20> tone{};
            std::scoped_lock lock(skinMutex);
            if (state[slot] == 0) {
                std::ifstream stream(PresetPath(LookRestore::LegacyKey(slot), true), std::ios::binary);
                const std::string content((std::istreambuf_iterator<char>(stream)), {});
                std::uint32_t argb = 0;
                state[slot] = LookRestore::LegacySkinTone(content, argb) ? 1 : -1;
                tone[slot].red = static_cast<std::uint8_t>((argb >> 16) & 0xFF);
                tone[slot].green = static_cast<std::uint8_t>((argb >> 8) & 0xFF);
                tone[slot].blue = static_cast<std::uint8_t>(argb & 0xFF);
                tone[slot].alpha = static_cast<std::uint8_t>((argb >> 24) & 0xFF);
                if (state[slot] < 0) { Log(std::format("Legacy look {} has no readable skin tone; NPCBuilder.esp's is used.", LookRestore::LegacyKey(slot))); }
            }
            color = tone[slot];
            return state[slot] > 0;
        }
        bool RestoreSkinTone(RE::StaticFunctionTag*, RE::Actor* actor, std::string key)
        {
            const auto slot = Slot(actor);
            if (slot < 0 || !skinRecorded.load()) { return false; }
            if (!key.empty() && PresetHasSkinTone(key)) { return true; }
            auto* base = actor->GetActorBase();
            const auto before = base->bodyTintColor;
            RE::Color after = originalSkin[slot];
            const bool legacy = LegacySave() && LegacySkin(slot, after);
            base->bodyTintColor = after;
            Log(std::format("Skin tone slot={} restored {:02X}{:02X}{:02X} -> {:02X}{:02X}{:02X} (preset '{}' has none){}",
                slot + 1, before.red, before.green, before.blue, after.red, after.green, after.blue, key,
                legacy ? "; the old plugin tone of this save made before S2" : ""));
            return true;
        }
        // 0.7.68: the record an ExtraKey ("@Plugin.esp|0123AB") names, if it exists and has that type.
        template <class T>
        T* LookupExtra(const std::string& key)
        {
            std::string plugin;
            std::uint32_t local = 0;
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data || !ExtraKey::Parse(key, plugin, local)) { return nullptr; }
            return data->LookupForm<T>(local, plugin);
        }
        // 0.7.11 voices. SKSE ActorBase.SetVoiceType edits the base form in memory
        // only; nothing reaches the save (UESP: SKSE ActorBase setters are lost
        // between sessions). So: originals recorded here at kDataLoaded, every load
        // first puts all 20 originals back (else a voice set in another save of this
        // session would leak in), then the controller reapplies its assignments.
        std::array<RE::BGSVoiceType*, 20> originalVoice{};
        std::array<RE::BGSVoiceType*, Voices::catalog.size()> catalogVoice{};
        std::atomic<bool> voicesRecorded{false};
        void RecordVoices()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            int found = 0, resolved = 0;
            for (int slot = 0; slot < 20; ++slot) {
                auto* base = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp");
                originalVoice[slot] = base ? base->voiceType : nullptr;
                found += originalVoice[slot] ? 1 : 0;
            }
            for (std::size_t i = 0; i < Voices::catalog.size(); ++i) {
                const auto& entry = Voices::catalog[i];
                auto* voice = data->LookupForm<RE::BGSVoiceType>(entry.formID, entry.plugin);
                // Sex must match the record's own Female flag, or the entry is unusable.
                const bool female = voice && voice->data.flags.all(RE::VOICE_TYPE_DATA::Flag::kFemale);
                catalogVoice[i] = voice && female == entry.female ? voice : nullptr;
                if (catalogVoice[i]) { ++resolved; }
                else { Log(std::format("Voice catalog entry {} unresolved or wrong sex ({} {:06X}).", entry.key, entry.plugin, entry.formID)); }
            }
            voicesRecorded.store(found == 20);
            Log(std::format("Recorded original voices for {}/20 NPCB bases; catalog {}/{} voices resolved.",
                found, resolved, Voices::catalog.size()));
        }
        int VoiceIndex(const RE::BGSVoiceType* voice)
        {
            for (std::size_t i = 0; voice && i < catalogVoice.size(); ++i) {
                if (catalogVoice[i] == voice) { return static_cast<int>(i); }
            }
            return -1;
        }
        // Papyrus strings are case-insensitive: compare like Papyrus does.
        RE::BGSVoiceType* ResolveVoice(RE::StaticFunctionTag*, std::string key, RE::Actor* actor)
        {
            const auto slot = Slot(actor);
            if (slot < 0 || !voicesRecorded.load()) { return nullptr; }
            if (_stricmp(key.c_str(), std::string(Voices::original).c_str()) == 0) { return originalVoice[slot]; }
            const bool female = actor->GetActorBase()->IsFemale();
            for (std::size_t i = 0; i < Voices::catalog.size(); ++i) {
                if (_stricmp(key.c_str(), std::string(Voices::catalog[i].key).c_str()) == 0) {
                    if (Voices::catalog[i].female != female) {
                        Log(std::format("ResolveVoice refused {} for slot {}: wrong sex.", key, slot + 1));
                        return nullptr;
                    }
                    return catalogVoice[i];
                }
            }
            // 0.7.68: a load-order voice ("@Plugin|ID"): only adult humanoid voices (ExtraRecords), matching sex.
            if (auto* voice = LookupExtra<RE::BGSVoiceType>(key)) {
                const bool voiceFemale = voice->data.flags.all(RE::VOICE_TYPE_DATA::Flag::kFemale);
                if (VoiceIndex(voice) < 0 && !Extras::VoiceAllowed(voice)) { Log("ResolveVoice refused " + key + ": not an adult humanoid voice."); return nullptr; }
                if (voiceFemale != female) { Log(std::format("ResolveVoice refused {} for slot {}: wrong sex.", key, slot + 1)); return nullptr; }
                return voice;
            }
            Log("ResolveVoice refused unknown key '" + key + "'.");
            return nullptr;
        }
        RE::BGSVoiceType* OriginalVoice(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            const auto slot = Slot(actor);
            return slot < 0 ? nullptr : originalVoice[slot];
        }
        // Menu text for a voice form (catalog key, else its editor ID).
        std::string VoiceName(RE::StaticFunctionTag*, RE::BGSVoiceType* voice)
        {
            if (!voice) { return {}; }
            const auto index = VoiceIndex(voice);
            if (index >= 0) { return std::string(Voices::catalog[index].key); }
            if (const auto* extra = Extras::Find(voice)) { return extra->label; }
            const char* id = voice->GetFormEditorID();
            return id ? id : std::format("{:08X}", voice->GetFormID());
        }
        // 1.1.0-test19 (item 130): the two child voices' rules for the controller (ChildVoices.h).
        bool IsChildVoiceNative(RE::StaticFunctionTag*, RE::BGSVoiceType* voice) { return IsChildVoice(voice); }
        std::string ChildVoiceRefusalNative(RE::StaticFunctionTag*, RE::Actor* actor, RE::BGSVoiceType* voice) { return ChildVoiceRefusal(Slot(actor), voice); }
        std::atomic<bool> adultScenes{false};
        void FindAdultSceneMods()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            std::string found;
            for (const char* plugin : {"OStim.esp", "SexLab.esm"}) {
                if (data && data->LookupModByName(plugin)) { found += (found.empty() ? "" : ", ") + std::string(plugin); }
            }
            for (const char* dll : {"OStim.dll", "SexLabUtil.dll"}) {
                if (GetModuleHandleA(dll)) { found += (found.empty() ? "" : ", ") + std::string(dll); }
            }
            adultScenes.store(!found.empty());
            Log(found.empty() ? std::string("Child voices: neither OStim nor SexLab is installed; adults can have them too.") :
                "Child voices: only for child Actors, because OStim or SexLab is installed (" + found + ").");
        }
        void RestoreOriginalVoices()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data || !voicesRecorded.load()) { return; }
            int changed = 0;
            for (int slot = 0; slot < 20; ++slot) {
                auto* base = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp");
                if (base && originalVoice[slot] && base->voiceType != originalVoice[slot]) {
                    base->voiceType = originalVoice[slot];
                    ++changed;
                }
            }
            Log(std::format("Load: original voices put back on {} NPCB bases before reapplying assignments.", changed));
        }
        class VoiceRestorationResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            void operator()(RE::BSScript::Variable value) override
            {
                Log("Voice restoration: " + (value.IsString() ? std::string(value.GetString()) : std::string("invalid response")));
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        };
        // 0.7.14 combat styles: same reapply pattern as voices. SKSE
        // ActorBase.SetCombatStyle edits the base in memory only (not saved), so the
        // originals are recorded here, all 20 are put back on every load, then the
        // controller reapplies its assignments. A running fight keeps its style.
        std::array<RE::TESCombatStyle*, 20> originalCombatStyle{};
        std::array<RE::TESCombatStyle*, CombatStyles::catalog.size()> catalogCombatStyle{};
        std::atomic<bool> combatStylesRecorded{false};
        void RecordCombatStyles()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            int found = 0, resolved = 0;
            for (int slot = 0; slot < 20; ++slot) {
                auto* base = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp");
                originalCombatStyle[slot] = base ? base->combatStyle : nullptr;
                found += originalCombatStyle[slot] ? 1 : 0;
            }
            for (std::size_t i = 0; i < CombatStyles::catalog.size(); ++i) {
                const auto& entry = CombatStyles::catalog[i];
                catalogCombatStyle[i] = data->LookupForm<RE::TESCombatStyle>(entry.formID, entry.plugin);
                if (catalogCombatStyle[i]) { ++resolved; }
                else { Log(std::format("Combat style catalog entry {} unresolved ({} {:06X}).", entry.key, entry.plugin, entry.formID)); }
            }
            combatStylesRecorded.store(found == 20);
            Log(std::format("Recorded original combat styles for {}/20 NPCB bases; catalog {}/{} styles resolved.",
                found, resolved, CombatStyles::catalog.size()));
        }
        // Papyrus strings are case-insensitive: compare like Papyrus does.
        RE::TESCombatStyle* ResolveCombatStyle(RE::StaticFunctionTag*, std::string key, RE::Actor* actor)
        {
            const auto slot = Slot(actor);
            if (slot < 0 || !combatStylesRecorded.load()) { return nullptr; }
            if (_stricmp(key.c_str(), std::string(CombatStyles::original).c_str()) == 0) { return originalCombatStyle[slot]; }
            for (std::size_t i = 0; i < CombatStyles::catalog.size(); ++i) {
                if (_stricmp(key.c_str(), std::string(CombatStyles::catalog[i].key).c_str()) == 0) { return catalogCombatStyle[i]; }
            }
            if (auto* style = LookupExtra<RE::TESCombatStyle>(key)) { return style; } // 0.7.68: any style in the load order
            Log("ResolveCombatStyle refused unknown key '" + key + "'.");
            return nullptr;
        }
        RE::TESCombatStyle* OriginalCombatStyle(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            const auto slot = Slot(actor);
            return slot < 0 ? nullptr : originalCombatStyle[slot];
        }
        // Menu key of a combat style: catalog key, else its editor ID.
        std::string CombatStyleName(RE::StaticFunctionTag*, RE::TESCombatStyle* style)
        {
            if (!style) { return {}; }
            for (std::size_t i = 0; i < catalogCombatStyle.size(); ++i) {
                if (catalogCombatStyle[i] == style) { return std::string(CombatStyles::catalog[i].key); }
            }
            if (const auto* extra = Extras::Find(style)) { return extra->label; }
            const char* id = style->GetFormEditorID();
            return id && *id ? std::string(id) : std::format("{:08X}", style->GetFormID());
        }
        void RestoreOriginalCombatStyles()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data || !combatStylesRecorded.load()) { return; }
            int changed = 0;
            for (int slot = 0; slot < 20; ++slot) {
                auto* base = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp");
                if (base && originalCombatStyle[slot] && base->combatStyle != originalCombatStyle[slot]) {
                    base->combatStyle = originalCombatStyle[slot];
                    ++changed;
                }
            }
            Log(std::format("Load: original combat styles put back on {} NPCB bases before reapplying assignments.", changed));
        }
        class CombatStyleRestorationResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            void operator()(RE::BSScript::Variable value) override
            {
                Log("Combat style restoration: " + (value.IsString() ? std::string(value.GetString()) : std::string("invalid response")));
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        };
        // 0.7.15 classes. SKSE ActorBase.SetClass is not saved and recalculates no stats
        // (DevBench test 2026-11-07), so: base class uses the voice reapply pattern, and the
        // stats are computed here (ClassCatalog.h formula) for the controller to set on the
        // reference with SetActorValue (per-reference values are saved with the game).
        Classes::Settings ClassSettings();
        std::array<RE::TESClass*, 20> originalClass{};
        std::array<RE::TESClass*, Classes::catalog.size()> catalogClass{};
        std::atomic<bool> classesRecorded{false};
        void RecordClasses()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            int found = 0, resolved = 0;
            for (int slot = 0; slot < 20; ++slot) {
                auto* base = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp");
                originalClass[slot] = base ? base->npcClass : nullptr;
                found += originalClass[slot] ? 1 : 0;
            }
            for (std::size_t i = 0; i < Classes::catalog.size(); ++i) {
                const auto& entry = Classes::catalog[i];
                catalogClass[i] = data->LookupForm<RE::TESClass>(entry.formID, "Skyrim.esm");
                if (catalogClass[i]) { ++resolved; }
                else { Log(std::format("Class catalog entry {} unresolved (Skyrim.esm {:06X}).", entry.key, entry.formID)); }
            }
            classesRecorded.store(found == 20);
            Log(std::format("Recorded original classes for {}/20 NPCB bases; catalog {}/{} classes resolved.",
                found, resolved, Classes::catalog.size()));
            const auto settings = ClassSettings();
            Log(std::format("Auto-calc settings: iAVDSkillStart {}, iAVDSkillsLevelUp {}, iAVDhmsLevelUp {}, fNPCHealthLevelBonus {}.",
                settings.skillStart, settings.skillsPerLevel, settings.attributesPerLevel, settings.healthPerLevel));
        }
        RE::TESClass* ResolveClass(RE::StaticFunctionTag*, std::string key, RE::Actor* actor)
        {
            const auto slot = Slot(actor);
            if (slot < 0 || !classesRecorded.load()) { return nullptr; }
            if (_stricmp(key.c_str(), std::string(Classes::original).c_str()) == 0) { return originalClass[slot]; }
            for (std::size_t i = 0; i < Classes::catalog.size(); ++i) {
                if (_stricmp(key.c_str(), std::string(Classes::catalog[i].key).c_str()) == 0) { return catalogClass[i]; }
            }
            if (auto* cls = LookupExtra<RE::TESClass>(key)) { return cls; } // 0.7.68: any class in the load order
            Log("ResolveClass refused unknown key '" + key + "'.");
            return nullptr;
        }
        RE::TESClass* OriginalClass(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            const auto slot = Slot(actor);
            return slot < 0 ? nullptr : originalClass[slot];
        }
        std::string ClassName(RE::StaticFunctionTag*, RE::TESClass* cls)
        {
            if (!cls) { return {}; }
            for (std::size_t i = 0; i < catalogClass.size(); ++i) {
                if (catalogClass[i] == cls) { return std::string(Classes::catalog[i].key); }
            }
            if (const auto* extra = Extras::Find(cls)) { return extra->label; }
            const char* id = cls->GetFormEditorID();
            return id && *id ? std::string(id) : std::format("{:08X}", cls->GetFormID());
        }
        // 0.7.18: the auto-calc game settings as loaded (LoreRim changes three of them).
        Classes::Settings ClassSettings()
        {
            Classes::Settings settings;
            if (auto* gmst = RE::GameSettingCollection::GetSingleton()) {
                if (auto* s = gmst->GetSetting("iAVDSkillStart")) { settings.skillStart = s->GetInteger(); }
                if (auto* s = gmst->GetSetting("iAVDSkillsLevelUp")) { settings.skillsPerLevel = s->GetInteger(); }
                if (auto* s = gmst->GetSetting("iAVDhmsLevelUp")) { settings.attributesPerLevel = s->GetInteger(); }
                if (auto* s = gmst->GetSetting("fNPCHealthLevelBonus")) { settings.healthPerLevel = s->GetFloat(); }
            }
            return settings;
        }
        // 18 skills (CLAS order), health, magicka, stamina for this NPCB actor with the given
        // class at its CURRENT level and race. Empty on failure (not an NPCB actor, no race).
        std::vector<float> ClassStatsFor(RE::Actor* actor, RE::TESClass* cls, bool log);
        std::vector<float> ClassStats(RE::StaticFunctionTag*, RE::Actor* actor, RE::TESClass* cls) { return ClassStatsFor(actor, cls, true); }
        // 0.7.68: log = false for the class window's rows (every class in the load order with Show all classes).
        std::vector<float> ClassStatsFor(RE::Actor* actor, RE::TESClass* cls, bool log)
        {
            const auto slot = Slot(actor);
            auto* base = actor ? actor->GetActorBase() : nullptr;
            auto* race = actor ? actor->GetRace() : nullptr;
            if (slot < 0 || !cls || !base || !race) { return {}; }
            std::array<std::uint8_t, 18> skillWeights{};
            std::array<std::uint8_t, 3> attributeWeights{};
            static_assert(sizeof(cls->data.skillWeights) == 18 && sizeof(cls->data.attributeWeights) == 3);
            std::memcpy(skillWeights.data(), &cls->data.skillWeights, 18);
            std::memcpy(attributeWeights.data(), &cls->data.attributeWeights, 3);
            std::array<int, 18> bonus{};
            for (const auto& boost : race->data.skillBoosts) {
                const auto av = static_cast<int>(boost.skill.get());
                if (av >= 6 && av <= 23) { bonus[av - 6] += boost.bonus; }
            }
            const std::array<float, 3> start{race->data.startingHealth, race->data.startingMagicka, race->data.startingStamina};
            const std::array<int, 3> offsets{base->actorData.healthOffset, base->actorData.magickaOffset, base->actorData.staminaOffset};
            const int level = actor->GetLevel();
            const auto settings = ClassSettings();
            const auto values = Classes::Compute(level, skillWeights, attributeWeights, bonus, start, offsets, settings);
            if (log) {
                Log(std::format("ClassStats slot {} class {} level {}: destruction {} health {} magicka {} stamina {}.",
                    slot + 1, ClassName(nullptr, cls), level, values[14], values[18], values[19], values[20]));
            }
            return std::vector<float>(values.begin(), values.end());
        }
        void RestoreOriginalClasses()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data || !classesRecorded.load()) { return; }
            int changed = 0;
            for (int slot = 0; slot < 20; ++slot) {
                auto* base = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp");
                if (base && originalClass[slot] && base->npcClass != originalClass[slot]) {
                    base->npcClass = originalClass[slot];
                    ++changed;
                }
            }
            Log(std::format("Load: original classes put back on {} NPCB bases before reapplying assignments.", changed));
        }
        class ClassRestorationResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            void operator()(RE::BSScript::Variable value) override
            {
                Log("Class/stat sync: " + (value.IsString() ? std::string(value.GetString()) : std::string("invalid response")));
                RequiemPerks::QueueSyncAll("classes restored"); // 0.7.60: after the load-time class reapply
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        };
        void DispatchClassSync(const char* function)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new ClassRestorationResult());
            if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", function, RE::MakeFunctionArguments(), callback)) {
                Log(std::string("Class dispatch failed: ") + function);
            }
        }
        // 0.7.17: DevBench showed `player.advlevel` raises the level without a LevelIncrease event
        // reaching NPCB, so stats also resync when a cell finishes loading. Main thread only.
        // Dispatches only when the player's level differs from the last sync (cheap otherwise).
        std::atomic<int> syncedPlayerLevel{-1};
        void SyncIfPlayerLevelChanged(const char* reason)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!player) { return; }
            const int level = player->GetLevel();
            if (syncedPlayerLevel.exchange(level) == level) { return; }
            Log(std::format("Player level {} ({}): class stat sync dispatched.", level, reason));
            DispatchClassSync("SyncClassStats");
        }
        // DISABLED in 0.7.8. 0.7.7 ran NPA's console command "npa revert" via
        // RE::Script::CompileAndRun from this native; it executed on the Papyrus
        // VM job thread and crashed the game (crash-2026-11-07-15-52-50.log).
        // Kept registered as a no-op so an older compiled script that still
        // calls it gets 0 ("not run") instead of a Papyrus error.
        std::int32_t RevertNPA(RE::StaticFunctionTag*, RE::Actor*)
        {
            Log("RevertNPA is disabled (crash in 0.7.7); use NPA's own Revert.");
            return 0;
        }
        // ---- 0.7.84 (S1): the controller's saved look assignments, as the DLL knows them (LookRestore.h). Read once per
        // load (NPCBMenuBridge.GetLookAssignments); kept current by NoteLookAssignment. Guarded by queueMutex. ----
        LookRestore::Table looks;
        std::array<bool, 20> applying{};   // the controller is changing this NPC's look right now (per-NPC busy)
        std::array<std::chrono::steady_clock::time_point, 20> askedAt{};
        std::chrono::steady_clock::time_point loadedAt{};
        std::uint64_t looksToken = 0;   // the save generation the table belongs to
        bool fetchPending = false;      // GetLookAssignments sent, answer not in yet
        long long Milliseconds(std::chrono::steady_clock::time_point since)
        {
            return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - since).count();
        }
        // Papyrus: NPCBAppearance.NoteLookAssignment(npc, presetKey, race, applying), called by the controller (0.3.53)
        // whenever it writes AppearancePresets / AppearanceRaces / AppearanceRestoring for that NPC.
        void NoteLookAssignment(RE::StaticFunctionTag*, RE::Actor* actor, std::string key, RE::TESRace* race, bool busy)
        {
            const int slot = Slot(actor);
            if (slot < 0) { return; }
            const auto i = static_cast<std::size_t>(slot);
            bool had = false;
            bool has = false;
            {
                std::scoped_lock lock(queueMutex);
                had = looks.Has(slot);
                looks.Note(slot, key, race ? race->GetFormID() : 0, busy); // 1.1.0-test36 (item 166): also "set up" from here on
                has = looks.Has(slot);
                applying[i] = busy;
                // Actor Builder itself just gave this NPC its look (or took its own look away): no load-time re-apply
                // is due for it until the next load.
                if (!busy) { restoredOnLoad[i] = true; }
            }
            if (!busy) {
                Log(std::format("Look assignment slot={}: {}", slot + 1, has ? "Actor Builder's look " + key :
                    had ? std::string("none any more (Actor Builder no longer restores a look)") : std::string("none")));
            }
        }
        // ---- 0.7.95 vampire eyes (docs/PLAN-VAMPIRISM-BUILD.md section 3; user 2026-11-26: the NPC keeps its own head,
        // only the eyes and the mouth come from the race). A vampire race has the race flag "overlay head part list": the
        // game shows the race's own default parts in place of the actor's (that is how a vampire gets vampire eyes, and why
        // a cured player gets the old eyes back). RaceMenu's LoadCharacter puts the preset's own parts on and builds the head
        // from them, so Actor Builder puts the race's eyes (and mouth, when it differs) onto the record itself, and remembers
        // the NPC's own parts so that its face snapshots never carry vampire eyes. In LoreRim and the vanilla test setup the
        // vampire races' mouth is the normal race's mouth (read 2026-11-26), so today only the eyes change. ----
        std::mutex eyesMutex;
        std::array<std::vector<RaceTable::Part>, 20> ownParts{}; // the NPC's own parts Actor Builder swapped out (co-saved)
        std::uint32_t SkyrimRaceID(const RE::TESRace* race)
        {
            const auto* file = race ? race->GetFile(0) : nullptr;
            return file && _stricmp(std::string(file->GetFilename()).c_str(), "Skyrim.esm") == 0 ? race->GetLocalFormID() : 0;
        }
        std::vector<RaceTable::Part> PartsOf(const RE::TESNPC* base)
        {
            std::vector<RaceTable::Part> parts;
            const auto count = base && base->headParts && base->numHeadParts > 0 ? static_cast<int>(base->numHeadParts) : 0;
            for (int i = 0; i < count && i < 64; ++i) {
                if (const auto* p = base->headParts[i]) { parts.push_back({p->GetFormID(), static_cast<int>(p->type.get())}); }
            }
            return parts;
        }
        std::vector<RaceTable::Part> RaceDefaults(const RE::TESRace* race, bool female)
        {
            std::vector<RaceTable::Part> parts;
            const auto* face = race ? race->faceRelatedData[female ? 1 : 0] : nullptr;
            if (face && face->headParts) {
                for (const auto* p : *face->headParts) { if (p) { parts.push_back({p->GetFormID(), static_cast<int>(p->type.get())}); } }
            }
            return parts;
        }
        bool OverlayRace(const RE::TESRace* race) { return race && race->data.flags.all(RE::RACE_DATA::Flag::kOverlayHeadPartList); }
        std::string PartText(std::uint32_t id)
        {
            const auto* part = id ? RE::TESForm::LookupByID<RE::BGSHeadPart>(id) : nullptr;
            const char* editorID = part ? part->formEditorID.c_str() : nullptr;
            return editorID && *editorID ? std::string(editorID) : std::format("{:08X}", id);
        }
        // Main thread. The race's overlay eyes (and mouth) onto an Actor; nothing on a normal race. True = changed.
        // 0.7.96: Khajiit and Argonian vampires only (user 2026-11-26: "The beast races can stay as they are"; their
        // overlay head is the normal beast head). The other vampire races get their eyes through RaceLookKey: this
        // head rebuild showed the vampire race's whole head on them (0.7.95 test, steps 5-7 and 9).
        bool ApplyRaceEyesNow(RE::Actor* actor, const char* why)
        {
            const int slot = Slot(actor);
            auto* base = slot >= 0 ? actor->GetActorBase() : nullptr;
            auto* race = base ? actor->GetRace() : nullptr;
            if (!race || !RaceTable::IsBeast(SkyrimRaceID(race))) { return false; }
            const auto swaps = RaceTable::OverlaySwaps(OverlayRace(race), RaceDefaults(race, base->IsFemale()), PartsOf(base));
            if (swaps.empty()) { return false; }
            std::string text;
            int changed = 0;
            for (const auto& swap : swaps) {
                auto* part = RE::TESForm::LookupByID<RE::BGSHeadPart>(swap.to.id);
                if (!part) { continue; }
                {
                    std::scoped_lock lock(eyesMutex);
                    auto& kept = ownParts[static_cast<std::size_t>(slot)];
                    std::erase_if(kept, [&](const RaceTable::Part& p) { return p.type == swap.to.type; });
                    if (swap.from.id) { kept.push_back(swap.from); }
                }
                base->ChangeHeadPart(part);
                ++changed;
                text += (text.empty() ? "" : ", ") + (swap.from.id ? PartText(swap.from.id) : std::string("none")) + " -> " + PartText(swap.to.id);
            }
            if (!changed) { return false; }
            if (actor->Is3DLoaded()) { actor->DoReset3D(true); } // as Papyrus QueueNiNodeUpdate: the head is built again
            Looks::RefreshOwnLook(actor);
            Log(std::format("Race eyes slot={} ({}): {} gives its own eyes: {}.", slot + 1, why, RaceTable::Label(SkyrimRaceID(race), race->GetFullName() ? race->GetFullName() : ""), text));
            return true;
        }
        bool ApplyRaceEyes(RE::StaticFunctionTag*, RE::Actor* actor) { return ApplyRaceEyesNow(actor, "controller"); }
        // ---- 0.7.97: the look RaceMenu loads, made right for the NPC's current race (0.7.96 test 2026-11-27). ----
        // A preset's head part entries, each looked up (RaceMenu's NPC presets don't store the real head part type).
        struct PresetPart
        {
            std::size_t index = 0;
            RE::BGSHeadPart* part = nullptr;
        };
        std::vector<PresetPart> PartsOfPreset(const std::string& content)
        {
            std::vector<PresetPart> parts;
            auto* data = RE::TESDataHandler::GetSingleton();
            const auto ids = LookRestore::PresetHeadPartIds(content);
            for (std::size_t i = 0; i < ids.size(); ++i) {
                std::string plugin;
                std::uint32_t local = 0;
                auto* part = data && LookRestore::SplitFormIdentifier(ids[i], plugin, local) ? data->LookupForm<RE::BGSHeadPart>(local, plugin) : nullptr;
                parts.push_back({i, part});
            }
            return parts;
        }
        int TypeOf(const RE::BGSHeadPart* part) { return part ? static_cast<int>(part->type.get()) : -1; }
        std::string Identifier(const RE::TESForm* form)
        {
            const auto* file = form ? form->GetFile(0) : nullptr;
            return file ? std::format("{}|{:06X}", file->GetFilename(), form->GetLocalFormID()) : std::string();
        }
        std::string ReadPreset(const std::string& key)
        {
            const auto readOnly = ReadOnlyKey(key);
            if (key.empty() || (!Key(key) && readOnly.empty())) { return {}; }
            std::ifstream stream(PresetPath(readOnly.empty() ? key : readOnly, true), std::ios::binary);
            return std::string(std::istreambuf_iterator<char>(stream), {});
        }
        RE::TESRace* SkyrimRace(std::uint32_t id)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && id ? data->LookupForm<RE::TESRace>(id, "Skyrim.esm") : nullptr;
        }
        RE::BGSHeadPart* RaceDefaultPart(const RE::TESRace* race, bool female, int type)
        {
            for (const auto& p : RaceDefaults(race, female)) {
                if (p.type == type) { return RE::TESForm::LookupByID<RE::BGSHeadPart>(p.id); }
            }
            return nullptr;
        }
        // A vampire race's own head mesh part (on a human, elf or orc vampire race's HEAD list, on no normal race's), e.g.
        // MaleHeadDarkElfVampire: it carries the vampire skin textures, so it never belongs in an Actor's look.
        bool IsVampireHead(const RE::BGSHeadPart* part, bool female)
        {
            if (TypeOf(part) != RaceTable::kFace) { return false; }
            bool vampire = false, normal = false;
            for (const auto& row : RaceTable::rows) {
                if (row.beast) { continue; }
                for (const auto& p : RaceDefaults(SkyrimRace(row.vampire), female)) { vampire = vampire || p.id == part->GetFormID(); }
                for (const auto& p : RaceDefaults(SkyrimRace(row.normal), female)) { normal = normal || p.id == part->GetFormID(); }
            }
            return vampire && !normal;
        }
        // ---- 0.7.101 "Remove the vampire face" (user 2026-11-28, off by default; docs/PLAN-VAMPIRISM-BUILD.md, last plan).
        // A head without a head texture set of its own (the NPC record's FTST) gets the race's default face texture set
        // (DFTM / DFTF); on a vampire race that is the vampire skin, whose maps carry the bat nose and the lip / chin line
        // (hub live check 2026-11-28). With the setting on, the record gets its NORMAL race's default face texture set,
        // read from the winning RACE record (the Dark Elf skin keeps the elf brow ridges; a mod that changes the normal
        // skin wins). Eyes, teeth and abilities stay the vampire's. Put on in RaceLookKeyNow, right before every RaceMenu
        // load that builds the head; never a head rebuild of Actor Builder's own (the 0.7.95 lesson). ----
        struct FaceSetting
        {
            bool on = false;
            bool remembered = false;      // the head texture set the record had when Actor Builder first set one
            std::uint32_t original = 0;   // (FormID, 0 = none); co-saved with the setting
        };
        struct FaceOnRecord
        {
            bool set = false;             // Actor Builder's texture set is on the record now. The record's face data is
            std::uint32_t original = 0;   // not undone by a save load, so this lives as long as the game runs.
        };
        std::mutex faceMutex;
        std::array<FaceSetting, 20> faceSettings{};
        std::array<FaceOnRecord, 20> faceRecords{};
        std::array<int, 20> facePending = [] { std::array<int, 20> a{}; a.fill(-1); return a; }();
        RE::BGSTextureSet* RaceFaceTexture(const RE::TESRace* race, bool female)
        {
            const auto* face = race ? race->faceRelatedData[female ? 1 : 0] : nullptr;
            return face ? face->defaultFaceDetailsTextureSet : nullptr;
        }
        // 0.7.103 (hub 2026-11-28: a Breton vampire kept the vampire face; Skyrim's BretonRace has no male DFTM, in
        // the vanilla test setup and LoreRim alike). The normal race's own skin, from its loaded (winning) record only, so
        // never another race's texture (elf ridges stay) and mod overrides win: 1. its default face texture set
        // (DFTM / DFTF); 2. the texture set of its own face head part (HEAD, type Face: the skin a normal NPC of that
        // race shows without a texture set of its own); 3. the first of its face texture sets (FTSM / FTSF, CharGen's
        // first complexion). nullptr = none: the menu then says the setting is not available for that race.
        RE::BGSTextureSet* NormalFaceTexture(const RE::TESRace* race, bool female, const char** source = nullptr)
        {
            const auto* face = race ? race->faceRelatedData[female ? 1 : 0] : nullptr;
            const auto said = [&](const char* text) { if (source) { *source = text; } };
            said("none");
            if (!face) { return nullptr; }
            if (face->defaultFaceDetailsTextureSet) { said("the race's default face texture set"); return face->defaultFaceDetailsTextureSet; }
            if (face->headParts) {
                for (auto* part : *face->headParts) {
                    if (part && part->type == RE::BGSHeadPart::HeadPartType::kFace && part->textureSet) {
                        said("the texture set of the race's face head part");
                        return part->textureSet;
                    }
                }
            }
            if (face->faceDetailsTextureSets) {
                for (auto* set : *face->faceDetailsTextureSets) {
                    if (set) { said("the race's first face texture set"); return set; }
                }
            }
            return nullptr;
        }
        bool IsRaceFaceTexture(const std::string& identifier)
        {
            for (const auto& row : RaceTable::rows) {
                for (const auto id : {row.normal, row.vampire}) {
                    for (const bool female : {false, true}) {
                        if (_stricmp(Identifier(RaceFaceTexture(SkyrimRace(id), female)).c_str(), identifier.c_str()) == 0) { return true; }
                        if (id == row.normal && _stricmp(Identifier(NormalFaceTexture(SkyrimRace(id), female)).c_str(), identifier.c_str()) == 0) { return true; } // 0.7.103: the fallback too
                    }
                }
            }
            return false;
        }
        std::string TextureText(const RE::TESForm* form) { return form ? Identifier(form) : std::string("none"); }
        // 0.7.116 (0814, 2026-12-03): is `set` one of `race`'s own skins (its default face texture set, its face head
        // part's texture set, or one of its CharGen complexions)? A Nord complexion fits Nord, not Dark Elf.
        bool SkinOfRace(const RE::BGSTextureSet* set, const RE::TESRace* race, bool female)
        {
            const auto* face = set && race ? race->faceRelatedData[female ? 1 : 0] : nullptr;
            if (!face) { return false; }
            if (face->defaultFaceDetailsTextureSet == set) { return true; }
            if (face->headParts) {
                for (auto* part : *face->headParts) {
                    if (part && part->type == RE::BGSHeadPart::HeadPartType::kFace && part->textureSet == set) { return true; }
                }
            }
            if (face->faceDetailsTextureSets) {
                for (auto* s : *face->faceDetailsTextureSets) { if (s == set) { return true; } }
            }
            return false;
        }
        // 0.7.130 (item 84, the vanilla test setup 2026-12-06, user-seen + DevBench): set when VampireFaceNow changes the
        // record's head texture set; read by AfterRaceMenuApply, which then has the whole head built again once.
        // Seen: after a save load the load pass cleared Lilac Three's head texture set (Skyrim.esm 051647, a Breton skin
        // on a High Elf) and RaceMenu's apply followed, yet the face kept the face tint it got when the 3D first loaded
        // (NPCBuilder.esp's own pale face tint, ~CFC8C6) while the body showed the look's High Elf tone (C5C994):
        // mismatched skin. Papyrus QueueNiNodeUpdate on her (= Actor::DoReset3D(true)) fixed the face at once.
        std::array<std::atomic<bool>, 20> skinRebuild{};
        // 1.1.0-test23 (item 136, 2026-12-12, RS Children Overhaul): the same stale tint without any head texture set
        // change: F7 (none of her own) switched live to a child kept her adult make-up and pale face on the darker child.
        // So every RaceMenu apply on a child race, and the first one after it, has the head built again as well.
        std::array<std::atomic<bool>, 20> wasChildLook{};
        // Main thread. The setting onto the NPC's record, or Actor Builder's texture set off it again. No head update: the
        // RaceMenu load that follows builds the head (0.7.130: and AfterRaceMenuApply builds it again if this changed it).
        void VampireFaceNow(RE::Actor* actor, const char* why)
        {
            const int slot = Slot(actor);
            auto* base = slot >= 0 ? actor->GetActorBase() : nullptr;
            if (!base) { return; }
            const auto i = static_cast<std::size_t>(slot);
            const auto raceID = SkyrimRaceID(actor->GetRace());
            bool on = false;
            { std::scoped_lock lock(faceMutex); on = faceSettings[i].on; }
            RE::BGSTextureSet* want = nullptr;
            bool change = false;          // 0.7.116: Actor Builder puts `want` on the record (nullptr = the race's own skin)
            const char* source = "none";
            if (on && RaceTable::FaceOptional(raceID)) {
                want = NormalFaceTexture(SkyrimRace(RaceTable::NormalOf(raceID)), base->IsFemale(), &source);
                change = want != nullptr;
                if (!want) { Log(std::format("Vampire face slot={} ({}): the normal race has no face texture set at all (no default, no face head part texture, no face texture list); the game's vampire face stays.", slot + 1, why)); }
            }
            auto* now = base->headRelatedData ? base->headRelatedData->faceDetails : nullptr;
            std::scoped_lock lock(faceMutex);
            auto& record = faceRecords[i];
            auto& setting = faceSettings[i];
            // 0.7.116 (0814, the vanilla test setup 2026-12-03, user-seen): an Actor's record carries its own HUMAN head
            // texture set (e.g. Skyrim.esm 0D071D SkinHeadMaleNordComplexion_Age40), which no race change replaced. It
            // overrides the race's default skin, so a Dark or High Elf showed no brow ridges and a vampire no vampire face
            // (bat nose, lip line: the vampire races' default skin, KB 2026-11-28). On a human, elf or orc race (normal or
            // vampire) the NPC's own skin now stays only when it is a skin of that race; a vampire race never keeps it
            // (its default IS the vampire face, unless Remove the vampire face is on). Otherwise the record's set is
            // cleared, so the game uses the race's own default skin, as for any NPC without one. Beast races: unchanged.
            // 1.1.0-test16: a child race too: an adult complexion never lies on the child's head (13 of the 20 Actors have one
            // of their own). It is remembered the same way and comes back on an adult race it fits.
            const bool child = ChildCombat::IsScabChildRace(actor->GetRace());
            if (!change && (child || (RaceTable::IsMenuRace(raceID) && !RaceTable::IsBeast(raceID)))) {
                const std::uint32_t ownID = record.set ? record.original : (setting.remembered ? setting.original : (now ? now->GetFormID() : 0u));
                auto* own = ownID ? RE::TESForm::LookupByID<RE::BGSTextureSet>(ownID) : nullptr;
                const bool fits = !own || (!child && !RaceTable::IsVampire(raceID) && SkinOfRace(own, actor->GetRace(), base->IsFemale()));
                if (!fits) { change = true; want = nullptr; source = "the race's own default skin"; }
            }
            if (change) {
                if (!record.set) {
                    record.set = true;
                    record.original = setting.remembered ? setting.original : (now ? now->GetFormID() : 0u);
                }
                setting.remembered = true;    // also after Remove the vampire face was switched off (that clears the setting)
                setting.original = record.original;
                if (now != want) {
                    base->SetFaceTexture(want);
                    skinRebuild[i].store(true);
                    if (want) {
                        Log(std::format("Vampire face slot={} ({}): removed. Head texture set {} (the normal race's: {}), was {}.", slot + 1, why, TextureText(want), source, TextureText(now)));
                    } else {
                        Log(std::format("Race skin slot={} ({}): head texture set cleared (was {}, not a skin of this race), so the game shows the race's own default skin{}.", slot + 1, why, TextureText(now), RaceTable::IsVampire(raceID) ? " (the vampire face)" : child ? " (the child face)" : ""));
                    }
                }
                return;
            }
            if (!record.set) { return; }
            auto* back = record.original ? RE::TESForm::LookupByID<RE::BGSTextureSet>(record.original) : nullptr;
            record = {};
            setting.remembered = false;
            setting.original = 0;
            if (now != back) { base->SetFaceTexture(back); skinRebuild[i].store(true); }
            Log(std::format("Vampire face slot={} ({}): the game's again. Head texture set {} back (the NPC's own skin fits this race).", slot + 1, why, TextureText(back)));
        }
        struct Cleaned
        {
            std::string text;
            std::vector<std::uint32_t> ids; // the parts / texture set put in (for the derived key)
            std::string what;
        };
        // The look as RaceMenu should load it on `race`:
        //   - any race (not beast): a vampire head part -> the normal race's own head part;
        //   - a human, elf or orc vampire race also: the eyes -> the race's eyes, a differing mouth -> the race's mouth
        //     (only when the look has exactly one).
        // 0.7.99 (user 2026-11-27, "vanilla rules" for the vampire face): nothing else. Every part comes from the load
        // order's winning RACE / HDPT records at run time, and Actor Builder never touches .tri files, face textures or face
        // sliders, so whatever the load order does to vampire faces reaches Actors as it reaches every vampire.
        Cleaned CleanLook(const std::string& content, RE::TESRace* race, bool female)
        {
            Cleaned c{content, {}, {}};
            const auto raceID = SkyrimRaceID(race);
            if (!RaceTable::IsMenuRace(raceID) || RaceTable::IsBeast(raceID)) { return c; }
            auto* normal = SkyrimRace(RaceTable::NormalOf(raceID));
            const bool vampire = RaceTable::IsVampire(raceID) && OverlayRace(race);
            const auto parts = PartsOfPreset(content);
            int mouths = 0;
            for (const auto& p : parts) { mouths += TypeOf(p.part) == RaceTable::kMisc ? 1 : 0; }
            const auto put = [&](std::size_t index, RE::BGSHeadPart* to) {
                c.text = LookRestore::WithHeadPartAt(c.text, index, to->GetFormID(), Identifier(to));
                c.ids.push_back(to->GetFormID());
                c.what += (c.what.empty() ? "" : ", ") + PartText(to->GetFormID());
            };
            for (const auto& p : parts) {
                const int type = TypeOf(p.part);
                if (type == RaceTable::kFace && IsVampireHead(p.part, female)) {
                    if (auto* head = RaceDefaultPart(normal, female, RaceTable::kFace)) { put(p.index, head); }
                    continue;
                }
                if (vampire && (type == RaceTable::kEyes || (type == RaceTable::kMisc && mouths == 1))) {
                    auto* to = RaceDefaultPart(race, female, type);
                    if (to && to != p.part) { put(p.index, to); }
                }
            }
            return c;
        }
        // ---- 0.7.115: the overlay race left on a vampire NPC by RaceMenu 0.5 on Skyrim 1.7 (0810 step 16, 2026-12-02). ----
        // SetRace onto a race with an overlay head part list (the vampire races) keeps the earlier race in
        // TESNPC::originalRace (+0x1E8). The game's TESNPC::HasOverlays (1.7.104 SkyrimSE+3C8C00, read statically) is "not
        // the player, originalRace set and not the record's race"; then the head is built from the race's overlay parts.
        // RaceMenu AE 0.4.20 (1.6.1170) clears originalRace in its ApplyPreset; RaceMenu AE 0.5.0.0-beta on 1.7.104 left it
        // set: the live keep-face swap lost the hair and the face (fingerprint 4 own + 6 overlay parts, 1.6.1170: 7 + 0).
        // On Skyrim 1.7+ only (1.6.1170 unchanged), Actor Builder clears it as RaceMenu 0.4 did: right before RaceMenu's load
        // (RaceLookKey) and, if it is set again, right after (MarkOwnLook), then puts on any part of the loaded look that
        // is missing and has the head built again.
        bool OverlayFixOn()
        {
            static const bool on = REL::Module::get().version() >= REL::Version(1, 7, 0, 0);
            return on;
        }
        std::mutex overlayMutex;
        std::array<std::string, 20> lastLoadKey{}; // the preset RaceLookKey handed out last (read by AfterRaceMenuApply)
        bool HasOverlayRace(const RE::TESNPC* base) { return base && base->originalRace && base->originalRace != base->race; }
        std::string FormText(const RE::TESForm* form)
        {
            const char* editorID = form ? form->GetFormEditorID() : nullptr;
            return editorID && *editorID ? std::string(editorID) : (form ? std::format("{:08X}", form->GetFormID()) : std::string("none"));
        }
        std::string PartsText(const std::vector<RE::BGSHeadPart*>& parts)
        {
            std::string text;
            for (auto* part : parts) { text += (text.empty() ? "" : ", ") + PartText(part ? part->GetFormID() : 0); }
            return text.empty() ? std::string("none") : text;
        }
        std::vector<RE::BGSHeadPart*> OwnParts(const RE::TESNPC* base)
        {
            std::vector<RE::BGSHeadPart*> parts;
            const int count = base && base->headParts && base->numHeadParts > 0 ? static_cast<int>(base->numHeadParts) : 0;
            for (int i = 0; i < count; ++i) { if (base->headParts[i]) { parts.push_back(base->headParts[i]); } }
            return parts;
        }
        // Any thread RaceMenu's own apply runs on (Papyrus). True = it was set and is now cleared.
        bool ClearOverlayRace(RE::Actor* actor, int slot, const char* when)
        {
            auto* base = OverlayFixOn() && actor ? actor->GetActorBase() : nullptr;
            if (!HasOverlayRace(base)) { return false; }
            auto* was = base->originalRace;
            base->originalRace = nullptr;
            Log(std::format("Overlay race slot={} ({}): cleared {} (kept by the game for {}'s overlay head), as RaceMenu 0.4 does on 1.6.1170.",
                slot + 1, when, FormText(was), FormText(base->race)));
            return true;
        }
        void LogFingerprint(int slot, const char* when);
        // 1.1.0-test19 (item 133): main thread. A child that an older save gave the game's own child hair records gets Actor
        // Builder's copies on its record (LookRestore::OwnChildHair), in place, so the save keeps them too. Its child starter
        // names the copies as well, so RaceMenu's apply right after this builds the head with them. True = something changed.
        bool SwapChildHair(int slot, RE::Actor* actor)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* base = actor && ChildCombat::IsScabChildRace(actor->GetRace()) ? actor->GetActorBase() : nullptr;
            // 1.1.0-test22: with a child mod's head the mod's hair belongs on it, also under the game's own hair records.
            if (const auto* look = base ? ChildLook::Of(actor->GetRace(), base->IsFemale()) : nullptr; look && !look->parts.empty()) { return false; }
            const int count = data && base && base->headParts && base->numHeadParts > 0 ? static_cast<int>(base->numHeadParts) : 0;
            std::string text;
            for (int i = 0; i < count; ++i) {
                auto* part = base->headParts[i];
                const auto* file = part ? part->GetFile(0) : nullptr;
                if (!file || std::string_view(file->GetFilename()) != "Skyrim.esm") { continue; }
                const auto own = LookRestore::OwnChildHair(part->GetLocalFormID());
                auto* copy = own ? data->LookupForm<RE::BGSHeadPart>(own, "NPCBuilder.esp") : nullptr; // none in an older NPCBuilder.esp
                if (!copy) { continue; }
                base->headParts[i] = copy;
                text += (text.empty() ? "" : ", ") + PartText(part->GetFormID()) + " -> " + PartText(copy->GetFormID());
            }
            if (text.empty()) { return false; }
            base->AddChange(RE::TESNPC::ChangeFlags::kFace);
            Log(std::format("Child hair slot={}: the game's child hair swapped for Actor Builder's own copy: {}.", slot + 1, text));
            return true;
        }
        // Main thread, ~0.3 s after RaceMenu's apply: the head built again from the record (Papyrus QueueNiNodeUpdate),
        // then the look logged ~1.5 s later for the test.
        // 1.1.0-test23: 1.5 s later, a face still drawn with NPCBuilder.esp's own tint gets up to two more tries.
        void RebuildHeadLater(int slot, const char* topic = "Overlay race", int triesLeft = 2)
        {
            const auto token = Startup::generation.load(); // 1.1.0: never acts in a save loaded meanwhile
            std::thread([slot, topic, token, triesLeft] {
                std::this_thread::sleep_for(std::chrono::milliseconds(300));
                auto* tasks = SKSE::GetTaskInterface();
                if (!tasks) { return; }
                tasks->AddTask([slot, topic, token, triesLeft] {
                    if (token != Startup::generation.load()) { return; }
                    auto* data = RE::TESDataHandler::GetSingleton();
                    auto* actor = data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
                    if (Slot(actor) != slot || !actor->Is3DLoaded()) { return; }
                    ClearOverlayRace(actor, slot, "before the head rebuild");
                    actor->DoReset3D(true);
                    Log(std::format("{} slot={}: head built again from the record.", topic, slot + 1));
                    std::thread([slot, topic, token, triesLeft] {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
                        if (auto* later = SKSE::GetTaskInterface()) {
                            later->AddTask([slot, topic, token, triesLeft] {
                                if (token != Startup::generation.load()) { return; }
                                LogFingerprint(slot, "1.5 s after the head rebuild");
                                auto* forms = RE::TESDataHandler::GetSingleton();
                                auto* shown = forms ? forms->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
                                if (Slot(shown) != slot || !shown->Is3DLoaded() || !Looks::ShowsPluginTint(shown)) { return; }
                                Log(std::format("{} slot={}: the face still shows NPCBuilder.esp's own tint; {}.", topic, slot + 1,
                                    triesLeft > 0 ? "the head is built once more" : "no more tries"));
                                if (triesLeft > 0) { RebuildHeadLater(slot, topic, triesLeft - 1); }
                            });
                        }
                    }).detach();
                });
            }).detach();
        }
        // The preset RaceMenu should load for this look on the NPC's CURRENT race: the look itself when nothing needs
        // changing, else an immutable copy made once (DerivedKey: the same name for the same look and changes, so every
        // later load finds it). Actor Builder's saved assignment always stays the NPC's own look. Khajiit and Argonian (and
        // their vampire races): the look itself (user 2026-11-26: "The beast races can stay as they are").
        std::string RaceLookKeyFor(RE::Actor* actor, const std::string& key);
        std::string RaceLookKeyNow(RE::Actor* actor, const std::string& key)
        {
            const int slot = Slot(actor);
            if (slot >= 0) { ClearOverlayRace(actor, slot, "before RaceMenu's load"); } // 0.7.115, Skyrim 1.7+ only
            auto result = RaceLookKeyFor(actor, key);
            if (slot >= 0) {
                std::scoped_lock lock(overlayMutex);
                lastLoadKey[static_cast<std::size_t>(slot)] = result;
            }
            return result;
        }
        // 1.1.0-test22 (item 136): a child starter on a child race that took over a child mod's look (RS Children Overhaul):
        // the same starter with the mod's head parts and skin colour, made once like every race look. The saved
        // assignment stays the shipped starter, so without the mod the game's own child face is back at the next load.
        std::string ChildModLookKey(int slot, RE::TESRace* race, bool female, const std::string& starter)
        {
            const auto* look = ChildLook::Of(race, female);
            if (!look || (look->parts.empty() && !look->hasSkin)) { return starter; }
            const auto content = ReadPreset(starter);
            std::vector<ChildLook::Part> parts = look->parts;
            if (parts.empty()) { // a skin or body mod: the starter's own parts
                for (const auto& p : PartsOfPreset(content)) { if (p.part) { parts.push_back({p.part->GetFormID(), Identifier(p.part), TypeOf(p.part)}); } }
            }
            std::uint32_t argb = look->rgb;
            if (!look->hasSkin) { LookRestore::LegacySkinTone(content, argb); }
            const auto rgb = argb & 0xFFFFFFu;
            auto text = ChildLook::StarterWith(content, parts, rgb);
            // 1.1.0-test24: the child mod's child shape; its head part alone is an adult-looking head (test23, F9).
            const auto shaped = look->sculpt.empty() ? std::string() : ChildShape::WithSculpt(text, look->sculpt);
            if (!shaped.empty()) { text = shaped; }
            if (text.empty()) {
                Log(std::format("Child mod look slot={}: {} could not be made into one; the game's own child face is used.", slot + 1, starter));
                return starter;
            }
            // The name comes from the parts' own plugin names (a FormID changes with the load order) and the colour.
            std::string source = starter + "#child24";
            for (const auto& p : parts) { source += "#" + p.identifier; }
            if (!shaped.empty()) { source += "#" + look->sculpt; } // another version of the child mod: another shape, another file
            const auto derived = LookRestore::DerivedKey(source, {rgb});
            if (HasPreset(nullptr, derived)) {
                Log(std::format("Child mod look slot={}: {} -> {} (made earlier).", slot + 1, starter, derived));
                return derived;
            }
            const auto jslot = PresetPath(derived, true);
            const auto tint = std::filesystem::path("Data/Textures/CharGen/Exported") / (derived + ".dds");
            try {
                std::filesystem::create_directories(jslot.parent_path());
                std::filesystem::create_directories(tint.parent_path());
                for (const auto& [path, bytes] : {std::pair{tint, ChildLook::FlatTint(rgb)}, std::pair{jslot, text}}) {
                    std::ofstream out(path, std::ios::binary | std::ios::trunc);
                    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
                    out.close();
                    if (!out) { Log("Child mod look " + derived + " could not be written; the game's own child face is used."); return starter; }
                }
            } catch (const std::exception& e) {
                Log(std::format("Child mod look slot={}: could not be made ({}); the game's own child face is used.", slot + 1, e.what()));
                return starter;
            }
            if (!HasPreset(nullptr, derived)) { return starter; }
            Log(std::format("Child mod look slot={}: {} -> {} with skin {:06X} and {}.", slot + 1, starter, derived, rgb, shaped.empty() ? "no child shape" : "the child mod's child shape"));
            return derived;
        }
        std::string RaceLookKeyFor(RE::Actor* actor, const std::string& key)
        {
            const int slot = Slot(actor);
            auto* base = slot >= 0 ? actor->GetActorBase() : nullptr;
            auto* race = base ? actor->GetRace() : nullptr;
            const auto raceID = SkyrimRaceID(race);
            if (base) { VampireFaceNow(actor, "look load"); } // 0.7.101: before RaceMenu builds the head
            if (const auto child = LookRestore::ChildStarter(key); base && !child.empty() && ChildCombat::IsScabChildRace(race)) {
                return ChildModLookKey(slot, race, base->IsFemale(), child);
            }
            if (!race || key.empty() || !RaceTable::IsMenuRace(raceID) || RaceTable::IsBeast(raceID)) { return key; }
            const bool vampire = RaceTable::IsVampire(raceID);
            const auto readOnly = ReadOnlyKey(key);
            const auto source = readOnly.empty() ? key : readOnly;
            const auto content = ReadPreset(key);
            if (content.find("\"headParts\"") == std::string::npos) {
                if (vampire) { Log(std::format("Race look slot={}: {} could not be read; RaceMenu loads it as it is.", slot + 1, key)); }
                return key;
            }
            const auto c = CleanLook(content, race, base->IsFemale());
            if (c.text == content) {
                if (vampire) { Log(std::format("Race look slot={}: {} needs no change on this race.", slot + 1, source)); }
                return key;
            }
            const auto derived = LookRestore::DerivedKey(source + "#0.7.99", c.ids);
            const auto jslot = PresetPath(derived, true);
            const auto tint = std::filesystem::path("Data/Textures/CharGen/Exported") / (derived + ".dds");
            const auto label = RaceTable::Label(raceID, race->GetFullName() ? race->GetFullName() : "");
            std::error_code error;
            if (std::filesystem::is_regular_file(jslot, error) && std::filesystem::is_regular_file(tint, error)) {
                Log(std::format("Race look slot={}: {} on {} -> {} (made earlier).", slot + 1, source, label, derived));
                return derived;
            }
            try {
                std::filesystem::create_directories(jslot.parent_path());
                std::filesystem::create_directories(tint.parent_path());
                if (!std::filesystem::is_regular_file(tint, error)) {
                    std::filesystem::copy_file(std::filesystem::path("Data/Textures/CharGen/Exported") / (source + ".dds"), tint, std::filesystem::copy_options::skip_existing);
                }
                if (!std::filesystem::is_regular_file(jslot, error)) {
                    std::ofstream out(jslot, std::ios::binary);
                    out.write(c.text.data(), static_cast<std::streamsize>(c.text.size()));
                    if (!out) { Log("Race look " + derived + " could not be written; RaceMenu loads " + source + " as it is."); return key; }
                }
            } catch (const std::exception& e) {
                Log(std::format("Race look slot={}: could not be made ({}); RaceMenu loads {} as it is.", slot + 1, e.what(), source));
                return key;
            }
            if (!HasPreset(nullptr, derived)) { return key; }
            Log(std::format("Race look slot={}: {} on {} with {} -> {}.", slot + 1, source, label, c.what, derived));
            return derived;
        }
        std::string RaceLookKey(RE::StaticFunctionTag*, std::string key, RE::Actor* actor) { return RaceLookKeyNow(actor, key); }
        // A face snapshot (StagePreset) is the NPC's OWN look: a vampire head part becomes the normal race's head; on a
        // human, elf or orc vampire race the race's eyes / mouth become those of the NPC's assigned look again.
        std::string OwnPartsOnSnapshot(RE::Actor* actor, const std::string& content)
        {
            const int slot = Slot(actor);
            auto* base = slot >= 0 ? actor->GetActorBase() : nullptr;
            auto* race = base ? actor->GetRace() : nullptr;
            const auto raceID = SkyrimRaceID(race);
            if (!race || !RaceTable::IsMenuRace(raceID) || RaceTable::IsBeast(raceID)) { return content; }
            const bool female = base->IsFemale();
            const bool vampire = RaceTable::IsVampire(raceID) && OverlayRace(race);
            auto* normal = SkyrimRace(RaceTable::NormalOf(raceID));
            std::string assigned;
            { std::scoped_lock lock(queueMutex); assigned = looks.presets[static_cast<std::size_t>(slot)]; }
            const auto own = vampire ? PartsOfPreset(ReadPreset(assigned)) : std::vector<PresetPart>{};
            const auto ownOf = [&](int type) -> RE::BGSHeadPart* {
                for (const auto& p : own) { if (TypeOf(p.part) == type && !IsVampireHead(p.part, female)) { return p.part; } }
                return nullptr;
            };
            std::string text = content, what;
            for (const auto& p : PartsOfPreset(content)) {
                const int type = TypeOf(p.part);
                RE::BGSHeadPart* to = nullptr;
                if (type == RaceTable::kFace && IsVampireHead(p.part, female)) {
                    to = RaceDefaultPart(normal, female, RaceTable::kFace);
                } else if (vampire && (type == RaceTable::kEyes || type == RaceTable::kMisc) && p.part == RaceDefaultPart(race, female, type)) {
                    to = ownOf(type);
                }
                if (!to || to == p.part) { continue; }
                text = LookRestore::WithHeadPartAt(text, p.index, to->GetFormID(), Identifier(to));
                what += (what.empty() ? "" : ", ") + PartText(to->GetFormID());
            }
            // 0.7.101: with Remove the vampire face on, the record holds a race's default face texture set; a face
            // snapshot never carries it (so a kept face never takes "removed" to another race or NPC).
            bool faceOn = false;
            { std::scoped_lock lock(faceMutex); faceOn = faceSettings[static_cast<std::size_t>(slot)].on; }
            const auto texture = faceOn ? LookRestore::HeadTextureOf(text) : std::string();
            if (!texture.empty() && IsRaceFaceTexture(texture)) {
                text = LookRestore::WithHeadTexture(text, "");
                what += (what.empty() ? "" : ", ") + std::string("no race head texture (Remove the vampire face)");
            }
            if (!what.empty()) { Log(std::format("Snapshot slot={} keeps the NPC's own look: {}.", slot + 1, what)); }
            return text;
        }
        // 0.7.100 (FEATURE-ROADMAP "Keep current face loses hair colour", first seen 2026-11-08; 0.7.99 test step 6): RaceMenu's
        // LoadCharacter colours the hair from the look's hairColor but never changes the NPC record's hair colour, and
        // SaveCharacterPreset writes the RECORD's. So after a starter face (A: dark Dark Elf hair shown, its old Nord colour
        // still on the record) Keep current face saved, and showed, the old colour. A snapshot now takes the hair colour of
        // the look Actor Builder gave the NPC, which is the one on screen; no look of Actor Builder's, or another tool's look:
        // the record's, as before.
        std::string ShownHairColorOnSnapshot(RE::Actor* actor, const std::string& content)
        {
            const int slot = Slot(actor);
            if (slot < 0 || Looks::LookKeptByOtherTool(nullptr, actor)) { return content; }
            std::string assigned;
            { std::scoped_lock lock(queueMutex); assigned = looks.presets[static_cast<std::size_t>(slot)]; }
            std::uint32_t shown = 0, captured = 0;
            if (!LookRestore::HairColorOf(ReadPreset(assigned), shown)) { return content; }
            // 0.7.117: a record without a hair colour gives a snapshot without "hairColor" (NPC 20 went brown -> black).
            if (!LookRestore::HairColorOf(content, captured)) {
                Log(std::format("Snapshot slot={} keeps the hair colour on screen #{:06X} (the record had none; look {}).", slot + 1, shown, assigned));
                return LookRestore::WithHairColorAdded(content, shown);
            }
            if (shown == captured) { return content; }
            Log(std::format("Snapshot slot={} keeps the hair colour on screen #{:06X} (the record had #{:06X}; look {}).", slot + 1, shown, captured, assigned));
            return LookRestore::WithHairColor(content, shown);
        }
        // Main thread. Before Actor Builder saves a face snapshot (or loads another look): the NPC's own parts back onto its
        // record (0.7.95 swaps remembered in the co-save). Since 0.7.97 a snapshot is also cleaned by OwnPartsOnSnapshot.
        // Nothing remembered: only when the NPC wears its race's overlay eyes now, the eyes of the look Actor Builder last
        // gave it, else its normal race's default eyes. No head update: a snapshot or RaceMenu apply follows.
        bool ShowOwnEyes(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            const int slot = Slot(actor);
            auto* base = slot >= 0 ? actor->GetActorBase() : nullptr;
            if (!base) { return false; }
            std::vector<RaceTable::Part> kept;
            {
                std::scoped_lock lock(eyesMutex);
                kept.swap(ownParts[static_cast<std::size_t>(slot)]);
            }
            std::vector<RE::BGSHeadPart*> put;
            for (const auto& p : kept) { if (auto* part = RE::TESForm::LookupByID<RE::BGSHeadPart>(p.id)) { put.push_back(part); } }
            const char* source = "remembered";
            if (put.empty()) {
                auto* race = actor->GetRace();
                auto* eyes = base->GetHeadPartByType(RE::BGSHeadPart::HeadPartType::kEyes);
                if (!eyes || !OverlayRace(race) || eyes != RaceDefaultPart(race, base->IsFemale(), RaceTable::kEyes)) { return false; }
                std::string preset;
                { std::scoped_lock lock(queueMutex); preset = looks.presets[static_cast<std::size_t>(slot)]; }
                for (const auto& p : PartsOfPreset(ReadPreset(preset))) {
                    if (TypeOf(p.part) == RaceTable::kEyes && p.part != eyes) { put.push_back(p.part); source = "the look Actor Builder gave it"; break; }
                }
                if (put.empty()) {
                    if (auto* normalEyes = RaceDefaultPart(SkyrimRace(RaceTable::NormalOf(SkyrimRaceID(race))), base->IsFemale(), RaceTable::kEyes)) {
                        put.push_back(normalEyes);
                        source = "its normal race's default";
                    }
                }
            }
            if (put.empty()) { return false; }
            std::string text;
            for (auto* part : put) {
                base->ChangeHeadPart(part);
                text += (text.empty() ? "" : ", ") + PartText(part->GetFormID());
            }
            Log(std::format("Race eyes slot={}: its own parts back on its record ({}): {}.", slot + 1, source, text));
            return true;
        }
        bool Register(RE::BSScript::IVirtualMachine* vm)
        {
            if (!vm) { return false; }
            vm->RegisterFunction("ApplyRaceEyes", "NPCBAppearance", ApplyRaceEyes); // 0.7.95
            vm->RegisterFunction("ShowOwnEyes", "NPCBAppearance", ShowOwnEyes);     // 0.7.95
            vm->RegisterFunction("RaceLookKey", "NPCBAppearance", RaceLookKey);     // 0.7.96 (fix B)
            vm->RegisterFunction("NoteLookAssignment", "NPCBAppearance", NoteLookAssignment); // 0.7.84
            vm->RegisterFunction("NewPresetKey", "NPCBAppearance", NewPresetKey);
            vm->RegisterFunction("StagePreset", "NPCBAppearance", StagePreset);
            vm->RegisterFunction("HasPreset", "NPCBAppearance", HasPreset);
            vm->RegisterFunction("HasFace", "NPCBAppearance", HasFace);
            vm->RegisterFunction("MarkOwnLook", "NPCBAppearance", Looks::MarkOwnLook); // 0.7.81
            vm->RegisterFunction("LookKeptByOtherTool", "NPCBAppearance", Looks::LookKeptByOtherTool);
            vm->RegisterFunction("ShowsPluginFace", "NPCBAppearance", Looks::ShowsPluginFace); // 0.7.92 (S2, W1)
            vm->RegisterFunction("RevertNPA", "NPCBAppearance", RevertNPA);
            vm->RegisterFunction("RestoreSkinTone", "NPCBAppearance", RestoreSkinTone);
            vm->RegisterFunction("ResolveVoice", "NPCBAppearance", ResolveVoice);
            vm->RegisterFunction("OriginalVoice", "NPCBAppearance", OriginalVoice);
            vm->RegisterFunction("VoiceName", "NPCBAppearance", VoiceName);
            vm->RegisterFunction("IsChildVoice", "NPCBAppearance", IsChildVoiceNative);           // 1.1.0-test19
            vm->RegisterFunction("ChildBodyDrawn", "NPCBAppearance", ChildClothesTokens::ChildBodyDrawn); // 1.2.1-test3
            vm->RegisterFunction("ChildVoiceRefusal", "NPCBAppearance", ChildVoiceRefusalNative); // 1.1.0-test19
            vm->RegisterFunction("ResolveCombatStyle", "NPCBAppearance", ResolveCombatStyle);
            vm->RegisterFunction("OriginalCombatStyle", "NPCBAppearance", OriginalCombatStyle);
            vm->RegisterFunction("CombatStyleName", "NPCBAppearance", CombatStyleName);
            vm->RegisterFunction("ResolveClass", "NPCBAppearance", ResolveClass);
            vm->RegisterFunction("OriginalClass", "NPCBAppearance", OriginalClass);
            vm->RegisterFunction("ClassName", "NPCBAppearance", ClassName);
            vm->RegisterFunction("ClassStats", "NPCBAppearance", ClassStats);
            return true;
        }
        class RestorationResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            RestorationResult(int slot, std::uint64_t token, bool force) : slot_(slot), token_(token), force_(force) {}
            void operator()(RE::BSScript::Variable value) override
            {
                const auto message = value.IsString() ? std::string(value.GetString()) : "Invalid restoration response";
                if (token_ != Startup::generation.load()) { return; }
                {
                    std::scoped_lock lock(queueMutex);
                    queued[slot_] = false;
                    if (force_ && (message == "Appearance restoration applied." ||
                        message == "No appearance assignment for slot." ||
                        message == "No NPCB appearance snapshots in this save." ||
                        message == "Race differs from assignment. External changes respected." ||
                        message == "Look changed by another tool after Actor Builder's. Actor Builder keeps that look." ||
                        message == "Not Actor Builder's new starting face: another tool's look is kept.")) {
                        restoredOnLoad[slot_] = true;
                    }
                }
                Log(std::format("Restoration result slot={} loadPass={}: {}", slot_ + 1, force_, message));
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            int slot_;
            std::uint64_t token_;
            bool force_;
        };
        // Fallback only (an older controller without GetLookAssignments): the 0.7.81 Papyrus restore chain.
        void PapyrusRestore(int slot, std::uint64_t token, bool force)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new RestorationResult(slot, token, force));
            auto index = slot;
            if (vm && vm->DispatchStaticCall("NPCBMenuBridge", force ? "RestoreAppearanceOnLoad" : "RestoreAppearance",
                RE::MakeFunctionArguments(std::move(index)), callback)) {
                Log(std::format("Restoration inspection dispatched slot={} loadPass={} (Papyrus fallback)", slot + 1, force));
            } else {
                std::scoped_lock lock(queueMutex);
                queued[slot] = false;
                Log(std::format("Restoration dispatch failed slot={}", slot + 1));
            }
        }
        // 0.7.92 (S2): one line per Actor after its load pass: a short face fingerprint, so the faces of a save
        // before and after an upgrade can be compared.
        void LogFingerprint(int slot, const char* when)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* actor = data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
            if (Slot(actor) != slot) { return; }
            Log(std::format("Look fingerprint slot={} {}: {}", slot + 1, when, Looks::FaceSummary(actor)));
        }
        void Finish(int slot, LookRestore::Outcome outcome, bool force, bool log)
        {
            {
                std::scoped_lock lock(queueMutex);
                queued[slot] = false;
                if (force && LookRestore::Settles(outcome)) { restoredOnLoad[slot] = true; }
            }
            if (log) { Log(std::format("Restoration result slot={} loadPass={}: {}", slot + 1, force, LookRestore::Message(outcome))); }
            if (force && outcome != LookRestore::Outcome::NotReady) { LogFingerprint(slot, "after the load pass"); }
        }
        void DispatchLoadCharacter(int slot, std::uint64_t token, bool force, int attempt);
        // 1.0.1-test11 (item 117): in furniture, on the way into or out of it, or knocked down / ragdolled.
        bool NotStanding(RE::Actor* actor)
        {
            if (!actor) { return false; }
            if (actor->GetOccupiedFurniture()) { return true; }
            const auto* state = actor->AsActorState();
            return state && (state->GetSitSleepState() != RE::SIT_SLEEP_STATE::kNormal || state->GetKnockState() != RE::KNOCK_STATE_ENUM::kNormal);
        }
        // 1.0.1-test11 (item 117): 0.6 s after RaceMenu's apply (its 3D rebuild), an Actor that went into furniture
        // meanwhile gets up, and outside combat its animation is put back to the standing default (IdleForceDefaultState,
        // the vanilla event that clears a stuck pose); then its AI picks its package again.
        void SettleAfterLook(int slot)
        {
            const auto token = Startup::generation.load(); // 1.1.0: never acts in a save loaded meanwhile
            std::thread([slot, token] {
                std::this_thread::sleep_for(std::chrono::milliseconds(600));
                auto* tasks = SKSE::GetTaskInterface();
                if (!tasks) { return; }
                tasks->AddTask([slot, token] {
                    if (token != Startup::generation.load()) { return; }
                    auto* data = RE::TESDataHandler::GetSingleton();
                    auto* actor = data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
                    if (Slot(actor) != slot || !actor->Is3DLoaded() || actor->IsDead()) { return; }
                    const bool seated = NotStanding(actor);
                    if (actor->GetOccupiedFurniture()) { actor->StopInteractingQuick(false); }
                    const bool fight = actor->IsInCombat();
                    if (!fight) { actor->NotifyAnimationGraph("IdleForceDefaultState"); }
                    actor->EvaluatePackage(false, false);
                    Log(std::format("Restore slot={}: settled after the look ({}{}).", slot + 1,
                        seated ? "was not standing, got up" : "standing", fight ? "; in combat, pose left alone" : "; pose reset to standing"));
                });
            }).detach();
        }
        // CharGen.LoadCharacter's answer (Bool). Runs on the Papyrus thread: the checks go back to the main thread.
        class LoadCharacterResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            LoadCharacterResult(int slot, std::uint64_t token, bool force, int attempt) : slot_(slot), token_(token), force_(force), attempt_(attempt) {}
            void operator()(RE::BSScript::Variable value) override
            {
                const bool applied = value.IsBool() && value.GetBool();
                const auto slot = slot_;
                const auto token = token_;
                const auto force = force_;
                const auto attempt = attempt_;
                auto* tasks = SKSE::GetTaskInterface();
                if (!tasks) { std::scoped_lock lock(queueMutex); queued[slot] = false; return; }
                tasks->AddTask([slot, token, force, attempt, applied] {
                    if (!loaded.load() || token != Startup::generation.load()) { std::scoped_lock lock(queueMutex); queued[slot] = false; return; }
                    auto* data = RE::TESDataHandler::GetSingleton();
                    auto* actor = data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
                    const bool face = Slot(actor) == slot && HasFace(nullptr, actor);
                    // The old controller always called LoadCharacter twice; now a second call only when the first one
                    // did not leave a face (or RaceMenu said it did not apply).
                    if ((!applied || !face) && attempt == 1 && Slot(actor) == slot && actor->Is3DLoaded()) {
                        Log(std::format("Restore slot={}: RaceMenu apply left {} (applied={}); one more try.", slot + 1, face ? "a face" : "no face", applied));
                        DispatchLoadCharacter(slot, token, force, 2);
                        return;
                    }
                    long long asked = 0, sinceLoad = 0;
                    {
                        std::scoped_lock lock(queueMutex);
                        queued[slot] = false;
                        asked = Milliseconds(askedAt[static_cast<std::size_t>(slot)]);
                        sinceLoad = Milliseconds(loadedAt);
                        if (applied && face && force) { restoredOnLoad[slot] = true; }
                    }
                    if (!applied || !face) {
                        Log(std::format("Restoration result slot={} loadPass={}: Appearance restoration failed. Snapshot retained; no reset. (applied={}, face={})",
                            slot + 1, force, applied, face));
                        if (force) { LogFingerprint(slot, "after the load pass"); }
                        return;
                    }
                    Looks::MarkOwnLook(nullptr, actor);
                    ApplyRaceEyesNow(actor, "load restore"); // 0.7.95: a vampire race's own eyes, after RaceMenu's apply
                    Log(std::format("Restoration result slot={} loadPass={}: Appearance restoration applied. [{} RaceMenu call(s), {} ms after it was asked, {} ms after the save loaded]",
                        slot + 1, force, attempt, asked, sinceLoad));
                    if (force) { LogFingerprint(slot, "after the load pass"); }
                    SettleAfterLook(slot); // 1.0.1-test11 (item 117)
                });
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            int slot_;
            std::uint64_t token_;
            bool force_;
            int attempt_;
        };
        // Main thread. One CharGen.LoadCharacter(npc, race, presetKey) call, straight to RaceMenu's Papyrus function.
        void DispatchLoadCharacter(int slot, std::uint64_t token, bool force, int attempt)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* actor = data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
            std::string key;
            std::uint32_t raceID = 0;
            {
                std::scoped_lock lock(queueMutex);
                key = looks.presets[static_cast<std::size_t>(slot)];
                raceID = looks.races[static_cast<std::size_t>(slot)];
            }
            auto* race = raceID ? RE::TESForm::LookupByID<RE::TESRace>(raceID) : nullptr;
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            if (Slot(actor) != slot || !race || key.empty()) { Finish(slot, LookRestore::Outcome::NoAssignment, force, true); return; }
            key = RaceLookKeyNow(actor, key); // 0.7.96 (fix B): a vampire race's eyes come with the preset
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new LoadCharacterResult(slot, token, force, attempt));
            if (!vm || !vm->DispatchStaticCall("CharGen", "LoadCharacter", RE::MakeFunctionArguments(std::move(actor), std::move(race), RE::BSFixedString(key)), callback)) {
                Log(std::format("Restore slot={}: CharGen.LoadCharacter could not be sent (RaceMenu missing?); trying the Papyrus restore instead.", slot + 1));
                PapyrusRestore(slot, token, force);
            }
        }
        // 1.1.0-test32 (item 158 b): is the Actor in the place the player is in? Behind a door the game keeps the Actor's 3D for a
        // while, but RaceMenu's apply does not reach its face there (AI run 2: three repairs "applied", the face stayed black).
        bool WithPlayer(RE::Actor* actor)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* here = player ? player->GetParentCell() : nullptr;
            auto* cell = actor ? actor->GetParentCell() : nullptr;
            if (!here || !cell || !cell->IsAttached()) { return false; }
            return here->IsInteriorCell() ? cell == here : !cell->IsInteriorCell();
        }
        void Restore(int slot)
        {
            const auto token = Startup::generation.load();
            {
                std::scoped_lock lock(queueMutex);
                if (queued[slot]) { return; }
                queued[slot] = true;
                askedAt[static_cast<std::size_t>(slot)] = std::chrono::steady_clock::now();
            }
            auto* tasks = SKSE::GetTaskInterface();
            if (!tasks) {
                std::scoped_lock lock(queueMutex);
                queued[slot] = false;
                return;
            }
            tasks->AddTask([slot, token] {
                if (!loaded.load() || token != Startup::generation.load()) { std::scoped_lock lock(queueMutex); queued[slot] = false; return; }
                auto* data = RE::TESDataHandler::GetSingleton();
                auto* actor = data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
                bool force = false, known = false;
                LookRestore::Inputs in;
                std::string key;
                std::uint32_t raceID = 0;
                {
                    std::scoped_lock lock(queueMutex);
                    force = !restoredOnLoad[slot];
                    known = looks.valid && looksToken == token;
                    in.ready = looks.ready;
                    in.hasAssignment = looks.Has(slot);
                    in.applying = applying[static_cast<std::size_t>(slot)];
                    in.externalHeads = looks.external;
                    key = looks.presets[static_cast<std::size_t>(slot)];
                    raceID = looks.races[static_cast<std::size_t>(slot)];
                }
                if (Slot(actor) != slot || !actor->Is3DLoaded() || actor->IsDead() || actor->IsDisabled()) {
                    std::scoped_lock lock(queueMutex);
                    queued[slot] = false; // tried again when its 3D loads (silent, as before)
                    return;
                }
                if (!known) {
                    bool waiting = false;
                    {
                        std::scoped_lock lock(queueMutex);
                        // The assignments' answer restores every NPC; if it has not come within 5 s (scripts that do not
                        // match this DLL), the Papyrus restore is used instead of waiting for ever.
                        waiting = fetchPending && Milliseconds(loadedAt) < 5000;
                        if (waiting) { queued[slot] = false; }
                    }
                    if (waiting) { return; }
                    PapyrusRestore(slot, token, force);
                    return;
                }
                const bool hairSwapped = SwapChildHair(slot, actor); // 1.1.0-test19 (item 133)
                in.loaded3D = true;
                in.force = force;
                // 0.7.86 guard: an answer that says "not set up" yet lists this NPC's look is not trusted; the
                // controller's own restore reads its arrays and decides (never a silent "no snapshots").
                if (LookRestore::AskControllerInstead(in)) {
                    Log(std::format("Restore slot={}: the assignments say Actor Builder is not set up but list a look; asking the controller.", slot + 1));
                    PapyrusRestore(slot, token, force);
                    return;
                }
                in.raceMatches = actor->GetRace() && actor->GetRace()->GetFormID() == raceID;
                // 1.1.0-test16: a child always wears its child starter; an older save can carry the mark for a child by mistake.
                const bool childRace = ChildCombat::IsScabChildRace(actor->GetRace());
                in.lookFits = !in.hasAssignment || LookRestore::LookFits(childRace, key);
                in.keptByOther = !childRace && Looks::LookKeptByOtherTool(nullptr, actor);
                in.hasFace = HasFace(nullptr, actor);
                in.presetExists = in.hasAssignment && HasPreset(nullptr, key);
                in.legacyLook = LookRestore::LegacySlot(key) >= 0; // 0.7.92 (S2, W1)
                in.showsPluginFace = in.legacyLook && Looks::ShowsPluginFace(nullptr, actor);
                in.tintMissing = in.hasFace && Looks::FaceTintMissing(actor); // 1.0.1-test10 (item 116)
                auto& repairs = tintRepairs[static_cast<std::size_t>(slot)];
                if (in.hasFace && !in.tintMissing) { repairs = 0; }
                const bool away = in.tintMissing && !force && !WithPlayer(actor); // 1.1.0-test32 (item 158 b): no try is used up
                in.ownLook = in.tintMissing && !away && repairs < kTintRepairs && Looks::HasOwnLook(actor); // 1.1.0-test30 (item 154)
                if (in.tintMissing) {
                    Log(std::format("Restore slot={}: the face has no tint texture (renders black).{}", slot + 1,
                        force || in.ownLook ? "" : away ? " Not repaired yet: the Actor is not where the player is." : repairs >= kTintRepairs ? " Not repaired: three repairs in a row did not help." :
                        " Not repaired: not the look Actor Builder gave it."));
                }
                const auto outcome = LookRestore::Decide(in);
                if (outcome != LookRestore::Outcome::Apply) {
                    if (hairSwapped) { RebuildHeadLater(slot, "Child hair"); } // no RaceMenu apply follows that would show it
                    // Settled answers for NPCs without Actor Builder's look are not worth a line each on every cell load.
                    Finish(slot, outcome, force, force || outcome != LookRestore::Outcome::NoAssignment);
                    return;
                }
                // 1.0.1-test11 (item 117, user test10: deployed Actors "float through the air and waggle their broken legs";
                // M2 half-sitting by a bench): RaceMenu's apply rebuilds the Actor's 3D, and it came ~0.5 s after the deploy
                // MoveTo, while the AI was taking it into furniture. A rebuild in the middle of that leaves a broken pose. So
                // an Actor in furniture, sitting down or knocked down gets up first and the look waits (0.6 s, at most 4 times).
                if (NotStanding(actor) && settleTries[static_cast<std::size_t>(slot)] < 4) {
                    const int tries = ++settleTries[static_cast<std::size_t>(slot)];
                    if (actor->GetOccupiedFurniture()) { actor->StopInteractingQuick(false); }
                    Log(std::format("Restore slot={}: the Actor is not standing (furniture or knocked down); getting up first, look in 0.6 s (try {}).", slot + 1, tries));
                    { std::scoped_lock lock(queueMutex); queued[slot] = false; }
                    std::thread([slot] { std::this_thread::sleep_for(std::chrono::milliseconds(600)); Restore(slot); }).detach();
                    return;
                }
                settleTries[static_cast<std::size_t>(slot)] = 0;
                if (in.tintMissing && !force) { ++repairs; }
                auto* race = actor->GetRace();
                if (!LookRestore::IsBeastRaceID(race->GetLocalFormID()) || race->GetFile(0) == nullptr ||
                    std::string_view(race->GetFile(0)->GetFilename()) != "Skyrim.esm") {
                    RestoreSkinTone(nullptr, actor, key);
                }
                DispatchLoadCharacter(slot, token, force, 1);
            });
        }
        // 1.1.0-test30 (item 154): the checks at the cell and object events can come before the game has built the head (the
        // test29 log has no line at all for M1, which was black). So 2.5 s after the last of these events every Actor is
        // looked at once more, and only one with a black face is restored. One waiting thread at a time.
        std::atomic<std::int64_t> blackFaceDue{0};
        std::atomic<bool> blackFaceWaiting{false};
        std::int64_t Ticks() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
        // 1.1.0-test32: "did it work?" looks end after four in a row. A black face Actor Builder may not repair (another tool's
        // look) never uses up its tries, so without this end it would be looked at every 6 s for ever.
        std::atomic<int> blackFaceRounds{0};
        void CheckBlackFacesLater(int wait = 2500, bool again = false)
        {
            if (!again) { blackFaceRounds = 0; }
            else if (++blackFaceRounds > kTintRepairs + 1) { return; }
            blackFaceDue = Ticks() + wait;
            if (blackFaceWaiting.exchange(true)) { return; }
            std::thread([] {
                for (auto left = blackFaceDue.load() - Ticks(); left > 0; left = blackFaceDue.load() - Ticks()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(left));
                }
                blackFaceWaiting = false;
                const auto token = Startup::generation.load();
                auto* tasks = SKSE::GetTaskInterface();
                if (!tasks) { return; }
                tasks->AddTask([token] {
                    if (!loaded.load() || token != Startup::generation.load()) { return; }
                    auto* data = RE::TESDataHandler::GetSingleton();
                    bool repairing = false;
                    for (int slot = 0; data && slot < 20; ++slot) {
                        auto* actor = data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp");
                        if (Slot(actor) != slot || !actor->Is3DLoaded() || actor->IsDead() || actor->IsDisabled()) { continue; }
                        if (!HasFace(nullptr, actor)) { continue; }
                        auto& repairs = tintRepairs[static_cast<std::size_t>(slot)];
                        if (!Looks::FaceTintMissing(actor)) { repairs = 0; } // the limit counts failures in a row, not cell changes
                        else if (!WithPlayer(actor)) { // 1.1.0-test32 (item 158 b): looked at again when the player is back there
                            Log(std::format("Late check slot={}: black face, but the Actor is not where the player is; left for later (tries used: {}).", slot + 1, repairs));
                        }
                        else if (repairs < kTintRepairs) { Restore(slot); repairing = true; }
                    }
                    if (repairing) { CheckBlackFacesLater(6000, true); } // did it work? (a restore takes a few seconds)
                });
            }).detach();
        }
        class ObjectEvents final : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* event,
                RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
            {
                if (event && event->loaded && loaded.load()) {
                    auto* actor = RE::TESForm::LookupByID<RE::Actor>(event->formID);
                    const auto slot = Slot(actor);
                    if (slot >= 0) { Restore(slot); CheckBlackFacesLater(); RequiemPerks::QueueSyncAll("NPC loaded"); }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        // 1.1.0-test32 (item 158 a): going back to a place the game still holds in memory sends no cell or object loaded event, so
        // the late check never ran there. Two signals that do come: the loading screen closes, and the Actor's place becomes
        // active again (also when the player walks back without a loading screen).
        class BackEvents final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>, public RE::BSTEventSink<RE::TESCellAttachDetachEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (event && !event->opening && event->menuName == RE::LoadingMenu::MENU_NAME && loaded.load()) {
                    CheckBlackFacesLater();
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            RE::BSEventNotifyControl ProcessEvent(const RE::TESCellAttachDetachEvent* event, RE::BSTEventSource<RE::TESCellAttachDetachEvent>*) override
            {
                if (event && event->attached && event->reference && loaded.load()) {
                    const int slot = Slot(event->reference->As<RE::Actor>());
                    if (slot >= 0) {
                        CheckBlackFacesLater();
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        class LoadEvents final : public RE::BSTEventSink<RE::TESLoadGameEvent>, public RE::BSTEventSink<RE::TESCellFullyLoadedEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::TESLoadGameEvent*, RE::BSTEventSource<RE::TESLoadGameEvent>*) override
            {
                // 1.1.0 (review finding 1): SKSE's post-load message already started this load's one restore, so this event
                // only acts when that message never came (it ran everything a second time on every load).
                if (!loaded.load()) { Loaded(true); }
                return RE::BSEventNotifyControl::kContinue;
            }
            RE::BSEventNotifyControl ProcessEvent(const RE::TESCellFullyLoadedEvent*, RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*) override
            {
                if (loaded.load()) {
                    for (int i = 0; i < 20; ++i) { Restore(i); }
                    CheckBlackFacesLater(); // 1.1.0-test30 (item 154)
                    const auto token = Startup::generation.load();
                    if (auto* tasks = SKSE::GetTaskInterface()) {
                        tasks->AddTask([token] {
                            if (loaded.load() && token == Startup::generation.load()) { SyncIfPlayerLevelChanged("cell loaded"); }
                        });
                    }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        // 0.7.15: the player's level-up changes PC-level NPCs' levels; resync their stats.
        class LevelEvents final : public RE::BSTEventSink<RE::LevelIncrease::Event>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::LevelIncrease::Event* event, RE::BSTEventSource<RE::LevelIncrease::Event>*) override
            {
                const auto token = Startup::generation.load();
                Log(std::format("Player level increase to {}: class stat sync queued.", event ? event->newLevel : 0));
                if (auto* tasks = SKSE::GetTaskInterface()) {
                    tasks->AddTask([token] {
                        if (loaded.load() && token == Startup::generation.load()) { SyncIfPlayerLevelChanged("level-up event"); }
                    });
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }
    // 0.7.95 co-save record 'EYES' (Casing.cpp holds the one callback set): per Actor the own head parts Actor Builder
    // swapped out for its vampire race's: a count, then (type, FormID) pairs. Older DLLs skip the record.
    void SaveEyes(SKSE::SerializationInterface* intfc)
    {
        std::array<std::vector<RaceTable::Part>, 20> parts;
        {
            std::scoped_lock lock(eyesMutex);
            parts = ownParts;
        }
        if (!intfc->OpenRecord(kEyesRecord, kEyesVersion)) { return; }
        for (const auto& list : parts) {
            const auto count = static_cast<std::uint32_t>(std::min<std::size_t>(list.size(), 8));
            intfc->WriteRecordData(count);
            for (std::uint32_t i = 0; i < count; ++i) {
                const auto type = static_cast<std::uint32_t>(list[i].type);
                intfc->WriteRecordData(type);
                intfc->WriteRecordData(list[i].id);
            }
        }
    }
    void LoadEyes(SKSE::SerializationInterface* intfc, std::uint32_t version)
    {
        if (version != kEyesVersion) { return; }
        std::array<std::vector<RaceTable::Part>, 20> parts;
        int kept = 0;
        for (auto& list : parts) {
            std::uint32_t count = 0;
            if (intfc->ReadRecordData(count) != sizeof(count) || count > 8) { break; }
            for (std::uint32_t i = 0; i < count; ++i) {
                std::uint32_t type = 0, id = 0, resolved = 0;
                if (intfc->ReadRecordData(type) != sizeof(type) || intfc->ReadRecordData(id) != sizeof(id)) { return; }
                if (intfc->ResolveFormID(id, resolved)) { list.push_back({resolved, static_cast<int>(type)}); ++kept; }
            }
        }
        {
            std::scoped_lock lock(eyesMutex);
            ownParts = parts;
        }
        if (kept) { Log(std::format("Save loaded: {} own head part(s) of Actors on vampire races remembered.", kept)); }
    }
    void RevertEyes()
    {
        std::scoped_lock lock(eyesMutex);
        for (auto& list : ownParts) { list.clear(); }
    }
    // 0.7.101 co-save record 'VFAC': per Actor flags (1 on, 2 remembered) and the remembered head texture set's
    // FormID. Older DLLs skip the record: after a downgrade the NPC shows the game's vampire face from the next load.
    void SaveVampireFace(SKSE::SerializationInterface* intfc)
    {
        std::array<FaceSetting, 20> settings;
        { std::scoped_lock lock(faceMutex); settings = faceSettings; }
        if (!intfc->OpenRecord(kFaceRecord, kFaceVersion)) { return; }
        for (const auto& s : settings) {
            const std::uint32_t flags = (s.on ? 1u : 0u) | (s.remembered ? 2u : 0u);
            intfc->WriteRecordData(flags);
            intfc->WriteRecordData(s.original);
        }
    }
    void LoadVampireFace(SKSE::SerializationInterface* intfc, std::uint32_t version)
    {
        if (version != kFaceVersion) { return; }
        std::array<FaceSetting, 20> settings{};
        int on = 0;
        for (auto& s : settings) {
            std::uint32_t flags = 0, id = 0, resolved = 0;
            if (intfc->ReadRecordData(flags) != sizeof(flags) || intfc->ReadRecordData(id) != sizeof(id)) { return; }
            s.on = (flags & 1u) != 0;
            s.remembered = (flags & 2u) != 0 && (id == 0 || intfc->ResolveFormID(id, resolved));
            s.original = s.remembered ? resolved : 0;
            on += s.on ? 1 : 0;
        }
        { std::scoped_lock lock(faceMutex); faceSettings = settings; }
        if (on) { Log(std::format("Save loaded: Remove the vampire face is on for {} Actor(s).", on)); }
    }
    void RevertVampireFace()
    {
        std::scoped_lock lock(faceMutex);
        faceSettings.fill(FaceSetting{});
        facePending.fill(-1);
    }
    bool VampireFaceOn(int slot)
    {
        if (slot < 0 || slot >= 20) { return false; }
        std::scoped_lock lock(faceMutex);
        return faceSettings[static_cast<std::size_t>(slot)].on;
    }
    void SetVampireFace(int slot, bool on, const char* why)
    {
        if (slot < 0 || slot >= 20) { return; }
        const bool child = ChildCombat::IsChildSlot(slot);
        bool was = false;
        {
            std::scoped_lock lock(faceMutex);
            auto& s = faceSettings[static_cast<std::size_t>(slot)];
            was = s.on;
            // off: the co-save entry is cleared. 1.1.0-test16: not while it is a child, whose own adult face skin is remembered there.
            if (on) { s.on = true; } else if (child) { s.on = false; } else { s = FaceSetting{}; }
        }
        if (was != on) { Log(std::format("Vampire face slot={} ({}): setting {}.", slot + 1, why, on ? "removed" : "the game's")); }
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* actor = data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
        if (!on && Slot(actor) == slot) { VampireFaceNow(actor, why); }
    }
    std::string QueueVampireFace(int slot, bool on)
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* actor = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
        if (Slot(actor) != slot || !RaceTable::FaceOptional(SkyrimRaceID(actor->GetRace()))) {
            return "Remove the vampire face is only for an NPC on a human, elf or orc vampire race. Nothing changed.";
        }
        auto* base = actor->GetActorBase();
        if (on && (!base || !NormalFaceTexture(SkyrimRace(RaceTable::NormalOf(SkyrimRaceID(actor->GetRace()))), base->IsFemale()))) {
            return "Remove the vampire face is not available for this race: the load order has no normal skin for it. Nothing changed."; // 0.7.103
        }
        std::scoped_lock lock(faceMutex);
        const auto i = static_cast<std::size_t>(slot);
        const bool current = faceSettings[i].on;
        facePending[i] = on == current ? -1 : (on ? 1 : 0);
        if (on == current) { return std::string("Vampire face stays ") + (current ? "removed." : "the game's."); }
        return std::string("Vampire face: ") + (on ? "removed" : "the game's") + " when you close the menu (the head is rebuilt then).";
    }
    std::string VampireFaceJson(int slot)
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* actor = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
        const bool optional = Slot(actor) == slot && RaceTable::FaceOptional(SkyrimRaceID(actor->GetRace()));
        int state = -1, waiting = -1;
        if (slot >= 0 && slot < 20) {
            std::scoped_lock lock(faceMutex);
            state = optional ? (faceSettings[static_cast<std::size_t>(slot)].on ? 1 : 0) : -1;
            waiting = optional ? facePending[static_cast<std::size_t>(slot)] : -1;
        }
        // 0.7.103: the human, elf and orc vampire races for which this NPC (its sex) has no normal skin in the load
        // order; the menu does not offer Remove the vampire face for them. Usually empty.
        std::string none;
        auto* base = Slot(actor) == slot ? actor->GetActorBase() : nullptr;
        for (const auto& row : RaceTable::rows) {
            if (base && RaceTable::FaceOptional(row.vampire) && !NormalFaceTexture(SkyrimRace(row.normal), base->IsFemale())) {
                none += (none.empty() ? "" : ",") + std::string(row.vampireKey);
            }
        }
        const bool here = optional && base && NormalFaceTexture(SkyrimRace(RaceTable::NormalOf(SkyrimRaceID(actor->GetRace()))), base->IsFemale());
        return ",\"vampireFace\":" + std::to_string(state) + ",\"vampireFacePending\":" + std::to_string(waiting) +
            ",\"vampireFaceNone\":\"" + none + "\",\"vampireFaceHere\":" + (here ? "1" : "0");
    }
    void ApplyPendingVampireFaces(int skipSlot)
    {
        std::array<int, 20> pending{};
        {
            std::scoped_lock lock(faceMutex);
            pending = facePending;
            facePending.fill(-1);
        }
        if (std::all_of(pending.begin(), pending.end(), [](int v) { return v < 0; })) { return; }
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) { return; }
        tasks->AddTask([pending, skipSlot] {
            for (int slot = 0; slot < 20; ++slot) {
                const int want = pending[static_cast<std::size_t>(slot)];
                if (want < 0) { continue; }
                if (slot == skipSlot) {
                    Log(std::format("Vampire face slot={}: the NPC page switch is dropped; the confirmed race change, Reset or Load NPC decides.", slot + 1));
                    continue;
                }
                SetVampireFace(slot, want == 1, "NPC page");
                { std::scoped_lock lock(queueMutex); restoredOnLoad[static_cast<std::size_t>(slot)] = false; }
                Log(std::format("Vampire face slot={}: Actor Builder's look is loaded again to rebuild the head.", slot + 1));
                Restore(slot);
            }
        });
    }
    void Initialize()
    {
        if (const auto* papyrus = SKSE::GetPapyrusInterface()) { papyrus->Register(Register); }
        FollowerRouter::Register(); // 0.7.88: NPCB_Router.Command for Actor Builder's dialogue lines
    }
    std::string VoiceKey(int slot)
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* base = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
        if (!base) { return {}; }
        // 0.7.68: a voice outside the catalog is named by its record key, so presets and the menu can find it again.
        if (base->voiceType && VoiceIndex(base->voiceType) < 0 && !(voicesRecorded.load() && base->voiceType == originalVoice[slot])) {
            const auto key = Extras::Key(base->voiceType);
            if (!key.empty()) { return key; }
        }
        return VoiceName(nullptr, base->voiceType);
    }
    bool IsFemale(int slot)
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* base = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
        return base && base->IsFemale();
    }
    void RestoreVoices()
    {
        const auto token = Startup::generation.load();
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([token] {
                if (!loaded.load() || token != Startup::generation.load()) { return; }
                RestoreOriginalVoices();
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new VoiceRestorationResult());
                if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "RestoreVoicesOnLoad", RE::MakeFunctionArguments(), callback)) {
                    Log("Voice restoration dispatch failed; NPCB NPCs keep their original voices this session.");
                }
            });
        }
    }
    std::string CombatStyleKey(int slot)
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* base = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
        if (!base) { return {}; }
        if (combatStylesRecorded.load() && base->combatStyle == originalCombatStyle[slot]) { return std::string(CombatStyles::original); }
        if (base->combatStyle && std::find(catalogCombatStyle.begin(), catalogCombatStyle.end(), base->combatStyle) == catalogCombatStyle.end()) {
            const auto key = Extras::Key(base->combatStyle); // 0.7.68
            if (!key.empty()) { return key; }
        }
        return CombatStyleName(nullptr, base->combatStyle);
    }
    void RestoreCombatStyles()
    {
        const auto token = Startup::generation.load();
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([token] {
                if (!loaded.load() || token != Startup::generation.load()) { return; }
                RestoreOriginalCombatStyles();
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new CombatStyleRestorationResult());
                if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "RestoreCombatStylesOnLoad", RE::MakeFunctionArguments(), callback)) {
                    Log("Combat style restoration dispatch failed; NPCB NPCs keep their original combat styles this session.");
                }
            });
        }
    }
    std::string ClassKey(int slot)
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* base = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
        if (!base) { return {}; }
        if (classesRecorded.load() && base->npcClass == originalClass[slot]) { return std::string(Classes::original); }
        if (base->npcClass && std::find(catalogClass.begin(), catalogClass.end(), base->npcClass) == catalogClass.end()) {
            const auto key = Extras::Key(base->npcClass); // 0.7.68
            if (!key.empty()) { return key; }
        }
        return ClassName(nullptr, base->npcClass);
    }
    void RestoreClasses()
    {
        const auto token = Startup::generation.load();
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([token] {
                if (!loaded.load() || token != Startup::generation.load()) { return; }
                RestoreOriginalClasses();
                // The load-time pass syncs every level; remember the player level it ran at.
                if (auto* player = RE::PlayerCharacter::GetSingleton()) { syncedPlayerLevel.store(player->GetLevel()); }
                DispatchClassSync("RestoreClassesOnLoad");
            });
        }
    }
    namespace
    {
        bool LegacySave()
        {
            std::scoped_lock lock(queueMutex);
            return looks.valid && looks.legacy;
        }
    }
    std::array<bool, 20> ApplyingNow()
    {
        std::scoped_lock lock(queueMutex);
        return applying;
    }
    void DataLoaded()
    {
        ParkAllStagingPresets();
        RecordOriginalSkinTones();
        Looks::RecordPluginFaces(); // 0.7.92 (S2, W1)
        RecordVoices();
        FindAdultSceneMods(); // 1.1.0-test19
        RecordCombatStyles();
        RecordClasses();
        Extras::DataLoaded(); // 0.7.68
        VoicePreview::DataLoaded(); // 0.7.73: background index of recorded voice lines
        VoicePreview::RegisterDialogueProbe(); // 0.7.87
        static LevelEvents levelEvents;
        if (auto* levelSource = RE::LevelIncrease::GetEventSource()) {
            levelSource->AddEventSink(&levelEvents);
            Log("Level-up event sink registered.");
        } else {
            Log("Level-up event source unavailable; class stats resync on cell load and save load only.");
        }
        static ObjectEvents events;
        static LoadEvents loadEvents;
        if (auto* source = RE::ScriptEventSourceHolder::GetSingleton()) {
            source->AddEventSink(&events);
            source->AddEventSink<RE::TESLoadGameEvent>(&loadEvents);
            source->AddEventSink<RE::TESCellFullyLoadedEvent>(&loadEvents);
        }
        static BackEvents backEvents; // 1.1.0-test32 (item 158 a)
        if (auto* source = RE::ScriptEventSourceHolder::GetSingleton()) { source->AddEventSink<RE::TESCellAttachDetachEvent>(&backEvents); }
        if (auto* ui = RE::UI::GetSingleton()) { ui->AddEventSink<RE::MenuOpenCloseEvent>(&backEvents); }
        else { Log("No menu events: black faces are not checked when a loading screen closes."); }
    }
    namespace
    {
        void RestoreAllThenRest()
        {
            // 0.7.84: looks first in the Papyrus queue (they are what the player sees); voices, combat styles and
            // classes are not visible and go after them.
            for (int i = 0; i < 20; ++i) { Restore(i); }
            RestoreVoices();
            RestoreCombatStyles();
            RestoreClasses();
        }
        class LookAssignmentsResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            explicit LookAssignmentsResult(std::uint64_t token) : token_(token) {}
            void operator()(RE::BSScript::Variable value) override
            {
                std::vector<std::string> fields;
                if (value.IsArray()) {
                    if (const auto array = value.GetArray()) {
                        for (const auto& item : *array) { fields.emplace_back(item.IsString() ? std::string(item.GetString()) : std::string{}); }
                    }
                }
                const auto token = token_;
                auto* tasks = SKSE::GetTaskInterface();
                if (!tasks) { return; }
                tasks->AddTask([fields = std::move(fields), token] {
                    if (!loaded.load() || token != Startup::generation.load()) { return; }
                    const auto table = LookRestore::Parse(fields);
                    int count = 0;
                    {
                        std::scoped_lock lock(queueMutex);
                        if (looksToken != token) { return; }
                        fetchPending = false;
                        looks = table;
                        for (int i = 0; i < 20; ++i) { count += table.Has(i) ? 1 : 0; }
                    }
                    if (table.valid) {
                        Log(std::format("Look assignments read in {} ms after the save loaded: {} NPC(s) with Actor Builder's look{}{}{}.",
                            Milliseconds(loadedAt), count, table.ready ? "" : " (Actor Builder not set up in this save)",
                            table.external ? "; RaceMenu external heads mode is on, so nothing is restored" : "",
                            table.legacy ? "; this save started before the Actors had their own starting faces: their old faces (NPCB_Legacy_NN) are kept" : ""));
                        // 0.7.92 (S2): a save from before S2 whose old faces could not be adopted (the local legacy looks are
                        // missing). 0.7.119 (release cleanup, 0810 step 14): the controller also reports this for saves made
                        // fresh (seen on Skyrim 1.7.104), and no public save is older than S2, so it is one neutral log line
                        // now: no message top left, none in the notification log.
                        if (table.legacyMissing) {
                            Log("Old Actor faces (NPCB_Legacy_01..20, only in the author's own test saves) not installed: nothing to adopt; the Actors keep the faces they have.");
                        }
                    } else {
                        Log(std::format("Look assignments unavailable ({} fields; older controller scripts?): the Papyrus restore is used.", fields.size()));
                    }
                    RestoreAllThenRest();
                });
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            std::uint64_t token_;
        };
    }
    namespace
    {
        // 0.7.84 (S1): one bridge call reads every saved look assignment; the restores follow from its answer.
        void RequestLookAssignments(std::uint64_t token)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new LookAssignmentsResult(token));
            if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "GetLookAssignments", RE::MakeFunctionArguments(), callback)) {
                { std::scoped_lock lock(queueMutex); fetchPending = false; }
                Log("Look assignments could not be requested: the Papyrus restore is used.");
                RestoreAllThenRest();
            }
        }
    }
    void Loaded(bool success)
    {
        loaded.store(success);
        if (success) {
            Casing::Loaded(); // 0.7.75: names Actor Builder gave, in their exact spelling
            const auto token = Startup::generation.load();
            {
                std::scoped_lock lock(queueMutex);
                if (looksToken != token) {
                    // A new save or a new game: nothing from the previous one counts (a new game has no Reset call).
                    looksToken = token;
                    looks = LookRestore::Table{};
                    applying.fill(false);
                    restoredOnLoad.fill(false);
                    tintRepairs.fill(0);
                    loadedAt = std::chrono::steady_clock::now();
                }
                fetchPending = true;
            }
            RequestLookAssignments(token);
        }
    }
    // 1.1.0-test26 (item 136, 2026-12-12, tests 24 and 25: children with a grown-up head, or with their eyes too low,
    // after a second save load). RaceMenu finds a head shape ("sculpt") through one shared text entry per head part file. A save
    // load empties that text table but keeps the presets mapped to the NPCs. When the LAST preset of the save before goes, it
    // deletes the entry of the same name, which by then belongs to the new looks: every child loaded up to then has no shape
    // at its next head build (RaceMenu source: StringTable::RemoveString). Clearing after the load (test25) was too late: NPA
    // gives its presets to our Actors at the same moment. So they go BEFORE the save loads, while table and presets still
    // belong together. No Papyrus call can finish then, so RaceMenu's own CharGen.ClearPreset is called directly. The order
    // of both tests' logs, replayed in tools/child-shape-check/skeemodel.py, gives the measured faces child by child.
    namespace
    {
        using ClearPresetCall = bool (*)(RE::StaticFunctionTag*, RE::TESNPC*);
        bool InRaceMenu(const void* address)
        {
            HMODULE owner = nullptr;
            const auto skee = GetModuleHandleW(L"skee64.dll");
            return address && skee && GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                static_cast<LPCWSTR>(address), &owner) && owner == skee;
        }
        bool RaceMenuCode(const void* address)
        {
            MEMORY_BASIC_INFORMATION page{};
            constexpr DWORD kRuns = PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
            return InRaceMenu(address) && VirtualQuery(address, &page, sizeof(page)) && (page.Protect & kRuns);
        }
        bool Readable(const void* address, std::size_t size)
        {
            MEMORY_BASIC_INFORMATION page{};
            return VirtualQuery(address, &page, sizeof(page)) && page.State == MEM_COMMIT && !(page.Protect & (PAGE_NOACCESS | PAGE_GUARD)) &&
                reinterpret_cast<std::uintptr_t>(address) + size <= reinterpret_cast<std::uintptr_t>(page.BaseAddress) + page.RegionSize;
        }
        ClearPresetCall RaceMenuClearPreset(std::string& why)
        {
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> type;
            if (!vm || !vm->GetScriptObjectTypeNoLoad1("CharGen", type) || !type) { return nullptr; } // the first load of a launch: no look was given yet
            auto* functions = type->GetGlobalFuncIter();
            for (std::uint32_t i = 0; functions && i < type->GetNumGlobalFuncs(); ++i) {
                auto* function = functions[i].func.get();
                if (!function || _stricmp(function->GetName().c_str(), "ClearPreset") != 0) { continue; }
                if (!function->GetIsNative() || !function->GetIsStatic() || function->GetParamCount() != 1) { break; }
                // Where the C++ function is kept depends on the library RaceMenu was built with. SKSE's own (RaceMenu 0.4.x,
                // Skyrim 1.6.1170): a plain pointer right after NativeFunctionBase (0x50). CommonLib (RaceMenu 0.5.x, Skyrim
                // 1.7.104; seen 2026-12-13, rc1 on 1.7.104: "not code"): a std::function there, which holds its vtable, the
                // pointer, and at +56 its own address. Anything else: not touched.
                const auto at = reinterpret_cast<std::uintptr_t>(function) + sizeof(RE::BSScript::NF_util::NativeFunctionBase);
                void* call = *reinterpret_cast<void**>(at);
                if (!RaceMenuCode(call)) {
                    void** inner = reinterpret_cast<void**>(at);
                    call = InRaceMenu(inner[0]) && Readable(inner, 64) && inner[7] == inner ? inner[1] : nullptr;
                    if (!RaceMenuCode(call)) { why = "ClearPreset is kept in a way Actor Builder doesn't know"; return nullptr; }
                }
                return reinterpret_cast<ClearPresetCall>(call);
            }
            why = "CharGen.ClearPreset was not found as expected";
            return nullptr;
        }
        // Main thread, kPreLoadGame: before SKSE reverts RaceMenu's data. Every look is loaded again after the load anyway.
        void DropMappedPresets()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            std::string why;
            const auto clear = data ? RaceMenuClearPreset(why) : nullptr;
            if (!clear) {
                if (!why.empty()) { Log(std::format("Looks of the save before could not be cleared in RaceMenu ({}).", why)); }
                return;
            }
            std::string slots;
            for (int i = 0; i < 20; ++i) {
                auto* base = data->LookupForm<RE::TESNPC>(0x800 + i, "NPCBuilder.esp");
                if (base && clear(nullptr, base)) { slots += (slots.empty() ? "" : ", ") + std::to_string(i + 1); }
            }
            Log(std::format("Looks of the save before cleared in RaceMenu, before the save loads (slots {}).", slots.empty() ? "none" : slots));
        }
    }
    void Reset()
    {
        DropMappedPresets(); // 1.1.0-test26
        loaded.store(false);
        std::scoped_lock lock(queueMutex);
        looks = LookRestore::Table{};
        applying.fill(false);
        fetchPending = false;
        queued.fill(false);
        restoredOnLoad.fill(false);
        tintRepairs.fill(0);
        std::scoped_lock faceLock(faceMutex);
        facePending.fill(-1); // 0.7.101
    }
    // ---- 0.7.28: voice / combat style / class with the menu open (main thread). Same checks and the same base-form
    // and stat writes as the controller's ChangeMenuSlot* functions, which record the choice when the menu closes. ----
    namespace
    {
        RE::Actor* LiveSlotActor(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* actor = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
            return actor && Slot(actor) == slot ? actor : nullptr;
        }
        std::string NameOf(RE::Actor* actor)
        {
            const char* name = actor ? actor->GetDisplayFullName() : nullptr;
            return name && *name ? std::string(name) : std::string("This NPC");
        }
    }
    // 0.7.29 class window (read-only, main thread): every catalog class as the load order has it (the winning record's
    // skill/attribute weights and name) and the 18 skills + health/magicka/stamina it would give this NPC now (live game
    // settings, level, race: the same calculation as ApplyClassNow). The plugin's own class row is keyed "Original".
    std::string ClassInfoJson(int slot)
    {
        auto* actor = LiveSlotActor(slot);
        auto* values = actor ? actor->AsActorValueOwner() : nullptr;
        if (!actor || !values || !classesRecorded.load()) { return "{\"slot\":" + std::to_string(slot) + ",\"classes\":[]}"; }
        auto number = [](float value) { return std::to_string(static_cast<int>(std::lround(value))); };
        std::string json = "{\"slot\":" + std::to_string(slot) + ",\"level\":" + std::to_string(actor->GetLevel()) + ",\"now\":[";
        for (int av = 6; av <= 26; ++av) {
            if (av > 6) { json += ','; }
            json += number(values->GetBaseActorValue(static_cast<RE::ActorValue>(av)));
        }
        // 0.7.29 (user 2026-11-08): what abilities add on top of the base (race, blessings, other mods' abilities),
        // e.g. a High Elf's +50 magicka; the Stats tab shows the maximum including it.
        json += "],\"bonus\":[";
        for (int av = 6; av <= 26; ++av) {
            if (av > 6) { json += ','; }
            const auto value = static_cast<RE::ActorValue>(av);
            json += number(values->GetPermanentActorValue(value) - values->GetBaseActorValue(value));
        }
        json += "],\"classes\":[";
        bool first = true;
        auto add = [&](const std::string& key, RE::TESClass* cls, const Extras::Entry* extra = nullptr) {
            const auto stats = ClassStatsFor(actor, cls, extra == nullptr);
            if (!cls || stats.size() != 21) { return; }
            std::array<std::uint8_t, 18> skills{};
            std::array<std::uint8_t, 3> attributes{};
            std::memcpy(skills.data(), &cls->data.skillWeights, 18);
            std::memcpy(attributes.data(), &cls->data.attributeWeights, 3);
            const char* name = cls->GetName();
            if (!first) { json += ','; }
            first = false;
            json += "{\"key\":" + Prisma::Protocol::Quote(key) + ",\"name\":" + Prisma::Protocol::Quote(name && *name ? name : key) +
                ",\"plugin\":" + Prisma::Protocol::Quote(cls->GetDescriptionOwnerFile() ? cls->GetDescriptionOwnerFile()->GetFilename() : "") + ",\"weights\":[";
            for (std::size_t i = 0; i < 18; ++i) { json += (i ? "," : "") + std::to_string(skills[i]); }
            json += "],\"attributes\":[" + std::to_string(attributes[0]) + ',' + std::to_string(attributes[1]) + ',' + std::to_string(attributes[2]) + "],\"stats\":[";
            for (std::size_t i = 0; i < 21; ++i) { json += (i ? "," : "") + number(stats[i]); }
            json += "]";
            if (extra) {
                json += ",\"extra\":true,\"label\":" + Prisma::Protocol::Quote(extra->label) + ",\"users\":" + Prisma::Protocol::Quote(extra->users) +
                    ",\"creature\":" + (extra->creature ? "true" : "false");
            }
            json += "}";
        };
        bool originalListed = false;
        for (std::size_t i = 0; i < Classes::catalog.size(); ++i) {
            const bool isOriginal = catalogClass[i] && catalogClass[i] == originalClass[slot];
            if (isOriginal && originalListed) { continue; }
            originalListed = originalListed || isOriginal;
            add(isOriginal ? std::string(Classes::original) : std::string(Classes::catalog[i].key), catalogClass[i]);
        }
        if (!originalListed) { add(std::string(Classes::original), originalClass[slot]); }
        // 0.7.68: every other class in the load order (Options -> Show all classes); the NPC's current one always.
        const bool all = Settings::allClasses.load();
        auto* base = actor->GetActorBase();
        for (const auto& e : Extras::Classes()) {
            auto* cls = e.form ? e.form->As<RE::TESClass>() : nullptr;
            if (!cls || cls == originalClass[slot] || (!all && cls != base->npcClass)) { continue; }
            add(e.key, cls, &e);
        }
        return json + "]}";
    }
    // 0.7.58 race window (user 2026-11-14: "read what the base stats are", vanilla or LoreRim): the ten menu races as
    // the winning records have them (Requiem and others change skill bonuses, starting values and racial abilities).
    // Read-only, main thread. Keys are the menu's race keys.
    std::string RaceInfoJson(int slot)
    {
        using Prisma::Protocol::Quote;
        // 0.7.95 (user 2026-11-26): 20 rows from the shared race table, each vampire race right after its race.
        struct Entry { std::string key; RE::FormID id; const char* plugin; std::string child; };
        std::vector<Entry> races;
        for (const auto& row : RaceTable::rows) {
            races.push_back({std::string(row.key), row.normal, "Skyrim.esm", {}});
            races.push_back({std::string(row.vampireKey), row.vampire, "Skyrim.esm", {}});
        }
        // 1.0.1-test7 (user 2026-12-09, suggested by Aetheriumdovakiin): Actor Builder's four child races, listed last.
        for (const auto& [people, id] : RaceTable::childRaces) { races.push_back({std::string(people) + "Child", id, "NPCBuilder.esp", std::string(people)}); }
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* actor = LiveSlotActor(slot);
        const auto* currentRace = actor ? actor->GetRace() : nullptr;
        auto number = [](float value) { return std::format("{:.4g}", value); };
        // 0.7.59 (user 2026-11-14: "do they actually get those racial powers?"): which spells are active on the NPC now
        // (racial abilities run as active effects; nothing adds them to its spell list).
        std::vector<const RE::MagicItem*> active;
        auto* magic = actor ? actor->AsMagicTarget() : nullptr;
        if (auto* list = magic ? magic->GetActiveEffectList() : nullptr) {
            for (auto* effect : *list) { if (effect && effect->spell) { active.push_back(effect->spell); } }
        }
        std::string current, list;
        for (const auto& [key, id, plugin, child] : races) {
            auto* race = data ? data->LookupForm<RE::TESRace>(id, plugin) : nullptr;
            if (!race) { continue; }
            if (race == currentRace) { current = key; }
            // 0.7.95: a vampire race's record carries its normal race's name; Actor Builder says "Dark Elf vampire".
            const char* gameName = race->GetFullName();
            const auto label = !child.empty() ? RaceTable::ChildLabel(child) : // 1.1.0-test19: "Nord Child"
                RaceTable::Label(id, gameName && *gameName ? std::string_view(gameName) : std::string_view());
            const bool vampire = child.empty() && RaceTable::IsVampire(id);
            const auto* winner = race->GetFile(-1);
            const auto& d = race->data;
            std::string skills;
            for (const auto& boost : d.skillBoosts) {
                const int av = static_cast<int>(boost.skill.get());
                if (av < 6 || av > 23 || !boost.bonus) { continue; }
                skills += (skills.empty() ? "" : ",") + std::format("[{},{}]", av, boost.bonus);
            }
            std::string spells;
            const auto* effects = race->actorEffects;
            for (std::uint32_t i = 0; effects && effects->spells && i < effects->numSpells; ++i) {
                const auto* spell = effects->spells[i];
                if (!spell) { continue; }
                const auto type = spell->GetSpellType();
                const char* kind = type == RE::MagicSystem::SpellType::kPower ? "power" : type == RE::MagicSystem::SpellType::kLesserPower ? "lesser" :
                    type == RE::MagicSystem::SpellType::kAbility ? "ability" : type == RE::MagicSystem::SpellType::kSpell ? "spell" : "other";
                std::string lines;
                for (const auto* effect : spell->effects) {
                    const auto* base = effect ? effect->baseEffect : nullptr;
                    const char* effectName = base ? base->GetFullName() : nullptr;
                    if (!effectName || !*effectName) { continue; }
                    lines += (lines.empty() ? "" : ",") + std::string("[") + Quote(effectName) + "," + number(effect->effectItem.magnitude) + "]";
                }
                const char* spellName = spell->GetFullName();
                const bool on = std::find(active.begin(), active.end(), spell) != active.end();
                spells += (spells.empty() ? "" : ",") + std::string("{\"name\":") + Quote(spellName && *spellName ? spellName : "(unnamed)") +
                    ",\"type\":\"" + kind + "\",\"active\":" + (on ? "true" : "false") + ",\"effects\":[" + lines + "]}";
            }
            list += (list.empty() ? "" : ",") + std::string("{\"key\":\"") + key + "\",\"name\":" + Quote(label.empty() ? key : label) +
                ",\"vampire\":" + (vampire ? "true" : "false") + ",\"child\":" + (child.empty() ? "false" : "true") +
                ",\"normal\":" + Quote(child.empty() ? std::string(RaceTable::KeyOf(RaceTable::NormalOf(id))) : child) +
                ",\"plugin\":" + Quote(winner ? std::string(winner->GetFilename()) : std::string{}) + ",\"skills\":[" + skills + "]" +
                ",\"health\":" + number(d.startingHealth) + ",\"magicka\":" + number(d.startingMagicka) + ",\"stamina\":" + number(d.startingStamina) +
                ",\"carry\":" + number(d.baseCarryWeight) + ",\"regen\":[" + number(d.healthRegen) + "," + number(d.magickaRegen) + "," + number(d.staminaRegen) + "]" +
                ",\"unarmed\":" + number(d.unarmedDamage) + ",\"spells\":[" + spells + "]}";
        }
        return "{\"slot\":" + std::to_string(slot) + ",\"current\":" + Quote(current) + ",\"races\":[" + list + "]}";
    }
    // 0.7.31 combat style window (read-only, main thread): every catalog style's settings as the winning record has them
    // (Requiem rewrites most of them); the menu turns them into words. The plugin's own style row is keyed "Original".
    std::string CombatStyleInfoJson(int slot)
    {
        auto* actor = LiveSlotActor(slot);
        if (!actor || !combatStylesRecorded.load()) { return "{\"slot\":" + std::to_string(slot) + ",\"styles\":[]}"; }
        auto number = [](float value) { return std::format("{:.3g}", value); };
        auto list = [&](std::initializer_list<float> values) {
            std::string text = "[";
            bool first = true;
            for (float value : values) { text += (first ? "" : ",") + number(value); first = false; }
            return text + "]";
        };
        std::string json = "{\"slot\":" + std::to_string(slot) + ",\"styles\":[";
        bool first = true;
        auto add = [&](const std::string& key, RE::TESCombatStyle* style, std::string_view editorID, const Extras::Entry* extra = nullptr) {
            if (!style) { return; }
            const auto& g = style->generalData;
            const auto& m = style->meleeData;
            const auto& c = style->closeRangeData;
            const auto* file = style->GetDescriptionOwnerFile();
            if (!first) { json += ','; }
            first = false;
            json += "{\"key\":" + Prisma::Protocol::Quote(key) + ",\"record\":" + Prisma::Protocol::Quote(editorID) +
                ",\"plugin\":" + Prisma::Protocol::Quote(file ? file->GetFilename() : "") +
                ",\"general\":" + list({g.offensiveMult, g.defensiveMult, g.groupOffensiveMult, g.meleeScoreMult, g.magicScoreMult,
                    g.rangedScoreMult, g.shoutScoreMult, g.unarmedScoreMult, g.staffScoreMult, g.avoidThreatChance}) +
                ",\"melee\":" + list({m.attackIncapacitatedMult, m.powerAttackIncapacitatedMult, m.powerAttackBlockingMult, m.bashMult,
                    m.bashRecoilMult, m.bashAttackMult, m.bashPowerAttackMult, m.specialAttackMult}) +
                ",\"close\":" + list({c.circleMult, c.fallbackMult, c.flankDistanceMult, c.stalkTimeMult}) +
                ",\"strafe\":" + number(style->longRangeData.strafeMult) +
                ",\"flags\":" + std::to_string(style->flags.underlying());
            if (extra) {
                json += ",\"extra\":true,\"label\":" + Prisma::Protocol::Quote(extra->label) + ",\"users\":" + Prisma::Protocol::Quote(extra->users) +
                    ",\"creature\":" + (extra->creature ? "true" : "false");
            }
            json += "}";
        };
        bool originalListed = false;
        for (std::size_t i = 0; i < CombatStyles::catalog.size(); ++i) {
            const bool isOriginal = catalogCombatStyle[i] && catalogCombatStyle[i] == originalCombatStyle[slot];
            if (isOriginal && originalListed) { continue; }
            originalListed = originalListed || isOriginal;
            add(isOriginal ? std::string(CombatStyles::original) : std::string(CombatStyles::catalog[i].key), catalogCombatStyle[i], CombatStyles::catalog[i].editorID);
        }
        if (!originalListed) { add(std::string(CombatStyles::original), originalCombatStyle[slot], "csHumanMeleeLvl1"); }
        // 0.7.68: every other combat style in the load order (Options -> Show all combat styles); the current one always.
        const bool all = Settings::allStyles.load();
        auto* base = actor->GetActorBase();
        for (const auto& e : Extras::Styles()) {
            auto* style = e.form ? e.form->As<RE::TESCombatStyle>() : nullptr;
            if (!style || style == originalCombatStyle[slot] || (!all && style != base->combatStyle)) { continue; }
            add(e.key, style, e.label, &e);
        }
        return json + "]}";
    }
    RE::BGSVoiceType* VoiceForKey(int slot, const std::string& key)
    {
        auto* actor = LiveSlotActor(slot);
        return actor ? ResolveVoice(nullptr, key, actor) : nullptr;
    }
    bool IsChildVoice(const RE::BGSVoiceType* voice)
    {
        const auto* file = voice ? voice->GetFile(0) : nullptr;
        return file && ChildVoices::IsChildVoiceID(voice->GetLocalFormID()) && std::string_view(file->GetFilename()) == "Skyrim.esm";
    }
    bool AdultScenesInstalled() { return adultScenes.load(); }
    std::string ChildVoiceRefusal(int slot, const RE::BGSVoiceType* voice)
    {
        if (!IsChildVoice(voice)) { return {}; }
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* actor = data && slot >= 0 && slot < 20 ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
        if (!actor) { return "This Actor is not available."; }
        const auto in = [&](RE::FormID id) { auto* f = data->LookupForm<RE::TESFaction>(id, "Skyrim.esm"); return f && actor->IsInFaction(f); };
        auto* wedding = data->LookupForm<RE::TESQuest>(0x07404E, "Skyrim.esm"); // the proposal and wedding quest
        ChildVoices::Case c;
        c.childVoice = true;
        c.childRace = ChildCombat::IsScabChildRace(actor->GetRace());
        c.adultScenes = adultScenes.load();
        c.spouse = in(0x0C6472);
        // 1.1.0-test20: IsStopped, not CommonLib's IsRunning, which is true for a quest that never started (StartupBridge.cpp,
        // PageFrame): every marriageable Actor was refused a child voice (AI run on test19).
        c.wedding = wedding && !wedding->IsStopped() && in(0x019809);
        return ChildVoices::Reason(ChildVoices::Check(c));
    }
    bool HasChildVoice(int slot)
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        auto* base = slot >= 0 && slot < 20 && data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
        return base && IsChildVoice(base->voiceType);
    }
    Applied ApplyVoiceNow(int slot, const std::string& key)
    {
        auto* actor = LiveSlotActor(slot);
        if (!actor || actor->IsDead()) { return {false, "NPC slot unavailable or dead. No voice changed."}; }
        auto* desired = ResolveVoice(nullptr, key, actor);
        if (!desired) { return {false, "That voice is not available for this NPC. No voice changed."}; }
        if (const auto why = ChildVoiceRefusal(slot, desired); !why.empty()) { // 1.1.0-test19
            Log(std::format("Menu: slot {} voice {} refused: {}", slot + 1, VoiceName(nullptr, desired), why));
            return {false, NameOf(actor) + ": " + why + " No voice changed."};
        }
        auto* base = actor->GetActorBase();
        base->voiceType = desired;
        if (base->voiceType != desired) { return {false, "Skyrim did not accept the voice change. No voice changed."}; }
        Log(std::format("Menu: slot {} voice set to {} (recorded when the menu closes).", slot + 1, VoiceName(nullptr, desired)));
        return {true, NameOf(actor) + ": voice set to " + VoiceName(nullptr, desired) +
            ". It is used from the next line spoken."};
    }
    Applied ApplyCombatStyleNow(int slot, const std::string& key)
    {
        auto* actor = LiveSlotActor(slot);
        if (!actor || actor->IsDead()) { return {false, "NPC slot unavailable or dead. No combat style changed."}; }
        auto* desired = ResolveCombatStyle(nullptr, key, actor);
        if (!desired) { return {false, "That combat style is not available. No combat style changed."}; }
        auto* base = actor->GetActorBase();
        base->combatStyle = desired;
        if (base->combatStyle != desired) { return {false, "Skyrim did not accept the combat style change. No combat style changed."}; }
        const auto label = desired == originalCombatStyle[slot] ? std::string("Original") : CombatStyleName(nullptr, desired);
        Log(std::format("Menu: slot {} combat style set to {} (recorded when the menu closes).", slot + 1, label));
        return {true, NameOf(actor) + ": combat style set to " + label + ". It applies from the next fight" +
            (actor->IsInCombat() ? " (the fight it is in now keeps the old style)" : "") +
            ". A style grants no spells or weapons: give it the gear and spells the style needs."};
    }
    Applied ApplyClassNow(int slot, const std::string& key)
    {
        auto* actor = LiveSlotActor(slot);
        if (!actor || actor->IsDead()) { return {false, "NPC slot unavailable or dead. No class changed."}; }
        auto* desired = ResolveClass(nullptr, key, actor);
        if (!desired) { return {false, "That class is not available. No class changed."}; }
        auto* base = actor->GetActorBase();
        auto* values = actor->AsActorValueOwner();
        const auto stats = ClassStats(nullptr, actor, desired);
        if (!values || stats.size() != 21) { return {false, "This NPC's stats could not be calculated. No class changed."}; }
        base->npcClass = desired;
        if (base->npcClass != desired) { return {false, "Skyrim did not accept the class change. No class changed."}; }
        // Papyrus Actor.SetActorValue = SetBaseActorValue: 18 skills (actor values 6-23, CLAS order), then
        // health, magicka, stamina (24-26), as the controller's ApplyClassStats writes them.
        for (int i = 0; i < 18; ++i) { values->SetBaseActorValue(static_cast<RE::ActorValue>(6 + i), stats[i]); }
        values->SetBaseActorValue(RE::ActorValue::kHealth, stats[18]);
        values->SetBaseActorValue(RE::ActorValue::kMagicka, stats[19]);
        values->SetBaseActorValue(RE::ActorValue::kStamina, stats[20]);
        const auto label = desired == originalClass[slot] ? std::string("Original") : ClassName(nullptr, desired);
        Log(std::format("Menu: slot {} class set to {} at level {} (recorded when the menu closes).", slot + 1, label, actor->GetLevel()));
        RequiemPerks::Sync(slot); // 0.7.60
        const bool requiem = RequiemPerks::Available() && Settings::requiemPerks.load();
        return {true, std::format("{}: class set to {} (level {}): health {}, magicka {}, stamina {}. Skills follow the class; {}",
            NameOf(actor), label, actor->GetLevel(), static_cast<int>(values->GetBaseActorValue(RE::ActorValue::kHealth)),
            static_cast<int>(values->GetBaseActorValue(RE::ActorValue::kMagicka)), static_cast<int>(values->GetBaseActorValue(RE::ActorValue::kStamina)),
            requiem ? "so do the perks Requiem gives this class (Perks & effects tab)." : "it grants no spells or perks.")};
    }
    // 0.7.115 (see ClearOverlayRace): Skyrim 1.7+ only, right after Actor Builder's own RaceMenu apply (MarkOwnLook, before
    // the controller's final capture). If the vampire race's overlay is on again, or a part of the look RaceMenu just
    // loaded is not on the record, the record gets it the way RaceMenu 0.4 leaves it on 1.6.1170: overlay race cleared,
    // the loaded look's parts on (a part of the same type replaced, else added; written into the record's own list,
    // not through TESNPC::ChangeHeadPart, which made the game show the whole vampire head in the 0.7.95 test); then the
    // head is built again.
    // 0.7.130 (item 84): the overlay check below, then, if Actor Builder changed this Actor's head texture set just before
    // RaceMenu's apply (VampireFaceNow), the head built again once, so the face shows the look's tint like the body.
    bool OverlayAfterApply(RE::Actor* actor);
    void AfterRaceMenuApply(RE::Actor* actor)
    {
        const int slot = Slot(actor);
        if (slot < 0) { return; }
        const bool skin = skinRebuild[static_cast<std::size_t>(slot)].exchange(false);
        const bool child = ChildCombat::IsScabChildRace(actor->GetRace());
        const bool wasChild = wasChildLook[static_cast<std::size_t>(slot)].exchange(child);
        if (OverlayAfterApply(actor) || (!skin && !child && !wasChild)) { return; } // the overlay fix already builds the head again
        if (!skin) {
            Log(std::format("Child look slot={}: {} a child race; the head is built again so the face shows this look's skin and not the old one.", slot + 1, child ? "now on" : "just left"));
            RebuildHeadLater(slot, "Child look");
            return;
        }
        Log(std::format("Race skin slot={}: the head texture set changed before RaceMenu's apply; the head is built again so the face and body skin match.", slot + 1));
        RebuildHeadLater(slot, "Race skin");
    }
    // True = it has the head built again.
    bool OverlayAfterApply(RE::Actor* actor)
    {
        if (!OverlayFixOn()) { return false; }
        const int slot = Slot(actor);
        auto* base = slot >= 0 ? actor->GetActorBase() : nullptr;
        if (!base || !OverlayRace(base->race)) { return false; }
        std::string key;
        {
            std::scoped_lock lock(overlayMutex);
            key = std::exchange(lastLoadKey[static_cast<std::size_t>(slot)], std::string());
        }
        auto parts = OwnParts(base);
        std::vector<RE::BGSHeadPart*> missing;
        if (!key.empty()) {
            for (const auto& p : PartsOfPreset(ReadPreset(key))) {
                if (p.part && std::find(parts.begin(), parts.end(), p.part) == parts.end() &&
                    std::find(missing.begin(), missing.end(), p.part) == missing.end()) { missing.push_back(p.part); }
            }
        }
        auto* overlay = HasOverlayRace(base) ? base->originalRace : nullptr;
        if (!overlay && missing.empty()) { return false; }
        Log(std::format("Overlay race slot={}: after RaceMenu's apply of {} on {}: overlay race {}; record parts {}; missing from the look {}.",
            slot + 1, key.empty() ? std::string("(no look noted)") : key, FormText(base->race), FormText(overlay), PartsText(parts), PartsText(missing)));
        ClearOverlayRace(actor, slot, "after RaceMenu's apply");
        if (!missing.empty()) {
            for (auto* part : missing) {
                auto same = std::find_if(parts.begin(), parts.end(), [&](const RE::BGSHeadPart* p) { return TypeOf(p) == TypeOf(part); });
                if (same != parts.end()) { *same = part; } else { parts.push_back(part); }
            }
            if (parts.size() > 127) { parts.resize(127); }
            auto* list = RE::calloc<RE::BGSHeadPart*>(parts.size());
            if (list) {
                std::copy(parts.begin(), parts.end(), list);
                auto* old = base->headParts;
                base->headParts = list;
                base->numHeadParts = static_cast<std::int8_t>(parts.size());
                if (old) { RE::free(old); }
                base->AddChange(RE::TESNPC::ChangeFlags::kFace);
                Log(std::format("Overlay race slot={}: record parts now {}.", slot + 1, PartsText(OwnParts(base))));
            }
        }
        RebuildHeadLater(slot);
        return true;
    }
}
