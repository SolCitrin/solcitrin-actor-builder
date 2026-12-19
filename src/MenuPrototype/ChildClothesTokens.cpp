#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "ChildClothesTokens.h"
#include "ChildClothesTable.h"
#include "ChildCombat.h"
#include <array>
#include <atomic>
#include <format>
#include <map>
#include <mutex>
#include <string>
#include <vector>

// 1.2.1-test1 (roadmap 167). See ChildClothesTokens.h; the table is ChildClothesTable.h.
namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::ChildClothesTokens
{
    namespace
    {
        namespace T = ChildClothesTable;
        void Log(const std::string& text) { Startup::LogBridge(("ChildClothes: " + text).c_str()); }

        struct Found
        {
            const T::Row* row = nullptr;
            RE::BGSOutfit* outfit = nullptr;
        };
        std::map<RE::FormID, Found> tokens;                 // runtime token id -> its row and outfit (loaded plugins only)
        std::array<RE::FormID, 20> slotRefs{};              // NPCBuilder.esp 0x900-0x913, runtime ids
        const RE::BGSOutfit* scabOutfit = nullptr;          // NPCB_ChildOutfit 0x1533
        const RE::BGSOutfit* emptyOutfit = nullptr;         // NPCB_EmptyOutfit 0x1500
        std::atomic<int> unknownLogs{0};

        int SlotOfRef(RE::FormID id) noexcept
        {
            if (id == 0) { return -1; }
            for (int i = 0; i < 20; ++i) { if (slotRefs[static_cast<std::size_t>(i)] == id) { return i; } }
            return -1;
        }

        // 1.2.1-test3 (test2 C5, 2026-12-18): a token is no longer worn at once while the trade window is open.
        // test1/test2 changed the outfit with the window still open, and the child's body stayed invisible until a
        // reload; two tokens in one trade also ran side by side. Now the tokens of one trade wait here and are worn
        // when the last trade / gift / barter window closes, one per child: the LAST token handed to a child in that
        // trade wins; the others stay in its inventory as items.
        struct Pending
        {
            int slot = -1;
            RE::FormID token = 0;
            RE::FormID ref = 0;
            Found found;
        };
        std::mutex pendingLock;
        std::vector<Pending> pending;

        bool TradeWindowOpen() noexcept
        {
            auto* ui = RE::UI::GetSingleton();
            return ui && (ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME) || ui->IsMenuOpen(RE::GiftMenu::MENU_NAME) ||
                ui->IsMenuOpen(RE::BarterMenu::MENU_NAME));
        }

        void Dispatch(const Pending& p)
        {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(p.ref);
            if (!actor || actor->IsDead() || !ChildCombat::IsScabChild(actor)) {
                Log(std::format("slot {}: clothes token {} given to an adult or a dead Actor; left in its inventory.", p.slot + 1, p.found.row->name));
                return;
            }
            auto* form = RE::TESForm::LookupByID(p.token);
            auto* vm = RE::BSScript::Internal::VirtualMachine::GetSingleton();
            RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> none;
            std::int32_t index = p.slot;
            RE::TESForm* outfit = p.found.outfit;
            const bool sent = vm && form && vm->DispatchStaticCall("NPCBMenuBridge", "WearClothesToken",
                RE::MakeFunctionArguments(std::move(index), std::move(form), std::move(outfit)), none);
            Log(std::format("slot {} (child): clothes token {} handed over -> outfit {:08X} {}.", p.slot + 1, p.found.row->name,
                p.found.outfit->GetFormID(), sent ? "sent to the controller" : "NOT sent (Papyrus unavailable)"));
        }

        // Main thread (a task): wears what waits, if no trade window is open any more.
        void FlushPending()
        {
            if (TradeWindowOpen()) { return; }
            std::vector<Pending> now;
            {
                std::scoped_lock guard(pendingLock);
                now.swap(pending);
            }
            for (std::size_t i = 0; i < now.size(); ++i) {
                bool later = false;
                for (std::size_t j = i + 1; j < now.size(); ++j) { later = later || now[j].slot == now[i].slot; }
                if (later) {
                    Log(std::format("slot {}: clothes token {} handed in the same trade as a later one; it stays in the inventory.",
                        now[i].slot + 1, now[i].found.row->name));
                    continue;
                }
                Dispatch(now[i]);
            }
        }

        class MenuEvents final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (!event || event->opening) { return RE::BSEventNotifyControl::kContinue; }
                const std::string_view name(event->menuName.c_str() ? event->menuName.c_str() : "");
                if (name != RE::ContainerMenu::MENU_NAME && name != RE::GiftMenu::MENU_NAME && name != RE::BarterMenu::MENU_NAME) {
                    return RE::BSEventNotifyControl::kContinue;
                }
                bool any = false;
                {
                    std::scoped_lock guard(pendingLock);
                    any = !pending.empty();
                }
                if (any) {
                    if (auto* tasks = SKSE::GetTaskInterface()) { tasks->AddTask([] { FlushPending(); }); }
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        MenuEvents menuEvents;

        class ContainerEvents final : public RE::BSTEventSink<RE::TESContainerChangedEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
            {
                // Only an item handed over from a container (player, chest) to one of Actor Builder's Actors.
                if (!event || event->itemCount <= 0 || event->oldContainer == 0) { return RE::BSEventNotifyControl::kContinue; }
                const int slot = SlotOfRef(event->newContainer);
                if (slot < 0) { return RE::BSEventNotifyControl::kContinue; }
                const auto it = tokens.find(event->baseObj);
                if (it == tokens.end()) {
                    // A clothes token of another mod (the keyword, but no row): one line each, at most 5 per session.
                    auto* misc = RE::TESForm::LookupByID<RE::TESObjectMISC>(event->baseObj);
                    auto* keyword = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSKeyword>(T::kTokenKeyword, T::kHearthfire);
                    if (misc && keyword && misc->HasKeyword(keyword) && unknownLogs.fetch_add(1) < 5) {
                        Log(std::format("slot {}: clothes token {:08X} has no outfit in Actor Builder's table; nothing changed.", slot + 1, event->baseObj));
                    }
                    return RE::BSEventNotifyControl::kContinue;
                }
                {
                    std::scoped_lock guard(pendingLock);
                    pending.push_back({slot, event->baseObj, event->newContainer, it->second});
                }
                Log(std::format("slot {}: clothes token {} handed over; worn when the trade window closes.", slot + 1, it->second.row->name));
                // Handed without a trade window (another mod's script): worn at once, on the main thread.
                if (auto* tasks = SKSE::GetTaskInterface()) { tasks->AddTask([] { FlushPending(); }); }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
        ContainerEvents containerEvents;
    }

    void DataLoaded()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) { Log("data handler missing; clothes tokens do nothing."); return; }
        for (int i = 0; i < 20; ++i) {
            auto* ref = data->LookupForm(static_cast<RE::FormID>(0x900 + i), "NPCBuilder.esp");
            slotRefs[static_cast<std::size_t>(i)] = ref ? ref->GetFormID() : 0;
        }
        scabOutfit = data->LookupForm<RE::BGSOutfit>(0x1533, "NPCBuilder.esp");
        emptyOutfit = data->LookupForm<RE::BGSOutfit>(0x1500, "NPCBuilder.esp");
        tokens.clear();
        int rows = 0;
        for (const auto& r : T::rows) {
            auto* outfit = data->LookupForm<RE::BGSOutfit>(r.outfit, r.outfitPlugin);
            auto* boy = data->LookupForm<RE::TESObjectMISC>(r.boy, r.tokenPlugin);
            auto* girl = data->LookupForm<RE::TESObjectMISC>(r.girl, r.tokenPlugin);
            if (!outfit || (!boy && !girl)) { continue; }
            if (boy) { tokens[boy->GetFormID()] = {&r, outfit}; }
            if (girl) { tokens[girl->GetFormID()] = {&r, outfit}; }
            ++rows;
        }
        if (!scabOutfit) { Log("NPCB_ChildOutfit (NPCBuilder.esp 0x1533) missing: an older plugin? Children get no outfit."); }
        auto* source = RE::ScriptEventSourceHolder::GetSingleton();
        if (!source) { Log("event source missing; clothes tokens do nothing."); return; }
        if (!tokens.empty()) {
            source->AddEventSink<RE::TESContainerChangedEvent>(&containerEvents);
            if (auto* ui = RE::UI::GetSingleton()) { ui->AddEventSink<RE::MenuOpenCloseEvent>(&menuEvents); }
        }
        Log(std::format("{} of {} clothes-token rows found ({} tokens); {}.", rows, T::rows.size(), tokens.size(),
            tokens.empty() ? "no watch (no Hearthfire?)" : "token watch installed (a token handed to a child Actor dresses it)"));
    }

    std::string RowOfOutfit(const RE::BGSOutfit* outfit)
    {
        if (!outfit) { return "none"; }
        if (outfit == scabOutfit) { return "scab"; }
        if (outfit == emptyOutfit) { return "empty"; }
        for (const auto& [id, found] : tokens) { if (found.outfit == outfit) { return std::string(found.row->name); } }
        return "other";
    }

    std::string TokenCounts(RE::Actor* actor)
    {
        if (!actor) { return {}; }
        const auto counts = actor->GetInventoryCounts([](RE::TESBoundObject& item) { return tokens.contains(item.GetFormID()); });
        std::string out;
        for (const auto& [item, count] : counts) {
            if (count <= 0) { continue; }
            out += std::format("{}{}:{}", out.empty() ? "" : ",", tokens.at(item->GetFormID()).row->name, count);
        }
        return out;
    }

    std::int32_t ChildBodyDrawn(RE::StaticFunctionTag*, RE::Actor* actor, std::string label)
    {
        if (!actor) { return 0; }
        const auto name = std::string(actor->GetDisplayFullName() ? actor->GetDisplayFullName() : "?");
        if (!actor->Is3DLoaded()) {
            Log(std::format("{} ({}): body check: no 3D loaded, nothing to see.", name, label));
            return 0;
        }
        const auto& biped = actor->GetBiped(false);
        if (!biped) {
            Log(std::format("{} ({}): body check: no biped data.", name, label));
            return 0;
        }
        const auto& body = biped->objects[RE::BIPED_OBJECTS::kBody];
        const RE::FormID item = body.item ? body.item->GetFormID() : 0;
        const RE::FormID addon = body.addon ? body.addon->GetFormID() : 0;
        const bool drawn = body.partClone != nullptr;
        const std::int32_t state = drawn ? 1 : (item ? 2 : 3);
        Log(std::format("{} ({}): body check: item {:08X}, addon {:08X}, {} -> {}.", name, label, item, addon,
            drawn ? "3D present" : "NO 3D", state == 1 ? "drawn" : (state == 2 ? "worn but NOT drawn" : "nothing on the body slot")));
        return state;
    }

    RE::TESForm* TokenForm(const std::string& row, bool girl)
    {
        const auto* r = T::FindRow(row);
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!r || !data) { return nullptr; }
        return data->LookupForm(girl ? r->girl : r->boy, r->tokenPlugin);
    }
}
