#include "ActorLabel.h"
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "Looks.h"
#include "ChildLook.h"
#include "AppearancePersistence.h"
#include "ChildCombat.h"
#include "LookFingerprint.h"
#include "NotificationLog.h"
#include <array>
#include <atomic>
#include <filesystem>
#include <format>
#include <mutex>
#include <string>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

// 0.7.81 (user 2026-11-23): keeping another tool's look is automatic. After a race change, Load NPC, Reset or the
// load-time restore, Actor Builder notes the look it gave (MarkOwnLook). When the game saves, an Actor whose look
// differs from that was changed by another tool (NPA, RaceMenu, a console command...): from then on Actor Builder's
// restore leaves it alone (LookKeptByOtherTool, read by the controller's RestoreMenuSlotAppearance). The mark is kept
// in this save's co-save; Actor Builder's next own apply (race change, Load NPC, Reset) clears it again.
namespace NPCB::Looks
{
    namespace
    {
        std::mutex mutex;
        std::array<Fingerprint, 20> own;      // this session: the look Actor Builder last gave (valid = known)
        std::array<bool, 20> otherTool{};     // co-saved
        // 0.7.82: Actor Builder's look is its original one (Reset gave it; a race change / Load NPC ends that). Co-saved.
        std::array<bool, 20> original{};
        std::array<int, 20> nextApply{};      // 0.7.82: what Actor Builder's next own apply is (0 load restore, 1 Reset, 2 other)
        std::once_flag npaOnce;
        bool npa = false;

        void Log(const std::string& message) { Startup::LogBridge(("[NPCB LOOK] " + message).c_str()); }

        int SlotOf(RE::Actor* actor)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!actor || !data) { return -1; }
            for (int slot = 0; slot < 20; ++slot) {
                if (data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") == actor &&
                    data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") == actor->GetActorBase()) { return slot; }
            }
            return -1;
        }

