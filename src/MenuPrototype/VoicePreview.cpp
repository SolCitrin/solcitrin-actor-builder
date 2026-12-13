#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include "VoicePreview.h"
#include "VoiceFiles.h"
#include "VoiceCatalog.h"
#include "ExtraRecords.h"
#include "AppearancePersistence.h"
#include "PrismaProtocol.h"
#include "Settings.h"
#include "BugReportGame.h"
#include "GreetingRules.h"
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <mutex>
#include <random>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace NPCB::Startup { void LogBridge(const char*) noexcept; }

// 0.7.73 voice preview + voice window (user 2026-11-17). Index of recorded lines built once on a background thread
// (BSA folder tables + loose files, file IO only), then Play / Stop on the main thread through the game's own sound
// system (BSAudioManager::BuildSoundDataFromFile, as proven in the 0.7.72 spike).
namespace NPCB::VoicePreview
{
    namespace
    {
        namespace fs = std::filesystem;
        void Log(const std::string& message) { Startup::LogBridge(("[NPCB VOICE] " + message).c_str()); }

        // 0.7.75: compressed = the line sits in a compressed archive (full LoreRim batch 3: playing one crashed the
        // game's audio thread; Lucien.bsa). A loose file of the same name wins over the archive, as in the game.
        struct Line { std::string plugin, file; bool compressed = false; };
        struct Folder
        {
            int total = 0;
            int everydayTotal = 0;             // 0.7.74: greetings / everyday lines of any length (0 = may not be talkable)
            std::vector<Line> everyday, other; // preview candidates (short lines), at most 150 each
        };
        std::unordered_map<std::string, Folder> index; // voice folder (lowercase editor ID) -> lines
        std::atomic<int> indexState{0};                  // 0 not started, 1 building, 2 ready
        std::mutex playMutex;
        constexpr std::string_view kCompressedMessage =
            "Sample unavailable: this mod packs its voice files in a compressed archive the game can't preview from. NPCs with this voice still speak normally.";
        RE::BSSoundHandle handle;
        std::string lastFile;

        void Add(const std::string& plugin, const std::string& voice, std::string file, std::uint32_t bytes, bool compressed)
        {
            if (!VoiceFiles::IsAudio(file)) { return; }
            auto& folder = index[voice];
            ++folder.total;
            if (VoiceFiles::Everyday(file)) { ++folder.everydayTotal; }
            if (!VoiceFiles::PreviewSize(bytes)) { return; }
            auto& list = VoiceFiles::Everyday(file) ? folder.everyday : folder.other;
            if (list.size() < 150) { list.push_back({plugin, VoiceFiles::Lower(file), compressed}); }
        }

        // Loose files are read after the archives: one that replaces an archived line makes that line loose.
        void AddLoose(const std::string& plugin, const std::string& voice, const std::string& file, std::uint32_t bytes)
        {
            if (const auto it = index.find(voice); it != index.end()) {
                const auto name = VoiceFiles::Lower(file);
                for (auto* list : {&it->second.everyday, &it->second.other}) {
                    for (auto& line : *list) {
                        if (line.file == name && line.plugin == plugin) { line.compressed = false; return; }
                    }
                }
            }
            Add(plugin, voice, file, bytes, false);
        }

        // SSE archive (version 105): folder records, then per folder its name and file records, then all file names.
        int ReadArchive(const fs::path& path)
        {
            std::ifstream in(path, std::ios::binary);
            char header[36]{};
            if (!in.read(header, 36) || std::string_view(header, 4) != std::string_view("BSA\0", 4)) { return 0; }
            auto u32 = [&](int at) { std::uint32_t v; std::memcpy(&v, header + at, 4); return v; };
            if (u32(4) != 105) { return 0; }
            const auto offset = u32(8), flags = u32(12), folders = u32(16), files = u32(20), nameLength = u32(28);
            const bool archiveCompressed = (flags & 4) != 0; // 0.7.75: per file, bit 30 of the size flips this
            if (!(flags & 1) || !(flags & 2) || folders > 2'000'000 || files > 5'000'000 || nameLength > 400'000'000) { return 0; }
            in.seekg(offset);
            std::vector<std::uint32_t> counts(folders);
            for (std::uint32_t i = 0; i < folders; ++i) {
                char rec[24];
                if (!in.read(rec, 24)) { return 0; }
                std::memcpy(&counts[i], rec + 8, 4);
            }
            struct Pending { std::string plugin, voice; std::uint32_t first, count; };
            std::vector<Pending> wanted;
            std::vector<std::uint32_t> sizes(files);
            std::vector<bool> compressed(files);
            std::uint32_t fileIndex = 0;
            for (std::uint32_t i = 0; i < folders; ++i) {
                const int len = in.get();
                if (len <= 0) { return 0; }
                std::string name(static_cast<std::size_t>(len), '\0');
                if (!in.read(name.data(), len)) { return 0; }
                if (!name.empty() && name.back() == '\0') { name.pop_back(); }
                for (std::uint32_t k = 0; k < counts[i]; ++k) {
                    char rec[16];
                    if (!in.read(rec, 16) || fileIndex >= files) { return 0; }
                    std::uint32_t size;
                    std::memcpy(&size, rec + 8, 4);
                    compressed[fileIndex] = archiveCompressed != ((size & 0x40000000) != 0);
                    sizes[fileIndex++] = size & 0x3FFFFFFF;
                }
                std::string plugin, voice;
                if (VoiceFiles::SplitFolder(name, plugin, voice)) { wanted.push_back({plugin, voice, fileIndex - counts[i], counts[i]}); }
            }
            if (wanted.empty()) { return 0; }
            std::string names(nameLength, '\0');
            if (!in.read(names.data(), nameLength)) { return 0; }
            std::vector<std::string_view> list;
            list.reserve(files);
            for (std::size_t at = 0; at < names.size() && list.size() < files;) {
                const auto end = names.find('\0', at);
                if (end == std::string::npos) { break; }
                list.emplace_back(names.data() + at, end - at);
                at = end + 1;
            }
            int added = 0;
            for (const auto& w : wanted) {
                for (std::uint32_t k = 0; k < w.count && w.first + k < list.size(); ++k) {
                    Add(w.plugin, w.voice, std::string(list[w.first + k]), sizes[w.first + k], compressed[w.first + k]);
                    ++added;
                }
            }
            return added;
        }

