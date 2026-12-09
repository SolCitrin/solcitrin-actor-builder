#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "ExtraRecords.h"
#include "ExtraKey.h"
#include "ClassCatalog.h"
#include "CombatStyleCatalog.h"
#include "VoiceCatalog.h"
#include "PrismaProtocol.h"
#include "Settings.h"
#include "VoicePreview.h"
#include <algorithm>
#include <format>
#include <set>
#include <unordered_map>
#include <unordered_set>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

namespace NPCB::Extras
{
    namespace
    {
        void Log(const std::string& message) { Startup::LogBridge(("[NPCB EXTRAS] " + message).c_str()); }

        std::vector<Entry> classes, styles, voices;
        std::unordered_map<const RE::TESForm*, std::string> voiceUsers; // 0.7.73: every voice type's users
        std::unordered_map<const RE::TESForm*, std::pair<int, std::size_t>> index; // form -> (list 0/1/2, position)

        struct Use
        {
            int humanoid = 0, child = 0, other = 0;
            std::vector<std::string> names;      // distinct, first seen first
            std::unordered_set<std::string> seen;
            void Add(const char* name, bool isHumanoid, bool isChild)
            {
                if (isChild) { ++child; } else if (isHumanoid) { ++humanoid; } else { ++other; }
                if (name && *name && !isChild && seen.insert(name).second) { names.emplace_back(name); }
            }
            std::string Text() const { return ExtraKey::Users(names.data(), names.size(), names.size()); }
        };

        std::string Label(const RE::TESForm* form, const char* fallback)
        {
            const char* id = form->GetFormEditorID();
            if (id && *id) { return id; }
            if (fallback && *fallback) { return fallback; }
            return std::format("Record {:08X}", form->GetFormID());
        }

        std::string Lower(std::string text)
        {
            std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return text;
        }

        void SortByLabel(std::vector<Entry>& list)
        {
            std::sort(list.begin(), list.end(), [](const Entry& a, const Entry& b) { return Lower(a.label) < Lower(b.label); });
        }
    }

    std::string Key(const RE::TESForm* form)
    {
        const auto* file = form ? form->GetFile(0) : nullptr;
        if (!file || (form->GetFormID() >> 24) == 0xFF) { return {}; }
        return ExtraKey::Make(file->GetFilename(), form->GetLocalFormID());
    }

    void DataLoaded()
    {
        classes.clear(); styles.clear(); voices.clear(); index.clear(); voiceUsers.clear();
        auto* data = RE::TESDataHandler::GetSingleton();
        if (!data) { Log("No data handler; no extra classes, styles or voices."); return; }
        // Actor Builder's own lists, left out here.
        std::set<const RE::TESForm*> listed;
        for (const auto& e : NPCB::Classes::catalog) { listed.insert(data->LookupForm(e.formID, "Skyrim.esm")); }
        for (const auto& e : NPCB::CombatStyles::catalog) { listed.insert(data->LookupForm(e.formID, e.plugin)); }
        for (const auto& e : NPCB::Voices::catalog) { listed.insert(data->LookupForm(e.formID, e.plugin)); }
        // Who uses what: every NPC record (Actor Builder's own 20 left out). Humanoid = race keyword ActorTypeNPC.
        std::unordered_map<const RE::TESForm*, Use> uses;
        int npcs = 0;
        for (auto* npc : data->GetFormArray<RE::TESNPC>()) {
            if (!npc) { continue; }
            const auto* file = npc->GetFile(0);
            if (file && _stricmp(file->GetFilename().data(), "NPCBuilder.esp") == 0) { continue; }
            ++npcs;
            const auto* race = npc->race;
            const bool humanoid = race && race->HasKeywordID(0x13794);
            const bool child = race && race->data.flags.all(RE::RACE_DATA::Flag::kChild);
            const char* name = npc->GetFullName();
            if (npc->npcClass) { uses[npc->npcClass].Add(name, humanoid, child); }
            if (npc->combatStyle) { uses[npc->combatStyle].Add(name, humanoid, child); }
            if (npc->voiceType) { uses[npc->voiceType].Add(name, humanoid, child); }
        }
        const Use none;
        auto useOf = [&](const RE::TESForm* form) -> const Use& { const auto it = uses.find(form); return it == uses.end() ? none : it->second; };
        // kind: used for the label when the record has no editor ID and no name: "Delphine's combat style (0DDCD)".
        auto make = [&](RE::TESForm* form, const char* name, const char* kind) {
            Entry e;
            e.form = form;
            e.key = Key(form);
            std::string fallback = name && *name ? std::string(name) : std::string{};
            if (fallback.empty() && !useOf(form).names.empty()) {
                fallback = std::format("{}'s {} ({:05X})", useOf(form).names.front(), kind, form->GetLocalFormID());
            }
            e.label = Label(form, fallback.c_str());
            e.name = name ? name : "";
            const auto* file = form->GetFile(0);
            e.plugin = file ? std::string(file->GetFilename()) : std::string{};
            const auto& use = useOf(form);
            e.users = use.Text();
            e.creature = use.humanoid == 0;
            return e;
        };
        for (auto* cls : data->GetFormArray<RE::TESClass>()) {
            if (!cls || listed.contains(cls)) { continue; }
            auto e = make(cls, cls->GetFullName(), "class");
            if (!e.key.empty()) { classes.push_back(std::move(e)); }
        }
        for (auto* style : data->GetFormArray<RE::TESCombatStyle>()) {
            if (!style || listed.contains(style)) { continue; }
            auto e = make(style, nullptr, "combat style");
            if (!e.key.empty()) { styles.push_back(std::move(e)); }
        }
        int childOrCreature = 0;
        for (auto* voice : data->GetFormArray<RE::BGSVoiceType>()) {
            if (voice) { voiceUsers[voice] = useOf(voice).Text(); }
            if (!voice || listed.contains(voice)) { continue; }
            const auto& use = useOf(voice);
            // Adult humanoid voices only: used by at least one adult humanoid NPC and by no child.
            if (use.humanoid == 0 || use.child > 0) { ++childOrCreature; continue; }
            auto e = make(voice, nullptr, "voice");
            e.female = voice->data.flags.all(RE::VOICE_TYPE_DATA::Flag::kFemale);
            if (!e.key.empty()) { voices.push_back(std::move(e)); }
        }
        SortByLabel(classes); SortByLabel(styles); SortByLabel(voices);
        for (std::size_t i = 0; i < classes.size(); ++i) { index[classes[i].form] = {0, i}; }
        for (std::size_t i = 0; i < styles.size(); ++i) { index[styles[i].form] = {1, i}; }
        for (std::size_t i = 0; i < voices.size(); ++i) { index[voices[i].form] = {2, i}; }
        Log(std::format("Load order beyond Actor Builder's lists: {} classes, {} combat styles ({} not used by humanoid NPCs), {} adult voices "
            "({} child, creature or unused voices left out); users read from {} NPC records.",
            classes.size(), styles.size(), std::count_if(styles.begin(), styles.end(), [](const Entry& e) { return e.creature; }),
            voices.size(), childOrCreature, npcs));
    }

