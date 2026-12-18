#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Behaviour.h"
#include "PrismaProtocol.h"
#include "StartupState.h"
#include "NotificationLog.h"
#include "RosterState.h"
#include "CasingGame.h"
#include <array>
#include <atomic>
#include <format>
#include <string>
#include <vector>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::Behaviour
{
    namespace
    {
        void Log(const std::string& message) { Startup::LogBridge(("[NPCB BEHAVIOUR] " + message).c_str()); }

        constexpr std::array<RE::ActorValue, 4> personality{
            RE::ActorValue::kAggression, RE::ActorValue::kConfidence, RE::ActorValue::kMorality, RE::ActorValue::kAssistance};

        struct Original
        {
            std::array<int, 4> values{1, 3, 0, 2};
            bool essential = false, protectedFlag = false;
            std::string file;
        };
        std::array<Original, 20> originals{};
        std::atomic<bool> recorded{false};

        RE::TESNPC* SlotBase(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            return slot >= 0 && slot < 20 && data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
        }

        RE::Actor* SlotActor(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (slot < 0 || slot >= 20 || !data) { return nullptr; }
            auto* actor = data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp");
            auto* base = SlotBase(slot);
            return actor && base && actor->GetActorBase() == base ? actor : nullptr;
        }

        int SlotOf(const RE::Actor* actor)
        {
            for (int slot = 0; slot < 20 && actor; ++slot) {
                if (SlotActor(slot) == actor) { return slot; }
            }
            return -1;
        }

        std::string FileName(const RE::TESForm* form)
        {
            const auto* file = form ? form->GetFile(0) : nullptr;
            return file ? std::string(file->GetFilename()) : std::string("a runtime-created quest");
        }

        std::string QuestName(const RE::TESQuest* quest)
        {
            if (!quest) { return "unknown quest"; }
            const char* id = quest->GetFormEditorID();
            if (id && *id) { return id; }
            const char* name = quest->GetName();
            return name && *name ? std::string(name) : std::format("{:08X}", quest->GetFormID());
        }

        struct AliasEntry
        {
            std::string plugin, quest, flag;
        };

        std::vector<AliasEntry> Aliases(RE::Actor* actor)
        {
            std::vector<AliasEntry> result;
            auto* extra = actor ? actor->extraList.GetByType<RE::ExtraAliasInstanceArray>() : nullptr;
            if (!extra) { return result; }
            RE::BSReadLockGuard guard(extra->lock);
            for (const auto* instance : extra->aliases) {
                if (!instance || !instance->alias) { continue; }
                const auto* alias = instance->alias;
                const auto* quest = instance->quest ? instance->quest : alias->owningQuest;
                const char* flag = alias->IsEssential() ? "essential" : alias->IsProtected() ? "protected" : "";
                result.push_back({FileName(quest), QuestName(quest), flag});
            }
            return result;
        }

        bool InCurrentFollowerFaction(RE::Actor* actor)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* faction = data ? data->LookupForm<RE::TESFaction>(0x5C84E, "Skyrim.esm") : nullptr;
            return actor && faction && actor->IsInFaction(faction) && actor->GetFactionRank(faction, false) >= 0;
        }

        bool SffLoaded()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            return data && data->LookupModByName("Simple Follower Framework.esp");
        }

        // Papyrus: the plugin's own personality values for this NPCB actor (empty for any other actor).
        std::vector<std::int32_t> OriginalPersonality(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            const int slot = SlotOf(actor);
            if (slot < 0 || !recorded.load()) { return {}; }
            return {originals[slot].values.begin(), originals[slot].values.end()};
        }

        // Papyrus: every reason this actor is essential/protected apart from NPCB's own aliases,
        // in words, "" when NPCB is the only source. Used in the controller's result line.
        RE::BSFixedString OtherEssentialSources(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            if (!actor) { return ""; }
            std::string text;
            auto add = [&](const std::string& part) { text += (text.empty() ? "" : "; ") + part; };
            for (const auto& alias : Aliases(actor)) {
                if (!alias.flag.empty() && alias.plugin != "NPCBuilder.esp") {
                    add(std::format("{} ({} alias of quest {})", alias.plugin, alias.flag, alias.quest));
                }
            }
            const int slot = SlotOf(actor);
            auto* base = actor->GetActorBase();
            if (base && (base->IsEssential() || base->IsProtected())) {
                const bool fromRecord = slot >= 0 && recorded.load() &&
                    (originals[slot].essential == base->IsEssential() && originals[slot].protectedFlag == base->IsProtected());
                if (fromRecord) {
                    add(std::format("the base record ({})", slot >= 0 ? originals[slot].file : "?"));
                } else if (SffLoaded() && InCurrentFollowerFaction(actor) && base->IsEssential()) {
                    add("Simple Follower Framework (follower essential, while following)");
                } else {
                    add("the base record flag, set in game (an older Actor Builder version, a mod or the console)");
                }
            }
            return text;
        }

        // Papyrus: -1 cannot tell, 0 no leftover, 1 this NPCB base keeps an essential flag its plugin record does not
        // have and no follower framework holds (see LeftoverEssentialVerdict). The controller clears it.
        std::int32_t LeftoverBaseEssential(RE::StaticFunctionTag*, RE::Actor* actor)
        {
            const int slot = SlotOf(actor);
            auto* base = actor ? actor->GetActorBase() : nullptr;
            const bool sffFollower = actor && SffLoaded() && InCurrentFollowerFaction(actor);
            const int verdict = LeftoverEssentialVerdict(slot >= 0 && base, recorded.load(), base && base->IsEssential(),
                slot >= 0 && originals[slot].essential, sffFollower);
            Log(std::format("Slot {} leftover base essential check: {} (base essential {}, record essential {}, SFF follower {}).",
                slot + 1, verdict, base && base->IsEssential(), slot >= 0 && originals[slot].essential, sffFollower));
            return verdict;
        }

        // 0.7.37 Papyrus: Actor Builder's top-left game messages go to the notification log too.
        void LogNotification(RE::StaticFunctionTag*, RE::BSFixedString text)
        {
            NotificationLog::Add(Casing::FixNow(text.c_str() ? std::string_view(text.c_str()) : std::string_view()));
        }

        // 0.7.57 (controller 0.3.46): NPCBMenuBridge.Notify shows its top-left message through here, so the names in it
        // get their right spelling back first (Papyrus strings take the game string table's casing).
        void ShowNotification(RE::StaticFunctionTag*, RE::BSFixedString text)
        {
            const auto fixed = Casing::FixNow(text.c_str() ? std::string_view(text.c_str()) : std::string_view());
            RE::SendHUDMessage::ShowHUDMessage(fixed.c_str());
        }

        bool Register(RE::BSScript::IVirtualMachine* vm)
        {
            if (!vm) { return false; }
            vm->RegisterFunction("OriginalPersonality", "NPCBAppearance", OriginalPersonality);
            vm->RegisterFunction("OtherEssentialSources", "NPCBAppearance", OtherEssentialSources);
            vm->RegisterFunction("LeftoverBaseEssential", "NPCBAppearance", LeftoverBaseEssential);
            vm->RegisterFunction("LogNotification", "NPCBAppearance", LogNotification);
            vm->RegisterFunction("ShowNotification", "NPCBAppearance", ShowNotification);
            return true;
        }

        class RestoreResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            void operator()(RE::BSScript::Variable value) override
            {
                Log(value.IsString() ? std::string(value.GetString()) : "Behaviour restoration returned no result.");
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        };
    }

    void Initialize()
    {
        if (const auto* papyrus = SKSE::GetPapyrusInterface()) { papyrus->Register(Register); }
    }

    void DataLoaded()
    {
        int found = 0;
        for (int slot = 0; slot < 20; ++slot) {
            auto* base = SlotBase(slot);
            if (!base) { continue; }
            auto& original = originals[slot];
            for (std::size_t i = 0; i < personality.size(); ++i) {
                original.values[i] = static_cast<int>(base->GetBaseActorValue(personality[i]));
            }
            original.essential = base->IsEssential();
            original.protectedFlag = base->IsProtected();
            const auto* last = base->GetDescriptionOwnerFile();
            original.file = last ? std::string(last->GetFilename()) : "NPCBuilder.esp";
            ++found;
        }
        recorded.store(found == 20);
        const auto& first = originals[0];
        Log(std::format("Recorded plugin behaviour for {} bases (slot 1: aggression {}, confidence {}, morality {}, assistance {}, essential {}, protected {}, from {}).",
            found, first.values[0], first.values[1], first.values[2], first.values[3], first.essential, first.protectedFlag, first.file));
    }

    void Loaded(bool success)
    {
        if (!success) { return; }
        const auto token = Startup::generation.load();
        if (auto* tasks = SKSE::GetTaskInterface()) {
            tasks->AddTask([token] {
                if (token != Startup::generation.load()) { return; }
                auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
                RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new RestoreResult());
                if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "RestoreBehaviourOnLoad", RE::MakeFunctionArguments(), callback)) {
                    Log("Behaviour restoration dispatch failed; NPCB essential/protected choices are not re-checked this session.");
                }
            });
        }
    }

    std::string SlotJson(int slot)
    {
        auto* actor = SlotActor(slot);
        auto* base = actor ? actor->GetActorBase() : nullptr;
        if (!actor || !base || !recorded.load()) { return "null"; }
        auto flag = [](bool value) { return value ? std::string("1") : std::string("0"); };
        const auto& original = originals[slot];
        std::string json = "{\"dead\":" + flag(actor->IsDead()) + ",\"essential\":" + flag(actor->IsEssential()) +
            ",\"protected\":" + flag(actor->IsProtected()) + ",\"baseEssential\":" + flag(base->IsEssential()) +
            ",\"baseProtected\":" + flag(base->IsProtected()) + ",\"recordEssential\":" + flag(original.essential) +
            ",\"recordProtected\":" + flag(original.protectedFlag) + ",\"recordFile\":" + Prisma::Protocol::Quote(original.file) +
            ",\"follower\":" + flag(InCurrentFollowerFaction(actor)) + ",\"sff\":" + flag(SffLoaded()) + ",\"aliases\":[";
        bool first = true;
        for (const auto& alias : Aliases(actor)) {
            if (!first) { json += ','; }
            first = false;
            json += '[' + Prisma::Protocol::Quote(alias.plugin) + ',' + Prisma::Protocol::Quote(alias.quest) + ',' + Prisma::Protocol::Quote(alias.flag) + ']';
        }
        json += "],\"av\":[";
        auto* values = actor->AsActorValueOwner();
        for (std::size_t i = 0; i < personality.size(); ++i) {
            if (i) { json += ','; }
            json += std::to_string(values ? static_cast<int>(values->GetActorValue(personality[i])) : -1);
        }
        json += "],\"record\":[";
        for (std::size_t i = 0; i < personality.size(); ++i) {
            if (i) { json += ','; }
            json += std::to_string(original.values[i]);
        }
        return json + "]}";
    }

    // ---- 0.7.23: edits while the menu is open (main thread only) ----
    namespace
    {
        struct Pending
        {
            bool personality = false;
            int protection = 0;
            std::array<int, 4> values{};
        };
        std::array<Pending, 20> pending{};
        std::uint64_t pendingGeneration = 0;
        // 0.7.26 (full LoreRim, 2026-11-08): the roster snapshot is read when the menu opens; reopened right after a
        // close it can predate the controller's record of that close (the menu showed "Actor Builder: Essential" after
        // Mortal was chosen). What NPCB handed to the controller is kept here until the next load or a Reset.
        std::array<std::string, 20> submitted{};

        struct Choice
        {
            int protection = 1;
            bool hasValues = false;
            std::array<int, 4> values{};
        };

        Choice ParseChoice(const std::string& text)
        {
            Choice choice;
            if (text.size() >= 2 && text[0] == 'P' && text[1] >= '0' && text[1] <= '3') {
                choice.protection = text[1] == '0' ? 1 : text[1] - '0';
            }
            if (text.size() == 10 && text[2] == 'A' && text[4] == 'C' && text[6] == 'M' && text[8] == 'S') {
                choice.hasValues = true;
                for (int i = 0; i < 4; ++i) { choice.values[i] = text[3 + 2 * i] - '0'; }
            }
            return choice;
        }

        void SyncPending()
        {
            const auto token = Startup::generation.load();
            if (pendingGeneration != token) {
                pending.fill({});
                submitted.fill({});
                pendingGeneration = token;
            }
        }

        constexpr std::array<const char*, 4> fieldNames{"Aggression", "Confidence", "Morality", "Assistance"};
        const std::array<std::vector<std::string>, 4> valueNames{{
            {"Unaggressive", "Aggressive", "Very aggressive", "Frenzied"},
            {"Cowardly", "Cautious", "Average", "Brave", "Foolhardy"},
            {"Any crime", "Violence against enemies", "Property crime only", "No crime"},
            {"Helps nobody", "Helps allies", "Helps friends and allies"}}};
        constexpr std::array<const char*, 4> survivalNames{"", "Essential", "Protected", "Mortal"};

        std::string DisplayName(RE::Actor* actor)
        {
            const char* name = actor ? actor->GetDisplayFullName() : nullptr;
            return name && *name ? std::string(name) : std::string("This NPC");
        }

        class RecordResult final : public RE::BSScript::IStackCallbackFunctor
        {
        public:
            RecordResult(int slot, int protection) : slot_(slot), protection_(protection) {}
            void operator()(RE::BSScript::Variable value) override
            {
                const std::string message = value.IsString() ? std::string(value.GetString()) : "no result";
                Log(std::format("Slot {} behaviour recorded: {}", slot_ + 1, message));
                // 0.7.47: the answers NPCBMenuBridge.RecordBehaviour shows top left (a survival change, or the controller
                // missing) go to the notification log from here, once, naming the NPC (controller 0.3.38).
                if (protection_ > 0 || message.find("controller unavailable") != std::string::npos) {
                    const auto roster = Roster::Read();
                    NotificationLog::Add(NotificationLog::Named(slot_ >= 0 && slot_ < 20 ? roster.names[static_cast<std::size_t>(slot_)] : std::string{}, message));
                }
            }
            void SetObject(const RE::BSTSmartPointer<RE::BSScript::Object>&) override {}
        private:
            int slot_, protection_;
        };
    }

    std::string SetPersonality(int slot, char field, int value, const std::string& rosterChoice)
    {
        SyncPending();
        auto* actor = SlotActor(slot);
        const int index = field == 'A' ? 0 : field == 'C' ? 1 : field == 'M' ? 2 : field == 'S' ? 3 : -1;
        if (!actor || index < 0 || value < 0 || value >= static_cast<int>(valueNames[index].size()) || !recorded.load()) {
            return "NPC or value unavailable. Nothing changed.";
        }
        const auto name = DisplayName(actor);
        if (actor->IsDead()) { return name + " is dead: use Revive first. Nothing changed."; }
        auto& edit = pending[slot];
        if (!edit.personality) {
            const auto choice = ParseChoice(rosterChoice);
            edit.values = choice.hasValues ? choice.values : originals[slot].values;
        }
        auto* values = actor->AsActorValueOwner();
        if (!values) { return "The game refused the change. Nothing changed."; }
        values->SetBaseActorValue(personality[index], static_cast<float>(value));
        if (static_cast<int>(values->GetBaseActorValue(personality[index])) != value) {
            Log(std::format("Slot {} {} -> {} did not take.", slot + 1, fieldNames[index], value));
            return "The game refused to change " + name + "'s " + fieldNames[index] + ".";
        }
        edit.values[index] = value;
        edit.personality = true;
        Log(std::format("Slot {} {} set to {} (recorded when the menu closes).", slot + 1, fieldNames[index], value));
        std::string result = name + ": " + fieldNames[index] + " is now " + valueNames[index][value] + ".";
        if (index == 0 && value >= 2) {
            result += value == 3 ? " Warning: it attacks everyone on sight, you included." : " Warning: it attacks guards and townsfolk on sight.";
        }
        return result;
    }

    std::string SetSurvival(int slot, int protection, const std::string& rosterChoice)
    {
        SyncPending();
        auto* actor = SlotActor(slot);
        if (!actor || protection < 1 || protection > 3) { return "NPC or value unavailable. Nothing changed."; }
        const auto name = DisplayName(actor);
        if (actor->IsDead()) { return name + " is dead: use Revive first. Nothing changed."; }
        auto& edit = pending[slot];
        if (ParseChoice(rosterChoice).protection == protection) {
            edit.protection = 0;
            return name + ": survival stays " + survivalNames[protection] + ".";
        }
        edit.protection = protection;
        return name + ": survival becomes " + survivalNames[protection] + " when you close the menu.";
    }

    std::string ChoiceText(int slot, const std::string& rosterChoice)
    {
        SyncPending();
        if (slot < 0 || slot >= 20) { return rosterChoice; }
        const auto& base = submitted[slot].empty() ? rosterChoice : submitted[slot];
        const auto& edit = pending[slot];
        if (!edit.personality) { return base; }
        const int protection = base.size() >= 2 && base[0] == 'P' ? base[1] - '0' : 0;
        return std::format("P{}A{}C{}M{}S{}", protection, edit.values[0], edit.values[1], edit.values[2], edit.values[3]);
    }

    int PendingSurvival(int slot)
    {
        SyncPending();
        return slot >= 0 && slot < 20 ? pending[slot].protection : 0;
    }

    void Flush(int skipSlot, const std::array<std::string, 20>& rosterChoices)
    {
        SyncPending();
        if (skipSlot >= 0 && skipSlot < 20) { submitted[skipSlot].clear(); } // Reset: back to the controller's own value
        auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
        for (int slot = 0; slot < 20; ++slot) {
            auto edit = pending[slot];
            pending[slot] = {};
            if (!edit.personality && !edit.protection) { continue; }
            if (slot != skipSlot) {
                const auto& base = submitted[slot].empty() ? rosterChoices[slot] : submitted[slot];
                const auto before = ParseChoice(base);
                const int protection = edit.protection ? edit.protection : (base.size() >= 2 && base[0] == 'P' ? base[1] - '0' : 0);
                const auto values = edit.personality ? edit.values : before.values;
                submitted[slot] = edit.personality || before.hasValues ?
                    std::format("P{}A{}C{}M{}S{}", protection, values[0], values[1], values[2], values[3]) : std::format("P{}", protection);
            }
            if (slot == skipSlot) {
                Log(std::format("Slot {}: unsaved behaviour edits dropped, Reset runs instead.", slot + 1));
                continue;
            }
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> callback(new RecordResult(slot, edit.protection));
            int index = slot, protection = edit.protection;
            int a = edit.values[0], c = edit.values[1], m = edit.values[2], s = edit.values[3];
            bool personalitySet = edit.personality;
            if (!vm || !vm->DispatchStaticCall("NPCBMenuBridge", "RecordBehaviour",
                    RE::MakeFunctionArguments(std::move(index), std::move(protection), std::move(a), std::move(c), std::move(m), std::move(s), std::move(personalitySet)), callback)) {
                Log(std::format("Slot {}: behaviour record dispatch FAILED (survival not applied; personality applied but unrecorded).", slot + 1));
            }
        }
    }

    void Forget(int slot)
    {
        SyncPending();
        if (slot >= 0 && slot < 20) { submitted[slot].clear(); }
    }

    void Discard()
    {
        pending.fill({});
        submitted.fill({});
        pendingGeneration = Startup::generation.load();
    }
}
