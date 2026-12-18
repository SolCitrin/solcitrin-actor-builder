#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Presets.h"
#include "PresetsGame.h"
#include "PathText.h"
#include "AtomicFile.h"
#include "PresetMove.h"
#include "AppearancePersistence.h"
#include "VoiceCatalog.h"
#include "Spells.h"
#include "CasingGame.h"
#include "RaceTable.h"
#include <objbase.h>
#include <algorithm>
#include <optional>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <mutex>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

// 0.7.41 NPC presets, game side. Files only under Data/SKSE/Plugins/NPCB/Presets (under MO2 they land in Overwrite).
// Delete never removes anything: the files move to Presets/.deleted/ (the player can move them back).
// 1.1.0-test18: folders are never renamed (PresetMove.h says why), and no loop over a folder can throw.
namespace NPCB::Presets
{
    namespace
    {
        namespace fs = std::filesystem;
        std::mutex fileMutex; // Papyrus (VM thread) writes, the menu (main thread) lists and deletes

        void Log(const std::string& message) { Startup::LogBridge(("[NPCB PRESETS] " + message).c_str()); }

        const fs::path& Root()
        {
            static const fs::path root("Data/SKSE/Plugins/NPCB/Presets");
            return root;
        }

        [[maybe_unused]] bool SnapshotKey(const std::string& key)
        {
            if (key.size() != 38 || key.substr(0, 6) != "NPCB_A") { return false; }
            return std::all_of(key.begin() + 6, key.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
        }
        [[maybe_unused]] bool StarterKey(const std::string& key) { return key.rfind("NPCB_Start_", 0) == 0 && key.size() < 40; }
        fs::path ExportedJslot(const std::string& key) { return fs::path("Data/SKSE/Plugins/CharGen/Exported") / (key + ".jslot"); }
        fs::path ExportedTint(const std::string& key) { return fs::path("Data/Textures/CharGen/Exported") / (key + ".dds"); }

        int SlotOf(RE::Actor* actor)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            for (int slot = 0; slot < 20 && actor && data; ++slot) {
                if (data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") == actor &&
                    data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") == actor->GetActorBase()) { return slot; }
            }
            return -1;
        }

        std::string RaceKeyImpl(RE::Actor* actor)
        {
            const auto* race = actor ? actor->GetRace() : nullptr;
            const auto* file = race ? race->GetFile(0) : nullptr;
            if (!race || !file || _stricmp(std::string(file->GetFilename()).c_str(), "Skyrim.esm") != 0) { return {}; }
            // 0.7.95: the 20 keys of the shared race table (the ten vampire races too, e.g. "NordVampire").
            return RaceTable::KeyOf(race->GetLocalFormID());
        }

        std::string NowImpl()
        {
            const auto raw = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
            std::tm local{};
            localtime_s(&local, &raw);
            char buffer[32]{};
            std::strftime(buffer, sizeof buffer, "%Y-%m-%d %H:%M", &local);
            return buffer;
        }

        std::optional<Preset> ReadFolder(const fs::path& folder)
        {
            std::ifstream stream(folder / "preset.txt", std::ios::binary);
            if (!stream) { return std::nullopt; }
            const std::string text((std::istreambuf_iterator<char>(stream)), {});
            if (text.size() > 256 * 1024) { return std::nullopt; }
            auto preset = Parse(text);
            if (preset) {
                preset->id = PathText(folder.filename());
                // 0.7.57: the file holds the right spelling of both names (Papyrus may hand them back in another case).
                Casing::Remember(preset->name);
                Casing::Remember(preset->npcName);
            }
            return preset;
        }

        // The folder of an existing preset with this id (case-insensitive), or the new folder path.
        fs::path FolderFor(const std::string& id, bool& exists)
        {
            std::error_code error;
            exists = false;
            if (fs::is_directory(Root(), error)) {
                fs::directory_iterator it(Root(), error);
                for (const fs::directory_iterator end; !error && it != end; it.increment(error)) {
                    std::error_code entryError;
                    if (it->is_directory(entryError) && SameId(PathText(it->path().filename()), id)) { exists = true; return it->path(); }
                }
            }
            return Root() / PathFrom(id);
        }

        std::string NewSnapshotKey()
        {
            GUID guid{};
            if (FAILED(CoCreateGuid(&guid))) { return {}; }
            std::string key = "NPCB_A";
            const auto* bytes = reinterpret_cast<const unsigned char*>(&guid);
            for (std::size_t i = 0; i < sizeof(guid); ++i) { key += std::format("{:02x}", bytes[i]); }
            return key;
        }

        bool CopyPresetFile(const fs::path& from, const fs::path& to, bool overwrite)
        {
            std::error_code error;
            const auto size = fs::file_size(from, error);
            if (error || size < 32 || size > 64ull * 1024 * 1024) { return false; }
            fs::create_directories(to.parent_path(), error);
            fs::copy_file(from, to, overwrite ? fs::copy_options::overwrite_existing : fs::copy_options::none, error);
            return !error;
        }

        // ---- Papyrus natives (NPCBAppearance), VM thread: reads of forms only, files under fileMutex ----

        // Writes the preset for this NPCB NPC. Returns the result line ("Saved preset ..." on success).
        // 0.7.56 (user 2026-11-14: NPA is the source of looks): no face any more, always face=none; `key` (the 0.7.41
        // face snapshot) is ignored and kept only so the Papyrus signature stays the same.
        std::string SavePreset(RE::StaticFunctionTag*, std::string name, RE::Actor* actor, std::string key,
            std::int32_t protection, std::vector<std::int32_t> personality, bool follower, bool marriage, std::int32_t rank)
        {
            (void)key;
            const int slot = SlotOf(actor);
            if (slot < 0 || !ValidName(name)) { return "Preset name or NPC invalid. Nothing saved."; }
            Preset p;
            p.name = name;
            const char* shown = actor->GetDisplayFullName();
            p.npcName = shown && *shown ? shown : "";
            p.sex = Appearance::IsFemale(slot) ? "Female" : "Male";
            p.race = RaceKeyImpl(actor);
            if (p.race.empty()) { return p.npcName + " has a race Actor Builder cannot save. Nothing saved."; }
            p.voice = Appearance::VoiceKey(slot);
            p.cls = Appearance::ClassKey(slot);
            p.style = Appearance::CombatStyleKey(slot);
            p.face = "none";
            p.saved = NowImpl();
            p.source = "NPCB|" + std::to_string(slot); // 0.7.43 Load page Source column
            if (RaceTable::FaceOptionalKey(p.race)) { p.vampireFace = Appearance::VampireFaceOn(slot) ? "removed" : "game"; } // 0.7.101
            p.protection = protection >= 1 && protection <= 3 ? protection : 1;
            if (personality.size() == 4) {
                p.aggression = std::clamp(personality[0], 0, 3); p.confidence = std::clamp(personality[1], 0, 4);
                p.morality = std::clamp(personality[2], 0, 3); p.assistance = std::clamp(personality[3], 0, 2);
            }
            p.follower = follower; p.marriage = marriage; p.rank = std::clamp(rank, -4, 4);
            if (Voices::IsChildKey(p.voice)) { p.marriage = false; p.rank = std::min(p.rank, 3); } // 1.1.0-test19 (item 130)
            for (auto formID : Spells::TaughtSpellIDs(slot)) {
                auto* spell = RE::TESForm::LookupByID<RE::SpellItem>(formID);
                const auto* file = spell ? spell->GetFile(0) : nullptr;
                if (!spell || !file) { continue; }
                const std::uint32_t local = spell->GetLocalFormID();
                const char* spellName = spell->GetName();
                std::string label = spellName && *spellName ? spellName : std::format("{:08X}", formID);
                for (auto& c : label) { if (static_cast<unsigned char>(c) < 32 || c == '|') { c = ' '; } }
                p.spells.push_back({std::string(file->GetFilename()), local, label});
            }
            std::scoped_lock lock(fileMutex);
            bool exists = false;
            const auto folder = FolderFor(IdFor(name), exists);
            std::error_code error;
            fs::create_directories(folder, error);
            if (error) { return "The preset folder could not be created. Nothing saved."; }
            // Replacing a 0.7.41-0.7.55 preset: its old face files would only confuse; they go (the preset text is
            // rewritten anyway).
            fs::remove(folder / "face.jslot", error);
            fs::remove(folder / "face.dds", error);
            {
                std::ofstream out(folder / "preset.txt", std::ios::binary | std::ios::trunc);
                out << Serialize(p);
                if (!out) { return "The preset file could not be written. Nothing saved."; }
            }
            Log(std::format("Saved '{}' from slot {} into {} ({} spells, face {}).", name, slot + 1, PathText(folder), p.spells.size(), p.face));
            return std::format("{} saved as preset \"{}\"{}.", p.npcName, name, exists ? " (replaced the old one)" : "");
        }

        std::optional<Preset> Load(const std::string& id)
        {
            if (!ValidId(id)) { return std::nullopt; }
            std::scoped_lock lock(fileMutex);
            bool exists = false;
            const auto folder = FolderFor(id, exists);
            return exists ? ReadFolder(folder) : std::nullopt;
        }

        // [0 name, 1 npcName, 2 sex, 3 race, 4 voice, 5 class, 6 style, 7 face, 8 protection, 9-12 personality,
        //  13 follower, 14 marriage, 15 rank, 16 spells not available]; empty when the preset cannot be read.
        std::vector<std::string> PresetFields(RE::StaticFunctionTag*, std::string presetId)
        {
            const auto p = Load(presetId);
            if (!p) { return {}; }
            auto* data = RE::TESDataHandler::GetSingleton();
            int missing = 0;
            for (const auto& s : p->spells) {
                if (!data || !data->LookupForm<RE::SpellItem>(s.local, s.plugin)) { ++missing; }
            }
            return {p->name, p->npcName, p->sex, p->race, p->voice, p->cls, p->style, p->face, std::to_string(p->protection),
                std::to_string(p->aggression), std::to_string(p->confidence), std::to_string(p->morality), std::to_string(p->assistance),
                p->follower ? "1" : "0", p->marriage ? "1" : "0", std::to_string(p->rank), std::to_string(missing)};
        }

        std::vector<RE::SpellItem*> PresetSpells(RE::StaticFunctionTag*, std::string presetId)
        {
            std::vector<RE::SpellItem*> spells;
            const auto p = Load(presetId);
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!p || !data) { return spells; }
            for (const auto& s : p->spells) {
                if (auto* spell = data->LookupForm<RE::SpellItem>(s.local, s.plugin)) { spells.push_back(spell); }
                else { Log(std::format("Preset '{}': spell {} ({}|{:06X}) not in this load order; skipped.", p->name, s.name, s.plugin, s.local)); }
            }
            return spells;
        }