        void BuildIndex()
        {
            const auto start = std::chrono::steady_clock::now();
            int archives = 0, packed = 0, loose = 0, skipped = 0;
            std::error_code error;
            // 1.1.0-test18 (item 129): stepped with increment(error). A range-for steps with ++, which throws, outside the
            // try below and on a detached thread: that would end the game.
            fs::directory_iterator archive("Data", error);
            for (const fs::directory_iterator end; !error && archive != end; archive.increment(error)) {
                try {
                    const auto& entry = *archive;
                    std::error_code entryError;
                    if (!entry.is_regular_file(entryError) || VoiceFiles::Lower(entry.path().extension().string()) != ".bsa") { continue; }
                    const auto name = VoiceFiles::Lower(entry.path().filename().string());
                    if (name.find("textures") != std::string::npos || name.find("meshes") != std::string::npos) { continue; }
                    const int n = ReadArchive(entry.path());
                    if (n > 0) { ++archives; packed += n; }
                } catch (...) { ++skipped; } // 0.7.75: a name the narrow conversion cannot hold must not end the thread
            }
            const fs::path root = fs::path("Data") / "Sound" / "Voice";
            error.clear();
            // 0.7.75: one unreadable entry no longer ends the walk (its own error code), and the path is split as text:
            // fs::relative resolves the real path, which under MO2's virtual file system is mods\<mod>\Sound\...,
            // not Data\..., so every loose file was skipped (full LoreRim: 0 of 56,690).
            for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, error);
                 !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
                try {
                    std::error_code entryError;
                    if (!it->is_regular_file(entryError)) { continue; }
                    std::string plugin, voice;
                    if (!VoiceFiles::SplitFolder(VoiceFiles::BelowData(it->path().parent_path().generic_string()), plugin, voice)) { continue; }
                    const auto size = it->file_size(entryError);
                    AddLoose(plugin, voice, it->path().filename().string(), entryError ? 0u : static_cast<std::uint32_t>(std::min<std::uintmax_t>(size, 0xFFFFFFFF)));
                    ++loose;
                } catch (...) { ++skipped; }
            }
            indexState.store(2, std::memory_order_release);
            Log(std::format("Voice line index: {} lines in {} archives, {} loose files, {} voice folders, {} names skipped ({} ms).", packed, archives, loose,
                index.size(), skipped, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
        }

        // 0.7.75: the preview lines Play may use: never one in a compressed archive (the game's audio thread crashed
        // streaming one, full LoreRim batch 3). Everyday lines first.
        std::vector<const Line*> Playable(const Folder& folder)
        {
            std::vector<const Line*> pool;
            for (const auto* list : {&folder.everyday, &folder.other}) {
                for (const auto& line : *list) { if (!line.compressed) { pool.push_back(&line); } }
                if (!pool.empty()) { break; }
            }
            return pool;
        }
        // ---- 0.7.78 (B5) greetings an Actor could say, read from the game's greeting lines (topics of subtype
        // Hello) and their conditions; the rule is GreetingRules.h. The conditions are in memory after the game loads
        // (only the spoken text is read from the files on demand). Built once, on the main thread, on first use. ----
        std::mutex greetingMutex;
        bool greetingsBuilt = false;
        std::vector<std::vector<Greetings::Item>> greetingLines;
        std::unordered_map<const RE::BGSVoiceType*, int> greetingCounts;

        // 0.7.78 (full LoreRim Part 2): keywords an Actor can have (its record's, and any playable race's).
        std::unordered_set<const RE::BGSKeyword*> builderKeywords;

        void CollectBuilderKeywords()
        {
            builderKeywords.clear();
            const auto add = [](const RE::BGSKeywordForm* form) {
                for (std::uint32_t i = 0; form && i < form->numKeywords; ++i) { if (form->keywords[i]) { builderKeywords.insert(form->keywords[i]); } }
            };
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            for (RE::FormID id = 0x800; id < 0x814; ++id) { add(data->LookupForm<RE::TESNPC>(id, "NPCBuilder.esp")); }
            for (auto* race : data->GetFormArray<RE::TESRace>()) { if (race && race->GetPlayable()) { add(race); } }
        }

        // 0.7.83: `followerState` (recruit lines only): factions / globals whose conditions are taken to be able to pass.
        void AddItems(std::vector<Greetings::Item>& out, const RE::TESCondition& conditions,
            const std::unordered_set<const RE::TESForm*>* followerState = nullptr)
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            for (const auto* c = conditions.head; c; c = c->next) {
                const auto& d = c->data;
                const auto object = d.object.get();
                const bool onSpeaker = object == RE::CONDITIONITEMOBJECT::kSelf && !d.flags.swapTarget;
                Greetings::Item item;
                const auto function = static_cast<std::uint16_t>(d.functionData.function.underlying());
                item.kind = Greetings::KindOf(function, onSpeaker, d.flags.global);
                const bool open = followerState && !d.flags.global &&
                    (function == Greetings::Function::kGetInFaction || function == Greetings::Function::kGetGlobalValue) &&
                    followerState->contains(static_cast<const RE::TESForm*>(d.functionData.params[0]));
                if (open) {
                    item.kind = Greetings::FollowerStateKind(item.kind, true);
                    item.op = static_cast<Greetings::Op>(static_cast<std::uint8_t>(d.flags.opCode));
                    item.value = d.comparisonValue.f;
                    item.isOR = d.flags.isOR;
                    out.push_back(item);
                    continue;
                }
                if (function == Greetings::Function::kGetIsRace) {
                    const auto* form = static_cast<const RE::TESForm*>(d.functionData.params[0]);
                    const auto* race = form && form->GetFormType() == RE::FormType::Race ? static_cast<const RE::TESRace*>(form) : nullptr;
                    item.kind = Greetings::RaceKind(onSpeaker, d.flags.global, !race || race->GetPlayable());
                }
                // 0.7.78 (full LoreRim Part 2: eight mods' greetings looked open to every voice): a keyword the speaker
                // must have counts only if an Actor can have it.
                if (function == Greetings::Function::kHasKeyword && onSpeaker && !d.flags.global) {
                    const auto* form = static_cast<const RE::TESForm*>(d.functionData.params[0]);
                    const bool canHave = form && form->GetFormType() == RE::FormType::Keyword && builderKeywords.contains(static_cast<const RE::BGSKeyword*>(form));
                    item.kind = Greetings::Kind::Known;
                    item.known = Greetings::Compare(canHave ? 1.0F : 0.0F, static_cast<Greetings::Op>(static_cast<std::uint8_t>(d.flags.opCode)), d.comparisonValue.f);
                    // Note: a keyword an Actor can have is also one it may lack; "!= 1" passes then too.
                    if (canHave) { item.kind = Greetings::Kind::Generic; }
                }
                // Not about the speaker: conditions on the player or another reference, and globals, are checked by the
                // game now (player as both subject and target), not assumed to pass.
                const bool aboutOthers = (object == RE::CONDITIONITEMOBJECT::kTarget || object == RE::CONDITIONITEMOBJECT::kRef ||
                    (object == RE::CONDITIONITEMOBJECT::kSelf && d.flags.swapTarget)) && !d.flags.usesAliases;
                if (player && item.kind == Greetings::Kind::Generic && (aboutOthers || function == Greetings::Function::kGetGlobalValue)) {
                    RE::ConditionCheckParams params(player, player);
                    item.kind = Greetings::Kind::Known;
                    item.known = c->IsTrue(params);
                }
                item.op = static_cast<Greetings::Op>(static_cast<std::uint8_t>(d.flags.opCode));
                item.value = d.flags.global ? 1.0F : d.comparisonValue.f;
                item.isOR = d.flags.isOR;
                item.voice = d.functionData.params[0];
                out.push_back(item);
            }
            if (!out.empty()) { out.back().isOR = false; } // the quest's conditions and the line's are joined by AND
        }

