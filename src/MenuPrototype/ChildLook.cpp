#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "ChildLook.h"
#include "RaceTable.h"
#include <array>
#include <cstring>
#include <format>
#include <string>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::ChildLook
{
    namespace
    {
        void Log(const std::string& text) { Startup::LogBridge(("ChildLook: " + text).c_str()); }

        struct Taken
        {
            const RE::TESRace* race = nullptr; // Actor Builder's child race
            bool mod = false;
            std::array<Look, 2> sex;
        };
        std::array<Taken, 4> taken{}; // written once at kDataLoaded, read-only after it

        std::string Identifier(const RE::TESForm* form)
        {
            const auto* file = form ? form->GetFile(0) : nullptr;
            return file ? std::format("{}|{:06X}", file->GetFilename(), form->GetLocalFormID()) : std::string();
        }
        std::string Name(const RE::BGSHeadPart* part)
        {
            const char* id = part ? part->formEditorID.c_str() : nullptr;
            return id && *id ? std::string(id) : Identifier(part);
        }
        const char* Text(const char* text) { return text ? text : ""; }
        // FormID of a Skyrim.esm child race by its people (RaceTable::childRaces order: Nord, Imperial, Redguard, Breton).
        constexpr std::array<RE::FormID, 4> kGameRaces{0x02C65B, 0x02C659, 0x02C65A, 0x02C65C};
        // 1.1.0-test24: a child of the game (Skyrim.esm) per people, boy and girl, whose finished face gives our child its shape:
        // Frothar, Dagny / Francois, Mila / Kayd, Adara / Clinton, Erith.
        constexpr std::array<std::array<RE::FormID, 2>, 4> kSamples{{{0x01434C, 0x01434B}, {0x013359, 0x013BAD}, {0x013292, 0x013385}, {0x019A2C, 0x0133AB}}};
        constexpr float kStarterWeight = 50.0f; // "weight" of the child starters

        // A file as the game finds it: loose, or in an archive. "" when there is none.
        std::string GameFile(std::string path)
        {
            if (path.empty()) { return {}; }
            if (_strnicmp(path.c_str(), "meshes\\", 7) != 0) { path = "meshes\\" + path; }
            RE::BSResourceNiBinaryStream in(path);
            const auto size = in.good() && in.stream ? in.stream->totalSize : 0u;
            if (size < 64 || size > 32u * 1024 * 1024) { return {}; }
            std::string bytes(size, '\0');
            return in.read(bytes.data(), size) ? bytes : std::string();
        }
        // The child mod's own child shape for these parts (ChildShape.h): what its finished face has and its head part lacks.
        void TakeShape(Look& look, const RE::TESRace* morph, RE::FormID sample, std::string_view people, int sex)
        {
            const auto file = std::format("meshes\\actors\\character\\facegendata\\facegeom\\skyrim.esm\\{:08x}.nif", sample);
            const auto shapes = ChildShape::ReadFaceNif(GameFile(file));
            std::string said;
            for (const auto& p : look.parts) {
                if (p.type != 0 && p.type != RaceTable::kFace && p.type != RaceTable::kEyes && p.type != 6) { continue; } // mouth, face, eyes, brows
                auto* part = RE::TESForm::LookupByID<RE::BGSHeadPart>(p.formID);
                if (!part) { continue; }
                using Morph = RE::BGSHeadPart::MorphIndices;
                const char* chargen = part->morphs[Morph::kChargenMorph].model.c_str();
                const auto race = ChildShape::ReadTri(GameFile(Text(part->morphs[Morph::kRaceMorph].model.c_str())), Text(morph->GetFormEditorID()));
                const auto thin = ChildShape::ReadTri(GameFile(Text(part->morphs[Morph::kDefaultMorph].model.c_str())), "SkinnyMorph");
                const auto own = ChildShape::ReadTri(GameFile(Text(chargen)), "");
                const auto* done = ChildShape::ShapeFor(shapes, Text(part->formEditorID.c_str()), own.base.size());
                const auto moves = done ? ChildShape::Sculpt(own.base, race.move, thin.move, kStarterWeight, done->points) : ChildShape::Verts{};
                const auto host = ChildShape::SculptJson(Text(chargen), moves);
                said += std::format("{}{} {}", said.empty() ? "" : ", ", Name(part), host.empty() ? std::string("none") : std::format("{:.2f}", ChildShape::Largest(moves)));
                if (host.empty()) { continue; }
                look.sculpt += (look.sculpt.empty() ? "" : ",\n         ") + host;
                look.finished.emplace_back(p, done->points);
                if (p.type == RaceTable::kFace) { look.face = done->points; }
            }
            if (look.face.empty()) { look.sculpt.clear(); } // eyes or a mouth alone would not fit the head
            Log(std::format("{} child race ({}): child shape {} from {} ({} shapes; largest move per part: {}).", people, sex ? "girl" : "boy",
                look.sculpt.empty() ? "NOT taken" : "taken", file, shapes.size(), said.empty() ? "no parts" : said));
        }

        void TakeOver(std::size_t i, RE::TESRace* own, RE::TESRace* game, std::string_view people)
        {
            auto& t = taken[i];
            t.race = own;
            // What differs? Actor Builder's race still holds the game's own values for all of these.
            bool parts = false, faceSkin = false, skeleton = false;
            for (int s = 0; s < 2; ++s) {
                const auto* face = game->faceRelatedData[s];
                if (face && face->headParts) {
                    for (const auto* p : *face->headParts) { parts = parts || (p && !IsGamePart(Identifier(p))); }
                }
                faceSkin = faceSkin || (face && face->defaultFaceDetailsTextureSet && own->faceRelatedData[s] &&
                    face->defaultFaceDetailsTextureSet != own->faceRelatedData[s]->defaultFaceDetailsTextureSet);
                skeleton = skeleton || _stricmp(Text(game->skeletonModels[s].model.c_str()), Text(own->skeletonModels[s].model.c_str())) != 0;
            }
            const bool body = game->skin && game->skin != own->skin;
            // The shape a child mod gives each people's head is looked up under the race's name ("NordRaceChild", or the morph
            // race's, "NordRace"). Actor Builder's races carry other names, so they point at the game's. Without a child mod
            // the game's child head has no such shapes, and nothing changes.
            auto* morph = game->morphRace ? game->morphRace : game;
            if (own->morphRace != morph) { own->morphRace = morph; }
            if (!parts && !faceSkin && !skeleton && !body) {
                Log(std::format("{} child race: the load order keeps the game's own child look; Actor Builder's stays as it is.", people));
                return;
            }
            std::string said;
            for (int s = 0; s < 2; ++s) {
                auto* from = game->faceRelatedData[s];
                auto* to = own->faceRelatedData[s];
                if (!from || !to || !from->headParts || !to->headParts) {
                    Log(std::format("{} child race: no head part list for sex {}; its look stays the game's own.", people, s));
                    return;
                }
            }
            for (int s = 0; s < 2; ++s) {
                auto* from = game->faceRelatedData[s];
                auto* to = own->faceRelatedData[s];
                auto& look = t.sex[static_cast<std::size_t>(s)];
                // A mod that leaves the parts alone (a skin or body mod): Actor Builder's own hair and starter stay.
                if (parts) {
                    to->headParts->clear();
                    for (auto* p : *from->headParts) {
                        if (!p) { continue; }
                        to->headParts->push_back(p);
                        look.parts.push_back({p->GetFormID(), Identifier(p), static_cast<int>(p->type.get())});
                        said += (said.empty() ? "" : " ") + Name(p);
                    }
                }
                if (from->defaultFaceDetailsTextureSet) { to->defaultFaceDetailsTextureSet = from->defaultFaceDetailsTextureSet; }
                // The skin colour of the mod's own sample child of this race and sex.
                if (from->presetNPCs && !from->presetNPCs->empty()) {
                    if (const auto* sample = from->presetNPCs->front()) {
                        const auto& c = sample->bodyTintColor;
                        look.rgb = (static_cast<std::uint32_t>(c.red) << 16) | (static_cast<std::uint32_t>(c.green) << 8) | c.blue;
                        look.hasSkin = look.rgb != 0;
                    }
                }
                if (parts) { TakeShape(look, morph, kSamples[i][static_cast<std::size_t>(s)], people, s); } // 1.1.0-test24
                own->skeletonModels[s].model = game->skeletonModels[s].model;
                said += said.empty() ? "" : " /";
            }
            if (body) { own->skin = game->skin; }
            t.mod = true;
            Log(std::format("{} child race takes the installed child mod's look: parts {} {}; face skin {}; body skin {}; skeleton {} ({}); skin colours {:06X} / {:06X}. "
                "Race flags, size and numbers stay Actor Builder's own.", people, parts ? "changed:" : "kept", said, faceSkin ? "changed" : "kept",
                body ? Identifier(game->skin) : std::string("kept"), skeleton ? "changed" : "kept", Text(own->skeletonModels[0].model.c_str()),
                t.sex[0].rgb, t.sex[1].rgb));
        }
    }

    const Look* Of(const RE::TESRace* race, bool female)
    {
        if (!race) { return nullptr; }
        for (const auto& t : taken) {
            if (t.mod && t.race == race) { return &t.sex[female ? 1 : 0]; }
        }
        return nullptr;
    }

    bool IsModFace(const RE::BGSHeadPart* part)
    {
        if (!part) { return false; }
        for (const auto& t : taken) {
            for (const auto& look : t.sex) {
                for (const auto& p : look.parts) {
                    if (p.type == RaceTable::kFace && p.formID == part->GetFormID() && !IsGamePart(p.identifier)) { return true; }
                }
            }
        }
        return false;
    }

    std::string ShapeCheck(RE::Actor* actor)
    {
        auto* base = actor ? actor->GetActorBase() : nullptr;
        const auto* look = base ? Of(actor->GetRace(), base->IsFemale()) : nullptr;
        if (!look || look->parts.empty()) { return {}; }
        if (look->face.empty()) { return "; child shape: none known for this look"; }
        auto* face = actor->GetFaceNode();
        // 1.1.0-test26: every part, not only the face (test25: the heads were plain, the eyes still the child's).
        float most = 0;
        bool measured = false;
        std::string said;
        for (const auto& [p, finished] : look->finished) {
            const auto* part = RE::TESForm::LookupByID<RE::BGSHeadPart>(p.formID);
            auto* object = part && face ? face->GetObjectByName(part->formEditorID) : nullptr;
            const auto* extra = object ? object->GetExtraData("FOD") : nullptr;
            const auto* shape = extra ? netimmerse_cast<const RE::BSFaceGenBaseMorphExtraData*>(extra) : nullptr;
            const bool good = shape && shape->vertexData && shape->modelVertexCount == finished.size();
            float off = 0;
            if (good) {
                ChildShape::Verts moves(finished.size());
                for (std::size_t i = 0; i < moves.size(); ++i) {
                    const auto& v = shape->vertexData[i];
                    moves[i] = {v.x - finished[i].x, v.y - finished[i].y, v.z - finished[i].z};
                }
                off = ChildShape::Largest(moves);
                most = std::max(most, off);
                measured = measured || p.type == RaceTable::kFace;
            }
            const char* name = p.type == RaceTable::kFace ? "face" : p.type == RaceTable::kEyes ? "eyes" : p.type == 6 ? "brows" : "mouth";
            said += std::format("{}{} {}", said.empty() ? "" : ", ", name, good ? std::format("{:.3f}", off) : std::string("not measured"));
        }
        if (!measured) { return "; child shape: the face can't be measured (" + said + ")"; }
        return std::format("; child shape: {:.3f} from the child mod's own child at most ({})", most, said);
    }

    void DataLoaded()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) { return; }
        for (std::size_t i = 0; i < RaceTable::childRaces.size(); ++i) {
            const auto& [people, id] = RaceTable::childRaces[i];
            auto* own = data->LookupForm<RE::TESRace>(id, "NPCBuilder.esp");
            auto* game = data->LookupForm<RE::TESRace>(kGameRaces[i], "Skyrim.esm");
            if (own && game) { TakeOver(i, own, game, people); }
        }
    }
}