        // Copies the preset's face into a NEW immutable snapshot key (CharGen/Exported), like a capture, so saves keep
        // working when the preset is later replaced or deleted. "" when the preset has no face files.
        std::string PresetImportFace(RE::StaticFunctionTag*, std::string id, RE::Actor* actor)
        {
            if (SlotOf(actor) < 0 || !ValidId(id)) { return ""; }
            std::scoped_lock lock(fileMutex);
            bool exists = false;
            const auto folder = FolderFor(id, exists);
            const auto key = NewSnapshotKey();
            if (!exists || key.empty()) { return ""; }
            if (!CopyPresetFile(folder / "face.jslot", ExportedJslot(key), false) || !CopyPresetFile(folder / "face.dds", ExportedTint(key), false)) {
                Log(std::format("Preset '{}': face files could not be copied to {}.", id, key));
                return "";
            }
            Log(std::format("Preset '{}': face imported as {}.", id, key));
            return key;
        }

        bool Register(RE::BSScript::IVirtualMachine* vm)
        {
            if (!vm) { return false; }
            vm->RegisterFunction("SavePreset", "NPCBAppearance", SavePreset);
            vm->RegisterFunction("PresetFields", "NPCBAppearance", PresetFields);
            vm->RegisterFunction("PresetSpells", "NPCBAppearance", PresetSpells);
            vm->RegisterFunction("PresetImportFace", "NPCBAppearance", PresetImportFace);
            return true;
        }
    }