    std::string UsersOf(const RE::TESForm* form)
    {
        const auto it = voiceUsers.find(form);
        return it == voiceUsers.end() ? std::string{} : it->second;
    }

    const std::vector<Entry>& Classes() { return classes; }
    const std::vector<Entry>& Styles() { return styles; }
    const std::vector<Entry>& Voices() { return voices; }

    const Entry* Find(const RE::TESForm* form)
    {
        const auto it = index.find(form);
        if (it == index.end()) { return nullptr; }
        const auto& list = it->second.first == 0 ? classes : it->second.first == 1 ? styles : voices;
        return &list[it->second.second];
    }

    bool VoiceAllowed(const RE::BGSVoiceType* voice)
    {
        const auto it = index.find(voice);
        return it != index.end() && it->second.first == 2;
    }

    std::string MenuJson()
    {
        using Prisma::Protocol::Quote;
        std::string json = std::string("{\"on\":{\"classes\":") + (Settings::allClasses.load() ? "true" : "false") +
            ",\"styles\":" + (Settings::allStyles.load() ? "true" : "false") + ",\"voices\":" + (Settings::allVoices.load() ? "true" : "false") +
            ",\"ownLines\":" + (VoicePreview::OwnLinesInstalled() ? "true" : "false") + // 0.7.83
            "},\"classes\":[";
        for (std::size_t i = 0; i < classes.size(); ++i) {
            json += (i ? "," : "") + std::string("[") + Quote(classes[i].key) + "," + Quote(classes[i].label) + "," + Quote(classes[i].name) + "]";
        }
        json += "],\"styles\":[";
        for (std::size_t i = 0; i < styles.size(); ++i) {
            json += (i ? "," : "") + std::string("[") + Quote(styles[i].key) + "," + Quote(styles[i].label) + "," + (styles[i].creature ? "1" : "0") + "]";
        }
        json += "],\"voices\":[";
        for (std::size_t i = 0; i < voices.size(); ++i) {
            const auto& v = voices[i];
            json += (i ? "," : "") + std::string("{\"key\":") + Quote(v.key) + ",\"label\":" + Quote(v.label) + ",\"female\":" + (v.female ? "true" : "false") +
                ",\"plugin\":" + Quote(v.plugin) + ",\"users\":" + Quote(v.users) + "}";
        }
        return json + "]}";
    }
}