        RE::Actor* ActorOf(int slot)
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* actor = data ? data->LookupForm<RE::Actor>(0x900 + slot, "NPCBuilder.esp") : nullptr;
            auto* base = data ? data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp") : nullptr;
            return actor && base && actor->GetActorBase() == base ? actor : nullptr;
        }

        Fingerprint ReadBase(RE::TESNPC* base);
        // What RaceMenu's preset apply writes into the NPC record in memory (knowledge base: skee ApplyPreset).
        Fingerprint Read(RE::Actor* actor) { return ReadBase(actor ? actor->GetActorBase() : nullptr); }
        // 0.7.92 (S2, W1): the face each NPCBuilder.esp record gives, read at kDataLoaded before any save loads.
        std::array<Fingerprint, 20> pluginFace{};
        Fingerprint ReadBase(RE::TESNPC* base)
        {
            Fingerprint f;
            if (!base) { return f; }
            f.valid = true;
            const auto count = base->numHeadParts > 0 ? static_cast<int>(base->numHeadParts) : 0;
            for (int i = 0; i < count && i < 64 && base->headParts; ++i) {
                if (base->headParts[i]) { f.parts.push_back(base->headParts[i]->GetFormID()); }
            }
            if (base->HasOverlays()) {
                auto** overlays = base->GetBaseOverlays();
                const auto overlayCount = base->GetNumBaseOverlays();
                for (std::uint32_t i = 0; overlays && i < overlayCount && i < 64; ++i) {
                    if (overlays[i]) { f.overlays.push_back(overlays[i]->GetFormID()); }
                }
            }
            Sort(f.parts);
            Sort(f.overlays);
            f.hairColor = base->headRelatedData && base->headRelatedData->hairColor ? base->headRelatedData->hairColor->GetFormID() : 0;
            if (base->faceData) {
                f.faceData = true;
                for (std::size_t i = 0; i < f.morphs.size(); ++i) { f.morphs[i] = Thousandths(base->faceData->morphs[i]); }
                for (std::size_t i = 0; i < f.presets.size(); ++i) { f.presets[i] = base->faceData->parts[i]; }
            }
            f.weight = Thousandths(base->weight);
            return f;
        }

        // 0.7.97 (diagnostic, 0.7.96 test: a sunken vampire face on a normal head part): what the NPC's face really shows:
        // the face geometry's diffuse / normal / tint textures and the NPC's own head texture set (none = the race's).
        // 1.1.0-test23: the tint picture the face geometry really draws with. The texture PATH alone proved nothing
        // (items 84 and 136): it named the right look while the screen showed NPCBuilder.esp's own face tint.
        std::string DrawnTint(RE::BSLightingShaderMaterialBase* material)
        {
            if (!material || material->GetFeature() != RE::BSShaderMaterial::Feature::kFaceGen) { return "not a face material"; }
            const auto& texture = static_cast<RE::BSLightingShaderMaterialFacegen*>(material)->tintTexture;
            const char* name = texture ? texture->name.c_str() : nullptr;
            return !texture ? "none" : name && *name ? std::string(name) : std::string("without a name");
        }
        RE::BSLightingShaderMaterialBase* FaceMaterial(RE::Actor* actor)
        {
            auto* base = actor ? actor->GetActorBase() : nullptr;
            auto* face = actor ? actor->GetFaceNode() : nullptr;
            auto* facePart = base ? base->GetHeadPartByType(RE::BGSHeadPart::HeadPartType::kFace) : nullptr;
            auto* object = face && facePart ? face->GetObjectByName(facePart->formEditorID) : nullptr;
            auto* geometry = object ? object->AsGeometry() : nullptr;
            auto* property = geometry ? geometry->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
            auto* shader = property ? netimmerse_cast<RE::BSLightingShaderProperty*>(property) : nullptr;
            return shader && shader->material && shader->material->GetType() == RE::BSShaderMaterial::Type::kLighting ?
                static_cast<RE::BSLightingShaderMaterialBase*>(shader->material) : nullptr;
        }
        // The names of everything on the head (two faces at once would show here).
        std::string HeadMeshes(RE::Actor* actor)
        {
            auto* face = actor ? actor->GetFaceNode() : nullptr;
            if (!face) { return "none"; }
            std::string text;
            int count = 0;
            for (const auto& child : face->GetChildren()) {
                if (!child || ++count > 24) { continue; }
                text += (text.empty() ? "" : ", ") + std::string(child->name.empty() ? "(no name)" : child->name.c_str());
            }
            return text.empty() ? std::string("none") : text;
        }
        std::string FaceTextures(RE::Actor* actor)
        {
            auto* base = actor ? actor->GetActorBase() : nullptr;
            auto* face = actor ? actor->GetFaceNode() : nullptr;
            auto* facePart = base ? base->GetHeadPartByType(RE::BGSHeadPart::HeadPartType::kFace) : nullptr;
            const char* partName = facePart ? facePart->formEditorID.c_str() : nullptr;
            std::string out = std::string("face part ") + (partName && *partName ? partName : "none");
            auto* object = face && facePart ? face->GetObjectByName(facePart->formEditorID) : nullptr;
            auto* geometry = object ? object->AsGeometry() : nullptr;
            auto* property = geometry ? geometry->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
            auto* shader = property ? netimmerse_cast<RE::BSLightingShaderProperty*>(property) : nullptr;
            auto* material = shader && shader->material && shader->material->GetType() == RE::BSShaderMaterial::Type::kLighting ?
                static_cast<RE::BSLightingShaderMaterialBase*>(shader->material) : nullptr;
            if (material && material->textureSet) {
                const auto path = [&](RE::BSTextureSet::Texture t) {
                    const char* text = material->textureSet->GetTexturePath(t);
                    return std::string(text && *text ? text : "-");
                };
                out += "; textures " + path(RE::BSTextureSet::Texture::kDiffuse) + " | " + path(RE::BSTextureSet::Texture::kNormal) +
                    " | tint " + path(RE::BSTextureSet::Texture::kMultilayer) + "; tint drawn " + DrawnTint(material) + "; head meshes " + HeadMeshes(actor);
            } else {
                out += "; face geometry not built";
            }
            auto* set = base && base->headRelatedData ? base->headRelatedData->faceDetails : nullptr;
            out += set ? std::format("; head texture set {:08X}", set->GetFormID()) : std::string("; head texture set none (the race's default)");
            // 0.7.98: face slider 19 (index 18) is the game's VampireMorph; 3.4e38 = "not set" (the race decides).
            if (base && base->faceData) { out += std::format("; slider 19 (vampire morph) {:g}", base->faceData->morphs[18]); }
            return out + ChildLook::ShapeCheck(actor); // 1.1.0-test24
        }

        std::string Name(RE::Actor* actor, int slot)
        {
            const char* name = actor ? actor->GetDisplayFullName() : nullptr;
            return std::format("{}{}", ActorLabel(slot), name && *name ? std::format(" ({})", name) : std::string());
        }
    }

    void RecordPluginFaces()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        int found = 0;
        std::string distinct;
        for (int slot = 0; slot < 20 && data; ++slot) {
            const auto face = ReadBase(data->LookupForm<RE::TESNPC>(0x800 + slot, "NPCBuilder.esp"));
            { std::scoped_lock lock(mutex); pluginFace[slot] = face; }
            found += face.valid ? 1 : 0;
        }
        int unique = 0;
        {
            std::scoped_lock lock(mutex);
            for (int a = 0; a < 20; ++a) {
                bool seen = false;
                for (int b = 0; b < a && !seen; ++b) { seen = SameFace(pluginFace[a], pluginFace[b]); }
                unique += pluginFace[a].valid && !seen ? 1 : 0;
            }
        }
        Log(std::format("Recorded NPCBuilder.esp's own starting faces for {}/20 Actors ({} different faces).", found, unique));
    }

    bool FaceTintMissing(RE::Actor* actor)
    {
        auto* base = actor ? actor->GetActorBase() : nullptr;
        auto* face = actor ? actor->GetFaceNode() : nullptr;
        auto* facePart = base ? base->GetHeadPartByType(RE::BGSHeadPart::HeadPartType::kFace) : nullptr;
        auto* object = face && facePart ? face->GetObjectByName(facePart->formEditorID) : nullptr;
        auto* geometry = object ? object->AsGeometry() : nullptr;
        auto* property = geometry ? geometry->GetGeometryRuntimeData().shaderProperty.get() : nullptr;
        auto* shader = property ? netimmerse_cast<RE::BSLightingShaderProperty*>(property) : nullptr;
        auto* material = shader && shader->material && shader->material->GetType() == RE::BSShaderMaterial::Type::kLighting ?
            static_cast<RE::BSLightingShaderMaterialBase*>(shader->material) : nullptr;
        if (!material || !material->textureSet) { return false; }
        const char* tint = material->textureSet->GetTexturePath(RE::BSTextureSet::Texture::kMultilayer);
        return !tint || !*tint;
    }
    bool HasOwnLook(RE::Actor* actor)
    {
        const int slot = SlotOf(actor);
        if (slot < 0) { return false; }
        Fingerprint before;
        bool wasOriginal = false;
        {
            std::scoped_lock lock(mutex);
            if (otherTool[slot] || !own[slot].valid) { return false; }
            before = own[slot];
            wasOriginal = original[slot];
        }
        // A child race changes the head parts without a look of its own (as in Save below): not compared.
        return ChildCombat::IsChildSlot(slot) || !ChangedByOtherTool(before, wasOriginal, Read(actor));
    }
    bool ShowsPluginTint(RE::Actor* actor)
    {
        auto name = DrawnTint(FaceMaterial(actor));
        for (auto& c : name) { c = c == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
        return name.find("facegendata\\facetint\\npcbuilder.esp") != std::string::npos;
    }

    bool ShowsPluginFace(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        const int slot = SlotOf(actor);
        if (slot < 0) { return false; }
        const auto now = Read(actor);
        std::scoped_lock lock(mutex);
        return SameFace(pluginFace[slot], now);
    }

    std::string FaceSummary(RE::Actor* actor)
    {
        const int slot = SlotOf(actor);
        if (slot < 0) { return "not an Actor"; }
        const auto now = Read(actor);
        bool plugin = false;
        { std::scoped_lock lock(mutex); plugin = SameFace(pluginFace[slot], now); }
        return Summary(now) + (plugin ? "; NPCBuilder.esp's own starting face" : "; not the plugin's starting face") + "; " + FaceTextures(actor);
    }

    void MarkOwnLook(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        const int slot = SlotOf(actor);
        if (slot < 0) { return; }
        Appearance::AfterRaceMenuApply(actor); // 0.7.115: Skyrim 1.7+ only (RaceMenu 0.5 leaves the vampire overlay on)
        const auto look = Read(actor);
        bool was = false;
        {
            std::scoped_lock lock(mutex);
            own[slot] = look;
            was = otherTool[slot];
            otherTool[slot] = false;
            if (nextApply[slot] == 1) { original[slot] = true; } else if (nextApply[slot] == 2) { original[slot] = false; }
            nextApply[slot] = 0;
        }
        Log(std::format("{}: Actor Builder gave it its look ({} head parts){}; {}.", Name(actor, slot), look.parts.size(),
            was ? "; Actor Builder restores it at load again" : "", FaceTextures(actor)));
    }

    void RefreshOwnLook(RE::Actor* actor)
    {
        const int slot = SlotOf(actor);
        if (slot < 0) { return; }
        const auto look = Read(actor);
        bool refreshed = false;
        {
            std::scoped_lock lock(mutex);
            if (own[slot].valid && !otherTool[slot]) { own[slot] = look; refreshed = true; }
        }
        if (refreshed) { Log(std::format("{}: Actor Builder's look now includes its race's eyes ({} head parts).", Name(actor, slot), look.parts.size())); }
    }

    void NoteOwnChange(int slot, bool reset)
    {
        if (slot < 0 || slot >= 20) { return; }
        std::scoped_lock lock(mutex);
        nextApply[slot] = reset ? 1 : 2;
    }

    bool NpaInstalled()
    {
        // NPC Preset Applier's plugin (MO2 shows every mod's files in Data). Checked once per game start.
        std::call_once(npaOnce, [] {
            std::error_code error;
            npa = std::filesystem::exists("Data/SKSE/Plugins/NPA.dll", error);
            Log(std::string("NPC Preset Applier (NPA.dll) ") + (npa ? "found" : "not found") + ": the Reset pop-ups " + (npa ? "may mention its Revert." : "never mention it."));
        });
        return npa;
    }

    bool ResetNpaNote(int slot)
    {
        if (slot < 0 || slot >= 20 || !NpaInstalled()) { return false; }
        Fingerprint before;
        bool flagged = false, wasOriginal = false;
        {
            std::scoped_lock lock(mutex);
            before = own[slot];
            flagged = otherTool[slot];
            wasOriginal = original[slot];
        }
        bool changedNow = false;
        if (!flagged && before.valid && !ChildCombat::IsChildSlot(slot)) {
            auto* actor = ActorOf(slot);
            changedNow = actor && ChangedByOtherTool(before, wasOriginal, Read(actor));
        }
        return ResetNeedsNpaNote(true, flagged, before.valid, changedNow);
    }

    bool LookKeptByOtherTool(RE::StaticFunctionTag*, RE::Actor* actor)
    {
        const int slot = SlotOf(actor);
        if (slot < 0) { return false; }
        std::scoped_lock lock(mutex);
        return otherTool[slot];
    }

    void Save(SKSE::SerializationInterface* intfc)
    {
        // Main thread, while the game saves: compare each Actor Builder look known this session with the NPC now.
        // 1.1.0 (review finding 5): an autosave in the middle of Actor Builder's own change, and a child Actor (the child
        // race changes the head parts without a look of its own), are not another tool's work: not compared.
        const auto applying = Appearance::ApplyingNow(); // copied first: never both locks at once
        int same = 0;
        std::string changed;
        for (int slot = 0; slot < 20; ++slot) {
            if (applying[static_cast<std::size_t>(slot)] || ChildCombat::IsChildSlot(slot)) { continue; }
            Fingerprint before;
            bool wasOriginal = false;
            {
                std::scoped_lock lock(mutex);
                if (otherTool[slot] || !own[slot].valid) { continue; }
                before = own[slot];
                wasOriginal = original[slot];
            }
            auto* actor = ActorOf(slot);
            if (!actor) { continue; }
            const auto now = Read(actor);
            const auto differs = Differences(before, now);
            if (differs.empty()) { ++same; continue; }
            if (!ChangedByOtherTool(before, wasOriginal, now)) {
                // 0.7.82: e.g. NPA's "Revert to vanilla" right after Reset: still Actor Builder's original look.
                { std::scoped_lock lock(mutex); own[slot].hairColor = now.hairColor; }
                Log(Name(actor, slot) + ": only the hair colour differs from Actor Builder's original look (Reset), e.g. another tool's revert; still Actor Builder's look.");
                ++same;
                continue;
            }
            {
                std::scoped_lock lock(mutex);
                otherTool[slot] = true;
                own[slot] = {};
            }
            const auto line = Name(actor, slot) + ": its look was changed by another tool after Actor Builder's (" + differs +
                "); Actor Builder no longer restores its own look at load.";
            Log(line);
            NotificationLog::Add(line);
            changed += (changed.empty() ? "" : ", ") + std::to_string(slot + 1);
        }
        std::array<std::uint8_t, 20> flags{}, originals{};
        int kept = 0;
        {
            std::scoped_lock lock(mutex);
            for (int slot = 0; slot < 20; ++slot) {
                flags[slot] = otherTool[slot] ? 1 : 0; kept += flags[slot];
                originals[slot] = original[slot] ? 1 : 0;
            }
        }
        Log(std::format("Look check at save: {} as Actor Builder gave them; changed by another tool now: {}; Actor Builder leaves {} look(s) alone.",
            same, changed.empty() ? std::string("none") : changed, kept));
        if (intfc->OpenRecord(kRecord, kVersion)) { intfc->WriteRecordData(flags.data(), static_cast<std::uint32_t>(flags.size())); }
        if (intfc->OpenRecord(kOriginalRecord, kOriginalVersion)) { intfc->WriteRecordData(originals.data(), static_cast<std::uint32_t>(originals.size())); }
    }

    void LoadOriginalRecord(SKSE::SerializationInterface* intfc, std::uint32_t version, std::uint32_t length)
    {
        if (version != kOriginalVersion || length != 20) { return; }
        std::array<std::uint8_t, 20> flags{};
        if (intfc->ReadRecordData(flags.data(), 20) != 20) { return; }
        std::scoped_lock lock(mutex);
        for (int slot = 0; slot < 20; ++slot) { original[slot] = flags[slot] != 0; }
    }

    void LoadRecord(SKSE::SerializationInterface* intfc, std::uint32_t version, std::uint32_t length)
    {
        if (version != kVersion || length != 20) { return; }
        std::array<std::uint8_t, 20> flags{};
        if (intfc->ReadRecordData(flags.data(), 20) != 20) { return; }
        std::string kept;
        {
            std::scoped_lock lock(mutex);
            for (int slot = 0; slot < 20; ++slot) {
                otherTool[slot] = flags[slot] != 0;
                if (otherTool[slot]) { kept += (kept.empty() ? "" : ", ") + std::to_string(slot + 1); }
            }
        }
        if (!kept.empty()) { Log("Save loaded: Actor Builder leaves the look of Actor " + kept + " alone (changed by another tool)."); }
    }

    void Revert()
    {
        std::scoped_lock lock(mutex);
        for (int slot = 0; slot < 20; ++slot) { otherTool[slot] = false; own[slot] = {}; original[slot] = false; nextApply[slot] = 0; }
    }
}