    void Initialize()
    {
        if (const auto* papyrus = SKSE::GetPapyrusInterface()) { papyrus->Register(Register); }
    }

    std::string ListJson()
    {
        std::vector<Preset> presets;
        {
            std::scoped_lock lock(fileMutex);
            std::error_code error;
            if (fs::is_directory(Root(), error)) {
                fs::directory_iterator it(Root(), error);
                for (const fs::directory_iterator end; !error && it != end; it.increment(error)) {
                    std::error_code entryError;
                    const auto name = PathText(it->path().filename());
                    if (!it->is_directory(entryError) || name.empty() || name[0] == '.') { continue; }
                    if (auto p = ReadFolder(it->path())) { presets.push_back(std::move(*p)); }
                }
            }
        }
        return Presets::ListJson(std::move(presets));
    }

    std::string Delete(const std::string& id)
    {
        if (!ValidId(id)) { return "Preset request was malformed. Nothing removed."; }
        std::scoped_lock lock(fileMutex);
        bool exists = false;
        const auto folder = FolderFor(id, exists);
        const auto preset = exists ? ReadFolder(folder) : std::nullopt;
        if (!exists) { return "That preset no longer exists. Nothing removed."; }
        std::error_code error;
        const auto bin = Root() / ".deleted";
        auto target = bin / folder.filename().concat(" " + NowImpl().substr(0, 10));
        for (int n = 2; fs::exists(target, error) && n < 1000; ++n) {
            target = bin / folder.filename().concat(" " + NowImpl().substr(0, 10) + " (" + std::to_string(n) + ")");
        }
        const auto moved = PresetMove::MoveFolder(folder, target);
        if (!moved.ok) {
            Log("Delete failed: " + PathText(folder) + " -> " + PathText(target) + ": " + moved.detail);
            return "Preset \"" + (preset ? preset->name : id) + "\" could not be deleted. It is still in the list. Nothing removed (NPCBMenu.log says why).";
        }
        Log("Deleted preset folder moved to " + PathText(target) + (moved.detail.empty() ? "." : ": " + moved.detail));
        return "Preset \"" + (preset ? preset->name : id) + "\" deleted (kept in SKSE/Plugins/NPCB/Presets/.deleted in case you want it back).";
    }

