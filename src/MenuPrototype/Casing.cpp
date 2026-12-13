#include "ActorLabel.h"
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Casing.h"
#include "CasingGame.h"
#include "Looks.h"
#include "LookFingerprint.h"
#include "AppearancePersistence.h"
#include "RaceTable.h"
#include "VampireExtras.h"
#include "ChildCombat.h" // 1.0.1-test7
#include <array>
#include <cstring>
#include <format>
#include <mutex>
#include <vector>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

// 0.7.57 name casing, game side. See Casing.h.
namespace NPCB::Casing
{
    namespace
    {
        std::mutex mutex;
        std::vector<std::string> races, remembered;
        // 0.7.75: the name Actor Builder last gave each Actor (rename, Load NPC), exactly as typed. Kept in the SKSE
        // co-save, because the save game stores the name as text and the game's string table may hand it back in
        // another case when the save loads.
        std::array<std::string, 20> wantedNames;
        constexpr std::uint32_t kCosaveID = 'NPCB', kNameRecord = 'NAME', kNameVersion = 1;

        void Log(const std::string& message) { Startup::LogBridge(("[NPCB NAME] " + message).c_str()); }

        RE::Actor* Slot(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && slot >= 0 && slot < 20 ? data->LookupForm<RE::Actor>(static_cast<RE::FormID>(0x900 + slot), "NPCBuilder.esp") : nullptr;
        }

        std::string LiveName(RE::Actor* actor)
        {
            const char* name = actor ? actor->GetDisplayFullName() : nullptr;
            return name ? name : "";
        }

        bool Exact(const RE::BSFixedString& text, const std::string& wanted)
        {
            return text.c_str() && std::strcmp(text.c_str(), wanted.c_str()) == 0;
        }

        // 0.7.75 (full LoreRim batch 3, row 31): the game's shared string table is case-insensitive, so making a string
        // from "Delphine" hands back whatever spelling it met first ("delphine" in LoreRim), from Papyrus and from C++
        // alike. A record that already spells the name exactly (the vanilla NPC Delphine) holds the right entry: reuse
        // it. Main thread. Empty if nothing in the game spells it exactly.
        RE::BSFixedString ExactSpelling(const std::string& wanted)
        {
            RE::BSFixedString direct(wanted.c_str());
            if (Exact(direct, wanted)) { return direct; }
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return {}; }
            for (auto* npc : data->GetFormArray<RE::TESNPC>()) {
                if (npc && Exact(npc->fullName, wanted)) { return npc->fullName; }
            }
            const auto& [map, lock] = RE::TESForm::GetAllForms();
            [[maybe_unused]] const RE::BSReadLockGuard guard{ lock.get() };
            if (!map) { return {}; }
            for (const auto& [id, form] : *map) {
                const auto* full = form ? form->As<RE::TESFullName>() : nullptr;
                if (full && Exact(full->fullName, wanted)) { return full->fullName; }
            }
            return {};
        }

        // Main thread. Puts the exact spelling into the name Actor Builder already gave this NPC (its custom display
        // name); never adds a name of its own. `why` goes to the log.
        void Respell(int slot, const std::string& wanted, const char* why)
        {
            auto* actor = Slot(slot);
            const auto got = LiveName(actor);
            if (!actor || wanted.empty() || got == wanted) { return; }
            if (!CaseOnlyDiffers(wanted, got)) {
                // Renamed or reset since: forget the old name.
                std::scoped_lock lock(mutex);
                if (wantedNames[static_cast<std::size_t>(slot)] == wanted) { wantedNames[static_cast<std::size_t>(slot)].clear(); }
                return;
            }
            auto* text = actor->extraList.GetByType<RE::ExtraTextDisplayData>();
            if (!text || text->displayNameText) {
                Log(std::format("{} ({}): name \"{}\" is not Actor Builder's own name; spelling left alone.", ActorLabel(slot), why, got));
                return;
            }
            // 0.7.77 (the vanilla test setup 2026-11-20: "Zorbex" became an empty name): an empty BSFixedString's c_str() is
            // "" (never null), so test empty() and the exact text; and put the old name back if the new one is not exact.
            const auto exact = ExactSpelling(wanted);
            if (exact.empty() || !Exact(exact, wanted)) {
                Log(std::format("{} ({}): the game spells \"{}\" only as \"{}\"; nothing in the game holds the spelling \"{}\", so it stays.",
                    ActorLabel(slot), why, wanted, got, wanted));
                return;
            }
            const RE::BSFixedString before = text->displayName;
            const auto beforeLength = text->customNameLength;
            text->displayName = exact;
            text->customNameLength = static_cast<std::uint16_t>(exact.length());
            text->ownerInstance = RE::ExtraTextDisplayData::DisplayDataType::kCustomName;
            text->temperFactor = 1.0F;
            const auto now = LiveName(actor);
            if (now != wanted) {
                text->displayName = before;
                text->customNameLength = beforeLength;
            }
            Log(std::format("{} ({}): name spelling set in the DLL: \"{}\" -> \"{}\" ({}).", ActorLabel(slot), why, got, now,
                now == wanted ? "kept exactly" : "NOT kept; old name put back"));
        }