        void BuildGreetings()
        {
            if (greetingsBuilt) { return; }
            greetingsBuilt = true;
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            CollectBuilderKeywords();
            int topics = 0, skippedQuests = 0;
            for (auto* topic : data->GetFormArray<RE::TESTopic>()) {
                if (!topic || topic->data.subtype.get() != RE::DIALOGUE_DATA::Subtype::kHello || !topic->topicInfos) { continue; }
                auto* quest = topic->ownerQuest;
                // A quest that is not running gives no greetings now (0.7.78: running only; it was "or starts with the game").
                if (quest && !quest->IsRunning()) { ++skippedQuests; continue; }
                ++topics;
                std::vector<Greetings::Item> questItems;
                if (quest) { AddItems(questItems, quest->objConditions); }
                for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                    auto* info = topic->topicInfos[i];
                    if (!info || info->IsDeleted()) { continue; }
                    auto items = questItems;
                    AddItems(items, info->objConditions);
                    // 0.7.78: lines open to every voice (no voice can fail them) are listed once, for checking.
                    if (Greetings::CouldPass(items, [](const void*) { return false; })) {
                        const auto* file = info->GetFile(0);
                        const char* topicID = topic->GetFormEditorID();
                        const char* questID = quest ? quest->GetFormEditorID() : nullptr;
                        Log(std::format("Greeting open to every voice: INFO {:08X} ({}), topic {}, quest {}.", info->GetFormID(),
                            file ? file->GetFilename() : "?", topicID && *topicID ? topicID : "?", questID && *questID ? questID : "-"));
                    }
                    greetingLines.push_back(std::move(items));
                }
            }
            Log(std::format("Greeting lines read: {} in {} greeting topics ({} topics of quests not running skipped; checked as the game is now).", greetingLines.size(), topics, skippedQuests));
        }

        bool VoiceMatches(const void* param, const RE::BGSVoiceType* voice)
        {
            const auto* form = static_cast<const RE::TESForm*>(param);
            if (!form || !voice) { return false; }
            if (form == voice) { return true; }
            if (form->GetFormType() == RE::FormType::FormList) { return static_cast<const RE::BGSListForm*>(form)->HasForm(voice); }
            return false;
        }

        // Main thread. How many greeting lines an Actor with this voice could say (cached per voice).
        int GreetingsFor(const RE::BGSVoiceType* voice)
        {
            if (!voice) { return 0; }
            std::scoped_lock lock(greetingMutex);
            BuildGreetings();
            if (auto it = greetingCounts.find(voice); it != greetingCounts.end()) { return it->second; }
            int count = 0, written = 0;
            const auto matches = [voice](const void* p) { return VoiceMatches(p, voice); };
            for (const auto& items : greetingLines) {
                if (Greetings::CouldPass(items, matches)) { ++count; } else if (Greetings::NamesVoice(items, matches)) { ++written; }
            }
            greetingCounts.emplace(voice, count);
            const char* id = voice->GetFormEditorID();
            Log(std::format("Voice {}: {} greeting line(s) an Actor could say; {} more written for this voice need a particular character, faction or quest.",
                id && *id ? id : std::format("{:08X}", voice->GetFormID()), count, written));
            return count;
        }

        // ---- 0.7.83 (unique voices, docs/DESIGN-UNIQUE-VOICE-DIALOGUE.md): recruit lines an Actor could say, from
        // the game's "Follow me. I need your help." topics (Skyrim's and Missing Follower Dialogue Edit's copy, if present),
        // with their quests' conditions; follower-state conditions count as able to pass. Under greetingMutex. ----
        bool recruitsBuilt = false;
        std::vector<std::vector<Greetings::Item>> recruitLines;
        std::unordered_map<const RE::BGSVoiceType*, int> recruitCounts;

        void BuildRecruits()
        {
            if (recruitsBuilt) { return; }
            recruitsBuilt = true;
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return; }
            std::unordered_set<const RE::TESForm*> followerState;
            for (const RE::FormID id : {0x05C84Du, 0x05C84Eu, 0x0BCC9Au, 0x0BCC98u}) { // Potential / Current follower, PotentialHireling, PlayerFollowerCount
                if (auto* form = data->LookupForm(id, "Skyrim.esm")) { followerState.insert(form); }
            }
            int topics = 0;
            const std::pair<RE::FormID, const char*> recruitTopics[] = {{0x0B0EE6, "Skyrim.esm"}, {0x00002A, "Missing Follower Dialogue Fix.esp"}};
            for (const auto& [id, plugin] : recruitTopics) {
                auto* topic = data->LookupForm<RE::TESTopic>(id, plugin);
                if (!topic || !topic->topicInfos) { continue; }
                auto* quest = topic->ownerQuest;
                if (quest && !quest->IsRunning()) { continue; }
                ++topics;
                std::vector<Greetings::Item> questItems;
                if (quest) { AddItems(questItems, quest->objConditions, &followerState); }
                for (std::uint32_t i = 0; i < topic->numTopicInfos; ++i) {
                    auto* info = topic->topicInfos[i];
                    if (!info || info->IsDeleted()) { continue; }
                    auto items = questItems;
                    AddItems(items, info->objConditions, &followerState);
                    recruitLines.push_back(std::move(items));
                }
            }
            Log(std::format("Recruit lines read: {} in {} recruit topics.", recruitLines.size(), topics));
        }

        // 0.7.83: candidate voices = every voice Actor Builder can give (its catalog, every adult humanoid voice of the
        // load order, the 20 NPCs' original voices).
        std::vector<RE::BGSVoiceType*> CandidateVoices()
        {
            std::vector<RE::BGSVoiceType*> out;
            std::unordered_set<const RE::BGSVoiceType*> have;
            const auto add = [&](RE::BGSVoiceType* voice) { if (voice && have.insert(voice).second) { out.push_back(voice); } };
            auto* data = RE::TESDataHandler::GetSingleton();
            if (!data) { return out; }
            for (const auto& e : Voices::catalog) { add(data->LookupForm<RE::BGSVoiceType>(e.formID, e.plugin)); }
            for (const auto& e : Extras::Voices()) { add(e.form ? e.form->As<RE::BGSVoiceType>() : nullptr); }
            for (RE::FormID id = 0x800; id < 0x814; ++id) {
                if (auto* base = data->LookupForm<RE::TESNPC>(id, "NPCBuilder.esp")) { add(base->voiceType); }
            }
            return out;
        }

        // Under greetingMutex: counts for all candidates at once (fills the per-voice caches, no per-voice log lines).
        void CountAll(const std::vector<RE::BGSVoiceType*>& voices)
        {
            BuildGreetings();
            BuildRecruits();
            std::vector<const void*> candidates(voices.begin(), voices.end());
            const auto matches = [](const void* param, const void* voice) { return VoiceMatches(param, static_cast<const RE::BGSVoiceType*>(voice)); };
            const auto greetings = Greetings::CountPerVoice(greetingLines, candidates, matches);
            const auto recruits = Greetings::CountPerVoice(recruitLines, candidates, matches);
            for (std::size_t i = 0; i < voices.size(); ++i) {
                greetingCounts.try_emplace(voices[i], greetings[i]);
                recruitCounts.try_emplace(voices[i], recruits[i]);
            }
        }

        int RecruitsFor(const RE::BGSVoiceType* voice)
        {
            if (!voice) { return 0; }
            std::scoped_lock lock(greetingMutex);
            BuildRecruits();
            if (auto it = recruitCounts.find(voice); it != recruitCounts.end()) { return it->second; }
            int count = 0;
            const auto matches = [voice](const void* p) { return VoiceMatches(p, voice); };
            for (const auto& items : recruitLines) { if (Greetings::CouldPass(items, matches)) { ++count; } }
            recruitCounts.emplace(voice, count);
            return count;
        }

        // 0.7.83: Actor Builder's two voice lists (NPCBuilder.esp 0x1401 / 0x1402, behaviour plugin 0.3.28+). Their base
        // array is refilled after every load: not AddForm, whose entries are written into the save and would go stale.
        bool listsPresent = false;

        // 0.7.85 (the vanilla test setup test of 0.7.83, 2026-11-23: no dialogue window with Serana's / Katria's voice): every
        // Actor Builder line needs NPCB_BuilderNPCFaction (NPCBuilder.esp 0x1400). Plugin 0.3.28 puts it on the 20 base
        // records, but an existing save's own copy of those NPCs' faction data wins over the plugin, so the NPCs were not
        // in it. The 20 slot actors are added here after every load / new game (a reference's faction change is saved).
        void JoinBuilderFaction()
        {
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* faction = data ? data->LookupForm<RE::TESFaction>(0x1400, "NPCBuilder.esp") : nullptr;
            if (!faction) { return; }
            int in = 0, added = 0, missing = 0;
            for (RE::FormID id = 0x900; id < 0x914; ++id) {
                auto* actor = data->LookupForm<RE::Actor>(id, "NPCBuilder.esp");
                if (!actor) { ++missing; continue; }
                if (!actor->IsInFaction(faction)) {
                    actor->AddToFaction(faction, 0);
                    ++added;
                }
                if (actor->IsInFaction(faction)) { ++in; }
            }
            Log(std::format("Actors in Actor Builder's dialogue faction: {} of 20 ({} added now{}).", in, added,
                missing ? std::format(", {} slot actors not found", missing) : std::string{}));
        }

        void FillVoiceLists()
        {
            JoinBuilderFaction(); // 0.7.85
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* noGreeting = data ? data->LookupForm<RE::BGSListForm>(0x1401, "NPCBuilder.esp") : nullptr;
            auto* noFollower = data ? data->LookupForm<RE::BGSListForm>(0x1402, "NPCBuilder.esp") : nullptr;
            listsPresent = noGreeting && noFollower;
            if (!listsPresent) {
                Log("Actor Builder's own dialogue lines: the voice lists are not in NPCBuilder.esp (behaviour plugin older than 0.3.28); nothing filled.");
                return;
            }
            const auto start = std::chrono::steady_clock::now();
            const auto voices = CandidateVoices();
            std::scoped_lock lock(greetingMutex);
            CountAll(voices);
            noGreeting->forms.clear();
            noFollower->forms.clear();
            for (auto* voice : voices) {
                if (Greetings::NeedsOwnLines(greetingCounts[voice])) { noGreeting->forms.push_back(voice); }
                if (Greetings::NeedsOwnLines(recruitCounts[voice])) { noFollower->forms.push_back(voice); }
            }
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
            Log(std::format("Actor Builder's own dialogue lines: {} of {} voices have no greeting, {} no recruit line ({} greeting / {} recruit lines checked, {} ms).",
                noGreeting->forms.size(), voices.size(), noFollower->forms.size(), greetingLines.size(), recruitLines.size(), ms));
        }

        // 0.7.78: read again after a save loads (quests, globals and the player change).
        void ForgetGreetings()
        {
            std::scoped_lock lock(greetingMutex);
            greetingsBuilt = false;
            greetingLines.clear();
            greetingCounts.clear();
            recruitsBuilt = false; // 0.7.83
            recruitLines.clear();
            recruitCounts.clear();
        }

        bool OnlyCompressed(const Folder* folder)
        {
            return folder && Playable(*folder).empty() && (!folder->everyday.empty() || !folder->other.empty());
        }

        const Folder* FolderOf(const RE::BGSVoiceType* voice)
        {
            if (!voice || indexState.load(std::memory_order_acquire) != 2) { return nullptr; }
            const char* id = voice->GetFormEditorID();
            if (!id || !*id) { return nullptr; }
            const auto it = index.find(VoiceFiles::Lower(id));
            return it == index.end() ? nullptr : &it->second;
        }

        // The line's words, read the way the game does when an NPC speaks it (the player as speaker). Empty if unknown.
        std::string LineText(const Line& line)
        {
            std::uint32_t formID = 0;
            int response = 0;
            if (!VoiceFiles::ParseLine(line.file, formID, response)) { return {}; }
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* info = data ? data->LookupForm<RE::TESTopicInfo>(formID & 0x00FFFFFF, line.plugin) : nullptr;
            if (!info || !info->parentTopic || !player) { return {}; }
            RE::DialogueItem item = info->GetDialogueData(player); // note: the engine's response list is not freed (small)
            int n = 0;
            for (auto* r : item.responses) {
                if (++n == response && r) { return r->text.c_str() ? std::string(r->text.c_str()) : std::string{}; }
            }
            return {};
        }
    }

    void DataLoaded()
    {
        int expected = 0;
        if (!indexState.compare_exchange_strong(expected, 1)) { return; }
        std::thread(BuildIndex).detach();
    }

    std::string InfoJson(int slot)
    {
        using Prisma::Protocol::Quote;
        auto* data = RE::TESDataHandler::GetSingleton();
        const bool female = Appearance::IsFemale(slot);
        const bool ready = indexState.load(std::memory_order_acquire) == 2;
        std::string json = std::format("{{\"slot\":{},\"female\":{},\"indexing\":{},\"current\":{},\"voices\":[", slot, female, !ready,
            Quote(Appearance::VoiceKey(slot)));
        bool first = true;
        // 0.7.74: follower lines for voices outside Actor Builder's checked list, from the game's own lists: Skyrim's
        // VoicesFollowerAll (vanilla follower lines) and Missing Follower Dialogue Edit's MFMDFFollowerVoiceTypes.
        auto* vanillaFollowers = RE::TESForm::LookupByEditorID<RE::BGSListForm>("VoicesFollowerAll");
        if (!vanillaFollowers && data) { vanillaFollowers = data->LookupForm<RE::BGSListForm>(0xC78E7, "Skyrim.esm"); }
        auto* moreFollowers = RE::TESForm::LookupByEditorID<RE::BGSListForm>("MFMDFFollowerVoiceTypes");
        auto followerGroup = [&](RE::BGSVoiceType* voice) {
            return vanillaFollowers && vanillaFollowers->HasForm(voice) ? 0 : moreFollowers && moreFollowers->HasForm(voice) ? 1 : 2;
        };
        constexpr int kExtra = 99; // 1.1.0-test19: was 3, now the child voices' own group in the catalog
        auto add = [&](const std::string& key, RE::BGSVoiceType* voice, int group) {
            if (!voice) { return; }
            if (group == kExtra) { group = 4 + followerGroup(voice); } // 4/5/6 = extra voice with vanilla / MFDE / no follower lines
            const char* id = voice->GetFormEditorID();
            const auto* file = voice->GetFile(0);
            const auto* folder = FolderOf(voice);
            json += std::string(first ? "" : ",") + "{\"key\":" + Quote(key) + ",\"record\":" + Quote(id ? id : "") + ",\"group\":" + std::to_string(group) +
                ",\"plugin\":" + Quote(file ? std::string(file->GetFilename()) : std::string{}) + ",\"users\":" + Quote(Extras::UsersOf(voice)) +
                ",\"lines\":" + std::to_string(!ready ? -1 : folder ? folder->total : 0) +
                ",\"everyday\":" + std::to_string(!ready ? -1 : folder ? folder->everydayTotal : 0) +
                ",\"greetings\":" + std::to_string(GreetingsFor(voice)) + // 0.7.78 (B5)
                ",\"recruits\":" + std::to_string(RecruitsFor(voice)) + // 0.7.83: recruit lines an Actor could say
                ",\"ownLines\":" + std::string(OwnLinesInstalled() ? "true" : "false") + // 0.7.83: Actor Builder's own silent lines installed
                ",\"compressed\":" + std::string(ready && OnlyCompressed(folder) ? "true" : "false") + "}";
            first = false;
        };
        add("Original", Appearance::VoiceForKey(slot, "Original"), -1);
        for (const auto& e : Voices::catalog) {
            if (e.female != female || !data) { continue; }
            add(std::string(e.key), data->LookupForm<RE::BGSVoiceType>(e.formID, e.plugin), e.group);
        }
        const auto current = Appearance::VoiceKey(slot);
        for (const auto& e : Extras::Voices()) {
            if (e.female != female || (!Settings::allVoices.load() && e.key != current)) { continue; }
            add(e.key, e.form ? e.form->As<RE::BGSVoiceType>() : nullptr, kExtra);
        }
        return json + "]}";
    }

    std::string Play(int slot, const std::string& key)
    {
        using Prisma::Protocol::Quote;
        auto answer = [&](bool ok, const std::string& message, const std::string& text = {}, const std::string& file = {}) {
            return "{\"ok\":" + std::string(ok ? "true" : "false") + ",\"key\":" + Quote(key) + ",\"message\":" + Quote(message) +
                ",\"text\":" + Quote(text) + ",\"file\":" + Quote(file) + "}";
        };
        auto* voice = Appearance::VoiceForKey(slot, key);
        if (!voice) { return answer(false, "That voice is not available for this NPC."); }
        if (indexState.load(std::memory_order_acquire) != 2) { return answer(false, "Still reading the game's voice files. Try again in a moment."); }
        const char* id = voice->GetFormEditorID();
        if (!id || !*id) { return answer(false, "No sample: this voice's record has no editor ID, so its recorded lines cannot be found."); }
        const auto* folder = FolderOf(voice);
        if (!folder) { return answer(false, "No recorded lines found for this voice."); }
        if (OnlyCompressed(folder)) { return answer(false, std::string(kCompressedMessage)); }
        const auto pool = Playable(*folder);
        if (pool.empty()) { return answer(false, folder->total ? "No short line found for this voice (only long or very short recordings)." : "No recorded lines found for this voice."); }
        std::scoped_lock lock(playMutex);
        static std::mt19937 random{std::random_device{}()};
        const Line* line = nullptr;
        for (int tries = 0; tries < 4; ++tries) {
            line = pool[std::uniform_int_distribution<std::size_t>(0, pool.size() - 1)(random)];
            if (line->file != lastFile || pool.size() == 1) { break; }
        }
        lastFile = line->file;
        if (handle.IsValid()) { handle.Stop(); }
        handle = RE::BSSoundHandle();
        auto* audio = RE::BSAudioManager::GetSingleton();
        if (!audio) { return answer(false, "The game's sound system is not available."); }
        const auto path = std::format("Sound\\Voice\\{}\\{}\\{}", line->plugin, VoiceFiles::Lower(id), line->file);
        RE::BSResource::ID resource;
        resource.GenerateFromPath(path.c_str());
        BugReport::SamplePlaying(id); // 0.7.78: written before the sound is loaded, in case that crashes the game
        audio->GetSoundHandleByFile(handle, resource, 0x1A, 0); // 0.7.113: CommonLib v16 name of BuildSoundDataFromFile (same ID 66402/67664)
        const bool played = handle.IsValid() && handle.Play();
        Log(std::format("Preview slot {} voice {}: {} (valid {}, played {}).", slot + 1, id, path, handle.IsValid(), played));
        if (!played) { return answer(false, "The game could not play this line.", {}, line->file); }
        return answer(true, "Playing.", LineText(*line), line->file);
    }

    // 0.7.87 (0.3.29 / 0.3.30 test, 2026-11-24: right after a voice change the first talk sometimes offered no options;
    // cause unproven). When the dialogue window opens on an Actor, log the NPC's voice, whether that voice is in NPC
    // Builder's two voice lists, whether the NPC is in NPCB_BuilderNPCFaction, and whether each of Actor Builder's own
    // dialogue lines (NPCBuilder.esp 0x1410-0x147F, the topic infos only) passes right then (the game's own condition
    // check, speaker as subject and the player as target). A failing line also names the conditions that fail.
    namespace
    {
        std::string FormText(const RE::TESForm* form)
        {
            if (!form) { return "none"; }
            const char* id = form->GetFormEditorID();
            return std::format("{}{:08X}", id && *id ? std::string(id) + " " : std::string{}, form->GetFormID());
        }

        std::string FailingConditions(const RE::TESTopicInfo* info, RE::Actor* speaker, RE::PlayerCharacter* player)
        {
            std::string out;
            int index = 0;
            for (auto* item = info->objConditions.head; item; item = item->next, ++index) {
                RE::ConditionCheckParams params(speaker, player);
                if (item->IsTrue(params)) { continue; }
                const auto& d = item->data;
                out += std::format("{}#{} function {} {}{}", out.empty() ? "" : ", ", index,
                    static_cast<int>(d.functionData.function.get()),
                    d.flags.global ? std::string("global") : std::format("{:g}", d.comparisonValue.f), d.flags.isOR ? " (OR)" : "");
            }
            return out.empty() ? "none on their own (the OR groups fail together)" : out;
        }

        void ProbeDialogue()
        {
            auto* topics = RE::MenuTopicManager::GetSingleton();
            auto speakerRef = topics ? topics->speaker.get() : RE::NiPointer<RE::TESObjectREFR>{};
            auto* speaker = speakerRef ? speakerRef->As<RE::Actor>() : nullptr;
            auto* data = RE::TESDataHandler::GetSingleton();
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!speaker || !data || !player) { return; }
            int slot = -1;
            for (int i = 0; i < 20; ++i) {
                if (data->LookupForm<RE::Actor>(static_cast<RE::FormID>(0x900 + i), "NPCBuilder.esp") == speaker) { slot = i; break; }
            }
            if (slot < 0) { return; }
            auto* base = speaker->GetActorBase();
            auto* voice = base ? base->voiceType : nullptr;
            auto* noGreeting = data->LookupForm<RE::BGSListForm>(0x1401, "NPCBuilder.esp");
            auto* noFollower = data->LookupForm<RE::BGSListForm>(0x1402, "NPCBuilder.esp");
            auto* faction = data->LookupForm<RE::TESFaction>(0x1400, "NPCBuilder.esp");
            auto* quest = data->LookupForm<RE::TESQuest>(0x1403, "NPCBuilder.esp");
            const auto inList = [voice](RE::BGSListForm* list) { return !list ? std::string("list missing") : voice && list->HasForm(voice) ? std::string("yes") : std::string("no"); };
            Log(std::format("[dialogue probe] Dialogue window opened on slot {} ({}): voice {}; in no-greeting list: {}; in no-follower-lines list: {}; in NPCB_BuilderNPCFaction: {}; NPCBDialogueQuest running: {}.",
                slot + 1, speaker->GetDisplayFullName() ? speaker->GetDisplayFullName() : "", FormText(voice), inList(noGreeting), inList(noFollower),
                !faction ? std::string("faction missing") : speaker->IsInFaction(faction) ? std::string("yes") : std::string("no"),
                !quest ? std::string("quest missing") : quest->IsRunning() ? std::string("yes") : std::string("no")));
            int lines = 0, passing = 0;
            const bool detailed = Settings::detailedLog.load(); // 1.0.0: one line per dialogue line only with "Detailed log"
            for (RE::FormID id = 0x1410; id < 0x1480; ++id) {
                auto* info = data->LookupForm<RE::TESTopicInfo>(id, "NPCBuilder.esp");
                if (!info || info->GetFormType() != RE::FormType::Info) { continue; }
                ++lines;
                const bool passes = info->objConditions.IsTrue(speaker, player);
                if (passes) { ++passing; }
                if (detailed) Log(std::format("[dialogue probe]   line {:04X}: {}{}", id, passes ? "passes" : "does not pass",
                    passes ? std::string{} : " (failing conditions: " + FailingConditions(info, speaker, player) + ")"));
            }
            Log(std::format("[dialogue probe] Slot {}: {} of Actor Builder's {} dialogue lines pass right now.", slot + 1, passing, lines));
        }

        class DialogueProbeSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
            {
                if (!event || !event->opening || event->menuName != RE::DialogueMenu::MENU_NAME) { return RE::BSEventNotifyControl::kContinue; }
                // A frame later, on the main thread: the topic list and the speaker are set by then.
                if (auto* tasks = SKSE::GetTaskInterface()) { tasks->AddTask([] { ProbeDialogue(); }); }
                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void RegisterDialogueProbe()
    {
        static DialogueProbeSink sink;
        static bool registered = false;
        if (registered) { return; }
        if (auto* ui = RE::UI::GetSingleton()) {
            ui->AddEventSink<RE::MenuOpenCloseEvent>(&sink);
            registered = true;
            Log("Dialogue probe registered (logs Actor Builder's dialogue conditions when an Actor's dialogue window opens).");
        }
    }

    bool OwnLinesInstalled()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        return data && data->LookupForm<RE::BGSListForm>(0x1401, "NPCBuilder.esp") && data->LookupForm<RE::BGSListForm>(0x1402, "NPCBuilder.esp");
    }

    void GameLoaded()
    {
        ForgetGreetings();
        // 0.7.83: one frame later, so a new game's start-up quests are running when greetings are read.
        if (auto* tasks = SKSE::GetTaskInterface()) { tasks->AddTask([] { FillVoiceLists(); }); } else { FillVoiceLists(); }
    }

    void Stop()
    {
        std::scoped_lock lock(playMutex);
        if (handle.IsValid()) { handle.Stop(); }
    }

    bool Playing()
    {
        std::scoped_lock lock(playMutex);
        return handle.IsValid() && handle.IsPlaying();
    }
}