    bool Exists(const std::string& id)
    {
        if (!ValidId(id)) { return false; }
        std::scoped_lock lock(fileMutex);
        bool exists = false;
        FolderFor(id, exists);
        return exists;
    }

    std::string RaceKey(RE::Actor* actor) { return RaceKeyImpl(actor); }
    std::string Now() { return NowImpl(); }

    // 0.7.43 Rename preset (menu stays open): new name line, folder moved to the new name's id. Refused when another
    // preset already has that id.
    std::string Rename(const std::string& id, const std::string& name)
    {
        if (!ValidId(id)) { return "Preset request was malformed. Nothing renamed."; }
        if (!ValidName(name)) { return "Preset name must contain 1–64 UTF-8 bytes, with no control characters or blank-only text. Nothing renamed."; }
        std::scoped_lock lock(fileMutex);
        bool exists = false;
        const auto folder = FolderFor(id, exists);
        auto preset = exists ? ReadFolder(folder) : std::nullopt;
        if (!preset) { return "That preset no longer exists or cannot be read. Nothing renamed."; }
        const auto oldName = preset->name;
        const auto newId = IdFor(name);
        bool taken = false;
        auto target = FolderFor(newId, taken);
        const bool sameFolder = taken && SameId(PathText(target.filename()), PathText(folder.filename()));
        std::error_code error;
        // A folder without preset.txt is not a preset (the list does not show it either). Only an empty one is taken away.
        if (taken && !sameFolder && !fs::exists(target / "preset.txt", error) && fs::remove(target, error)) { taken = false; target = Root() / newId; }
        if (taken && !sameFolder) {
            return "A preset named like \"" + name + "\" already exists. Nothing renamed.";
        }
        preset->name = name;
        const auto text = Serialize(*preset);
        if (!taken) {
            const auto moved = PresetMove::MoveFolder(folder, target, &text); // writes the new name in the new folder
            if (!moved.ok) {
                Log("Rename failed: " + PathText(folder) + " -> " + PathText(target) + ": " + moved.detail);
                return "Preset \"" + oldName + "\" could not be renamed. Nothing renamed (NPCBMenu.log says why).";
            }
            if (!moved.detail.empty()) { Log("Rename: " + moved.detail); }
        } else {
            target = folder; // same id (e.g. only the case or a symbol changed): keep the folder
            // 1.1.0-test18: replaced in one step; a failed write leaves the old text as it was.
            if (!AtomicFile::Write(target / "preset.txt", text)) {
                Log("Rename failed: " + PathText(target) + ": preset.txt could not be written.");
                return "Preset \"" + oldName + "\" could not be renamed. Nothing renamed (NPCBMenu.log says why).";
            }
        }
        Log("Renamed preset '" + oldName + "' to '" + name + "' (" + PathText(target) + ").");
        return "Preset \"" + oldName + "\" renamed to \"" + name + "\".";
    }

    // 0.7.43 Copy NPC: writes a captured preset (face=none, no face files). The name gets " (2)", " (3)"... when taken.
    std::string SaveCaptured(Preset p, const std::function<std::string(int)>& nameFor)
    {
        std::scoped_lock lock(fileMutex);
        bool exists = true;
        fs::path folder;
        for (int n = 1; exists && n < 100; ++n) {
            p.name = nameFor(n);
            if (!ValidName(p.name)) { return "The preset name could not be made. Nothing saved."; }
            folder = FolderFor(IdFor(p.name), exists);
        }
        if (exists) { return "Too many presets with that name. Nothing saved."; }
        std::error_code error;
        fs::create_directories(folder, error);
        if (error) { return "The preset folder could not be created. Nothing saved."; }
        {
            std::ofstream out(folder / "preset.txt", std::ios::binary | std::ios::trunc);
            out << Serialize(p);
            if (!out) { return "The preset file could not be written. Nothing saved."; }
        }
        Log(std::format("Captured '{}' as '{}' into {} ({} spells, source {}).", p.npcName, p.name, PathText(folder), p.spells.size(), p.source));
        return p.npcName + " captured as preset \"" + p.name + "\". Load it from an NPC page: Load NPC.";
    }

    std::string SexOf(const std::string& id)
    {
        const auto p = Load(id);
        return p ? p->sex : std::string{};
    }

    std::string NpcNameOf(const std::string& id)
    {
        const auto p = Load(id);
        return p ? p->npcName : std::string{};
    }

    int VampireFaceOf(const std::string& id)
    {
        const auto p = Load(id);
        if (!p || !RaceTable::FaceOptionalKey(p->race)) { return -1; }
        return p->vampireFace == "removed" ? 1 : 0;
    }

}