        void Save(SKSE::SerializationInterface* intfc)
        {
            std::array<std::string, 20> names;
            {
                std::scoped_lock lock(mutex);
                names = wantedNames;
            }
            if (!intfc->OpenRecord(kNameRecord, kNameVersion)) { return; }
            for (const auto& name : names) {
                const auto length = static_cast<std::uint32_t>(std::min<std::size_t>(name.size(), 256));
                intfc->WriteRecordData(length);
                if (length) { intfc->WriteRecordData(name.data(), length); }
            }
            Looks::Save(intfc); // 0.7.81: one co-save callback set per plugin, shared
            Appearance::SaveEyes(intfc); // 0.7.95: own eyes of Actors on vampire races
            VampireExtras::Save(intfc); // 0.7.96: slots watched for a left-behind sun penalty
            Appearance::SaveVampireFace(intfc); // 0.7.101: Remove the vampire face
            ChildCombat::Save(intfc); // 1.0.1-test7: "Child can fight"
        }

        void Load(SKSE::SerializationInterface* intfc)
        {
            std::array<std::string, 20> names;
            std::uint32_t type = 0, version = 0, length = 0;
            while (intfc->GetNextRecordInfo(type, version, length)) {
                if (type == Looks::kRecord) { Looks::LoadRecord(intfc, version, length); continue; } // 0.7.81
                if (type == Looks::kOriginalRecord) { Looks::LoadOriginalRecord(intfc, version, length); continue; } // 0.7.82
                if (type == Appearance::kEyesRecord) { Appearance::LoadEyes(intfc, version); continue; } // 0.7.95
                if (type == VampireExtras::kSunRecord) { VampireExtras::LoadRecord(intfc, version, length); continue; } // 0.7.96
                if (type == Appearance::kFaceRecord) { Appearance::LoadVampireFace(intfc, version); continue; } // 0.7.101
                if (ChildCombat::LoadRecord(intfc, type, version)) { continue; } // 1.0.1-test7
                if (type != kNameRecord || version != kNameVersion) { continue; }
                for (auto& name : names) {
                    std::uint32_t size = 0;
                    if (intfc->ReadRecordData(size) != sizeof(size) || size > 256) { break; }
                    name.resize(size);
                    if (size && intfc->ReadRecordData(name.data(), size) != size) { name.clear(); break; }
                }
            }
            std::scoped_lock lock(mutex);
            wantedNames = names;
        }

