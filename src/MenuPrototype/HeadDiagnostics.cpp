#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "HeadDiagnostics.h"
#include "StartupState.h"
#include <format>
#include <string>

namespace NPCB::Startup { void LogBridge(const char* message) noexcept; }

namespace NPCB::Diagnostics
{
    namespace
    {
        constexpr std::uint32_t maxParts = 64;
        constexpr unsigned maxNodes = 160;

        std::uint32_t ID(const RE::TESForm* form) { return form ? form->GetFormID() : 0; }
        void Log(const std::string& text) { Startup::LogBridge(("[NPCB HEAD READONLY] " + text).c_str()); }

        std::string SafeLabel(const char* value)
        {
            if (!value) { return "<null>"; }
            std::string result;
            for (std::size_t i = 0; i < 160 && value[i]; ++i) {
                const auto c = static_cast<unsigned char>(value[i]);
                result += c < 32 || c == 127 ? '?' : static_cast<char>(c);
            }
            return result;
        }

        void Part(const char* list, unsigned index, RE::BGSHeadPart* part, RE::TESRace* race,
            RE::BSFaceGenNiNode* face)
        {
            if (!part) { Log(std::format("{}[{}]=null", list, index)); return; }
            const auto editorID = part->formEditorID.c_str();
            // Name lookup is read-only. Absence isn't proof of a missing head:
            // generated geometry naming may differ, so retain the scene dump too.
            const bool matchingNode = face && editorID && *editorID &&
                face->GetObjectByName(RE::BSFixedString(editorID));
            const bool hasList = part->validRaces != nullptr;
            const bool allowsRace = hasList && race && part->validRaces->HasForm(race);
            Log(std::format("{}[{}] id={:08X} type={} editor={} validList={:08X} containsCurrentRace={} namedFaceNode={}",
                list, index, ID(part), static_cast<std::uint32_t>(part->type.get()), SafeLabel(editorID),
                ID(part->validRaces), hasList ? (allowsRace ? "yes" : "no") : "no-list", matchingNode));
        }

        void Geometry(RE::NiAVObject* object, unsigned depth, unsigned& visited)
        {
            if (!object || depth > 8 || visited >= maxNodes) { return; }
            ++visited;
            Log(std::format("scene depth={} geometry={} name={}", depth,
                object->AsGeometry() != nullptr, SafeLabel(object->name.c_str())));
            if (auto* node = object->AsNode()) {
                for (const auto& child : node->children) { Geometry(child.get(), depth + 1, visited); }
            }
        }
    }

    void InspectHeads(std::uint64_t token)
    {
        if (token != Startup::generation.load()) { return; }
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) { Log("Data handler unavailable; no inspection."); return; }
        Log(std::format("BEGIN generation={} (no writes, refresh, race switch or movement)", token));
        for (std::uint32_t slot = 0; slot < 20; ++slot) {
            if (token != Startup::generation.load()) { Log("ABORT save generation changed"); return; }
            // IDs independently checked against the unchanged plugin's ACHR/NPC_
            // records. Refuse mismatched bases rather than inspecting arbitrary actors.
            auto* actor = data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp");
            auto* expected = data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp");
            if (!actor || !expected || actor->GetActorBase() != expected) {
                Log(std::format("slot={} missing/mismatched actor/base; skipped", slot + 1));
                continue;
            }
            auto* base = actor->GetActorBase();
            auto* race = actor->GetRace();
            auto* face = actor->GetFaceNode();
            const bool overlay = base->HasOverlays();
            auto** overlays = overlay ? base->GetBaseOverlays() : nullptr;
            const auto overlayCount = overlay ? base->GetNumBaseOverlays() : 0;
            const int baseCount = static_cast<int>(base->numHeadParts);
            Log(std::format("slot={} ref={:08X} base={:08X} sex={} actorRace={:08X} baseRace={:08X} originalRace={:08X} faceNPC={:08X} loaded={} faceNode={} baseParts={} hasOverlays={} overlayParts={}",
                slot + 1, ID(actor), ID(base), static_cast<int>(base->GetSex()), ID(race), ID(base->race),
                ID(base->originalRace), ID(base->faceNPC), actor->Is3DLoaded(), face != nullptr,
                baseCount, overlay, overlayCount));
            unsigned baseFaces = 0, overlayFaces = 0;
            if (baseCount >= 0 && baseCount <= static_cast<int>(maxParts) && base->headParts) {
                for (int i = 0; i < baseCount; ++i) {
                    auto* part = base->headParts[i];
                    if (part && part->type == RE::BGSHeadPart::HeadPartType::kFace) { ++baseFaces; }
                    Part("base", static_cast<unsigned>(i), part, race, face);
                }
            } else if (baseCount != 0) { Log("Base head array missing/out of bounds; not traversed."); }
            if (overlays && overlayCount <= maxParts) {
                for (std::uint32_t i = 0; i < overlayCount; ++i) {
                    auto* part = overlays[i];
                    if (part && part->type == RE::BGSHeadPart::HeadPartType::kFace) { ++overlayFaces; }
                    Part("overlay", i, part, race, face);
                }
            } else if (overlayCount != 0) { Log("Overlay array missing/out of bounds; not traversed."); }
            Log(std::format("summary slot={} baseFaces={} overlayFaces={} effectiveList={} effectiveFacePresent={}",
                slot + 1, baseFaces, overlayFaces, overlay ? "overlay" : "base",
                (overlay ? overlayFaces : baseFaces) != 0));
            unsigned visited = 0;
            Geometry(face, 0, visited);
            Log(std::format("END slot={} faceSceneObjects={} (cap={})", slot + 1, visited, maxNodes));
        }
        Log("END capture");
    }
}