        void Revert(SKSE::SerializationInterface*)
        {
            Looks::Revert(); // 0.7.81
            Appearance::RevertEyes(); // 0.7.95
            VampireExtras::Revert(); // 0.7.96
            Appearance::RevertVampireFace(); // 0.7.101
            ChildCombat::Revert(); // 1.0.1-test7
            std::scoped_lock lock(mutex);
            for (auto& name : wantedNames) { name.clear(); }
        }
    }

    void Initialize()
    {
        if (const auto* serialization = SKSE::GetSerializationInterface()) {
            serialization->SetUniqueID(kCosaveID);
            serialization->SetSaveCallback(Save);
            serialization->SetLoadCallback(Load);
            serialization->SetRevertCallback(Revert);
        }
    }

    void Loaded()
    {
        auto* tasks = SKSE::GetTaskInterface();
        if (!tasks) { return; }
        tasks->AddTask([] {
            std::array<std::string, 20> names;
            {
                std::scoped_lock lock(mutex);
                names = wantedNames;
            }
            for (int slot = 0; slot < 20; ++slot) {
                if (!names[static_cast<std::size_t>(slot)].empty()) { Respell(slot, names[static_cast<std::size_t>(slot)], "save loaded"); }
            }
        });
    }

    void DataLoaded()
    {
        std::vector<std::string> found;
        if (auto* data = RE::TESDataHandler::GetSingleton()) {
            for (RE::FormID id = 0x13740; id <= 0x13749; ++id) {
                const auto* race = data->LookupForm<RE::TESRace>(id, "Skyrim.esm");
                const char* name = race ? race->GetFullName() : nullptr;
                if (name && *name) {
                    found.emplace_back(name);
                    // 0.7.95: "Dark Elf vampire" as Actor Builder words a vampire race (longer names win in Fix).
                    found.push_back(RaceTable::Label(RaceTable::VampireOf(id), name));
                }
            }
        }
        std::string list;
        for (const auto& r : found) { list += (list.empty() ? "" : ", ") + r; }
        Log("Race names as the game records spell them: " + list + ".");
        std::scoped_lock lock(mutex);
        races = std::move(found);
    }

    void Remember(const std::string& name)
    {
        if (name.size() < 2 || name.size() > 128) { return; }
        std::scoped_lock lock(mutex);
        for (const auto& known : remembered) { if (known == name) { return; } }
        if (remembered.size() >= 400) { remembered.erase(remembered.begin()); }
        remembered.push_back(name);
    }

    void Expect(int slot, const std::string& wanted)
    {
        Remember(wanted);
        if (wanted.empty() || slot < 0 || slot >= 20) { return; }
        std::scoped_lock lock(mutex);
        wantedNames[static_cast<std::size_t>(slot)] = wanted;
    }

    std::string FixNow(std::string_view text)
    {
        std::vector<std::string> names, live;
        for (int slot = 0; slot < 20; ++slot) { live.push_back(LiveName(Slot(slot))); }
        {
            std::scoped_lock lock(mutex);
            // 0.7.75: the spelling Actor Builder gave an NPC comes first (the DLL puts it back right after a rename).
            for (std::size_t slot = 0; slot < 20; ++slot) {
                if (!wantedNames[slot].empty() && Detail::SameNoCase(wantedNames[slot], live[slot])) { names.push_back(wantedNames[slot]); }
            }
        }
        for (auto& name : live) { if (!name.empty()) { names.push_back(std::move(name)); } }
        {
            std::scoped_lock lock(mutex);
            names.insert(names.end(), races.begin(), races.end());
            names.insert(names.end(), remembered.begin(), remembered.end());
        }
        auto fixed = Fix(text, std::move(names));
        if (fixed != text) { Log(std::format("Spelling corrected in a message: \"{}\" -> \"{}\".", text, fixed)); }
        return fixed;
    }

    std::string CheckName(int slot, const std::string& wanted)
    {
        auto* actor = Slot(slot);
        auto got = LiveName(actor);
        Remember(wanted);
        if (actor && !wanted.empty() && slot >= 0 && slot < 20) {
            std::scoped_lock lock(mutex);
            wantedNames[static_cast<std::size_t>(slot)] = wanted;
        }
        if (!actor || wanted.empty() || got == wanted) {
            if (actor && !wanted.empty()) { Log(std::format("{}: name \"{}\" kept exactly.", ActorLabel(slot), got)); }
            return got;
        }
        if (!CaseOnlyDiffers(wanted, got)) {
            Log(std::format("{}: name is \"{}\", not \"{}\" (not only casing; left alone).", ActorLabel(slot), got, wanted));
            return got;
        }
        Log(std::format("{}: the game's string table changed \"{}\" into \"{}\"; the DLL puts the spelling back.", ActorLabel(slot), wanted, got));
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([slot, wanted] { Respell(slot, wanted, "after rename"); });
        }
        return got;
    }
}
