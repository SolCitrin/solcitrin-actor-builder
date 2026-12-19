#pragma once
#include "StartupState.h"
#include "VoiceCatalog.h"
#include "CombatStyleCatalog.h"
#include "ClassCatalog.h"
#include "NotificationLog.h"
#include "Presets.h"
#include "FollowerRoute.h"
#include "RaceTable.h"
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace NPCB::Actions
{
    struct Request
    {
        int slot;
        int action; // 0 deploy, 1 recall, 2 rename, 3 race, 4 reset, 5 voice, 6 social, 7 combat style, 8 class, 9 revive, 10 load preset, 12 follower command (0.7.88; newName = recruit / wait / follow / dismiss), 13 Prepare to uninstall, 14 Reset Clothes (1.2.1-test1, roadmap 167). 11 (keep look, 0.7.80) was removed in 0.7.94: no button sent it after 0.7.81, so the number stays unused
        std::string name;
        std::uint64_t generation;
        std::string newName;
        bool keepFace = false; // race only: carry the current human face over
        bool noVampireFace = false; // 0.7.101 race only ("+noface"): Remove the vampire face (human, elf, orc vampire race)
    };
    inline std::mutex mutex;
    inline std::optional<Request> selection;
    inline std::optional<Request> queued;
    inline std::string result;
    inline std::uint64_t stateGeneration = 0;
    // 0.7.35 group edit: the rest of a confirmed group action (one request per NPC; the first one is `queued`),
    // run one after another after the menu closes, and the per-NPC answers collected so far.
    inline std::vector<Request> groupRest;
    inline std::string groupSummary;
    inline bool groupActive = false;

    inline void Synchronize()
    {
        // Caller holds mutex. Do not carry selection/result into another save.
        const auto token = Startup::generation.load();
        if (stateGeneration != token) {
            selection.reset();
            queued.reset();
            result.clear();
            groupRest.clear();
            groupSummary.clear();
            groupActive = false;
            stateGeneration = token;
        }
    }
    inline bool Available()
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        return Startup::gameLoaded.load() && Startup::status.load() == Startup::Status::Ready &&
            !Startup::pending.load() && !Startup::inFlight.load() && !queued;
    }
    inline bool HasQueued()
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        return queued.has_value();
    }
    inline void Select(int slot, int action, const std::string& name)
    {
        if (slot < 0 || slot >= 20 || action < 0 || action > 14 || action == 11 || !Available()) {
            return;
        }
        std::scoped_lock lock(mutex);
        Synchronize();
        selection = Request{slot, action, name, stateGeneration, {}};
    }
    inline std::optional<Request> Selected()
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        return selection;
    }
    inline void Cancel()
    {
        std::scoped_lock lock(mutex);
        selection.reset();
    }
    inline bool ValidName(const std::string& name)
    {
        if (name.empty() || name.size() > 64) { return false; }
        bool visible = false;
        for (unsigned char c : name) {
            if (c < 32 || c == 127) { return false; }
            visible = visible || c != ' ';
        }
        return visible;
    }
    // 0.7.95: the 20 keys of the shared race table (each race and its vampire race, e.g. "NordVampire"); exact spelling.
    inline bool ValidRace(const std::string& key) { return RaceTable::ValidKey(key) || RaceTable::ValidChildKey(key); } // 1.0.1-test7: + "NordChild" etc.
    // 0.7.101: "<race>[+keep][+noface]" -> the race key and the two flags. "+noface" (Remove the vampire face) only with a
    // human, elf or orc vampire race.
    inline bool SplitRace(const std::string& text, std::string& race, bool& keep, bool& noFace)
    {
        constexpr std::string_view keepTag = "+keep", faceTag = "+noface";
        race = text;
        keep = noFace = false;
        if (race.size() > faceTag.size() && race.ends_with(faceTag)) { noFace = true; race.resize(race.size() - faceTag.size()); }
        if (race.size() > keepTag.size() && race.ends_with(keepTag)) { keep = true; race.resize(race.size() - keepTag.size()); }
        return ValidRace(race) && (!noFace || RaceTable::FaceOptionalKey(race)) && !(keep && RaceTable::ValidChildKey(race));
    }
    // 0.7.12 social text: "F<0|1>M<0|1>R<-4..4>" = follower eligible, marriage
    // eligible, relationship rank with the player. Exact form only.
    inline bool ParseSocial(const std::string& text, bool& follower, bool& marriage, int& rank)
    {
        if (text.size() < 6 || text.size() > 7 || text[0] != 'F' || text[2] != 'M' || text[4] != 'R') { return false; }
        if ((text[1] != '0' && text[1] != '1') || (text[3] != '0' && text[3] != '1')) { return false; }
        const bool negative = text.size() == 7;
        if (negative && text[5] != '-') { return false; }
        const char digit = text.back();
        if (digit < '0' || digit > '4') { return false; }
        follower = text[1] == '1';
        marriage = text[3] == '1';
        rank = negative ? -(digit - '0') : digit - '0';
        if (negative && rank == 0) { return false; }
        return true;
    }
    inline bool Confirm(const std::string& newName = {})
    {
        if (!Available()) {
            return false;
        }
        std::scoped_lock lock(mutex);
        Synchronize();
        if (!selection || queued) {
            return false;
        }
        if (selection->action == 2) {
            if (!ValidName(newName)) { return false; }
            selection->newName = newName;
        }
        if (selection->action == 3) {
            // "<race>" = racial starter face; "<race>+keep" = keep current face; 0.7.101 "+noface" = Remove the vampire face.
            std::string race;
            bool keepFace = false, noFace = false;
            if (!SplitRace(newName, race, keepFace, noFace)) { return false; }
            selection->newName = race;
            selection->keepFace = keepFace;
            selection->noVampireFace = noFace;
        }
        if ((selection->action == 4 || selection->action == 9 || selection->action == 13 || selection->action == 14) && !newName.empty()) { return false; } // 0.7.120: 13 = Prepare to uninstall; 1.2.1-test1: 14 = Reset Clothes
        if (selection->action == 6) {
            bool follower = false, marriage = false;
            int rank = 0;
            if (!ParseSocial(newName, follower, marriage, rank)) { return false; }
            selection->newName = newName;
        }
        if (selection->action == 5) {
            // Catalog key or "Original"; the sex check happens in the native.
            if (!Voices::Valid(newName)) { return false; }
            selection->newName = newName;
        }
        if (selection->action == 8) {
            // Catalog key or "Original".
            if (!Classes::Valid(newName)) { return false; }
            selection->newName = newName;
        }
        if (selection->action == 10) {
            // 0.7.41: a preset folder id (Presets::ValidId); the sex check happened before the selection.
            if (!Presets::ValidId(newName)) { return false; }
            selection->newName = newName;
        }
        if (selection->action == 12) {
            // 0.7.88 front door: the follower router's command.
            if (!FollowerRoute::Parse(newName)) { return false; }
            selection->newName = newName;
        }
        if (selection->action == 7) {
            // Catalog key or "Original".
            if (!CombatStyles::Valid(newName)) { return false; }
            selection->newName = newName;
        }
        // 1.1.0-test35 (item 163): whatever an earlier group action left behind never runs along with a new action.
        groupRest.clear();
        groupSummary.clear();
        groupActive = false;
        queued = selection;
        selection.reset();
        result = "Action queued - close the menu to execute.";
        return true;
    }
    // 0.7.35: a group action (deploy 0, recall 1, reset 4, revive 9) for several NPCs; the menu then closes.
    inline bool QueueGroup(std::vector<Request> requests)
    {
        if (requests.empty() || !Available()) { return false; }
        std::scoped_lock lock(mutex);
        Synchronize();
        if (queued) { return false; }
        for (auto& request : requests) { request.generation = stateGeneration; }
        queued = requests.front();
        groupRest.assign(requests.begin() + 1, requests.end());
        groupSummary.clear();
        groupActive = true;
        selection.reset();
        result = "Group action queued - close the menu to execute.";
        return true;
    }
    inline bool GroupActive()
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        return groupActive;
    }
    // Records one NPC's answer and hands out the next request; at the end the collected answers become the result.
    inline std::optional<Request> TakeGroupNext(std::uint64_t token, const std::string& line)
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        if (!groupActive || token != stateGeneration) { return {}; }
        groupSummary += (groupSummary.empty() ? "" : "\n") + line;
        if (groupRest.empty()) {
            groupActive = false;
            result = groupSummary;
            return {};
        }
        auto next = groupRest.front();
        groupRest.erase(groupRest.begin());
        return next;
    }
    inline void DiscardGroup()
    {
        std::scoped_lock lock(mutex);
        groupRest.clear();
        groupSummary.clear();
        groupActive = false;
    }
    // 1.1.0-test35 (item 163): `request` could not be started. A group action ends here: its waiting NPCs are dropped (they
    // used to stay armed and ran after the next single action) and named in the answer. True when it was a group action.
    inline bool Refuse(const Request& request, std::string message)
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        if (request.generation != stateGeneration) { return false; }
        const bool group = groupActive;
        if (group) {
            message += " Group action stopped. Not done: " + request.name;
            for (const auto& rest : groupRest) { message += ", " + rest.name; }
            message += ".";
        }
        NotificationLog::Add(message);
        result = group && !groupSummary.empty() ? groupSummary + "\n" + message : message;
        groupRest.clear();
        groupSummary.clear();
        groupActive = false;
        return group;
    }
    // Parses "<code>:<slot>,<slot>,..." (code 0, 1, 4 or 9; slots 0-19, no repeats).
    // "<code>:<slots>" (0 deploy, 1 recall, 4 reset, 9 revive) or, 0.7.58 group race change, "3:<race key>:<slots>",
    // or, 0.7.88 follower router, "F:<recruit|wait|follow|dismiss>:<slots>" (code 12; the command comes back in race).
    // 0.7.101: "3:<race key>+noface:<slots>" = the group race change with Remove the vampire face (noFace).
    inline bool ParseGroup(const std::string& text, int& code, std::vector<int>& slots, std::string& race, bool& noFace)
    {
        slots.clear();
        race.clear();
        noFace = false;
        const auto colon = text.find(':');
        if (colon != 1 || text.size() < 3) { return false; }
        code = text[0] == 'F' ? 12 : text[0] - '0';
        if (code != 0 && code != 1 && code != 3 && code != 4 && code != 9 && code != 12) { return false; }
        std::size_t start = 2;
        if (code == 3 || code == 12) {
            const auto second = text.find(':', 2);
            if (second == std::string::npos) { return false; }
            race = text.substr(2, second - 2);
            bool keep = false;
            if (code == 3 ? !SplitRace(std::string(race), race, keep, noFace) || keep : !FollowerRoute::Parse(race)) { return false; }
            start = second + 1;
        }
        while (start <= text.size()) {
            const auto end = text.find(',', start);
            const auto part = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
            if (part.empty() || part.size() > 2) { return false; }
            int slot = 0;
            for (char c : part) { if (c < '0' || c > '9') { return false; } slot = slot * 10 + (c - '0'); }
            if (slot > 19) { return false; }
            for (int seen : slots) { if (seen == slot) { return false; } }
            slots.push_back(slot);
            if (end == std::string::npos) { break; }
            start = end + 1;
        }
        return !slots.empty();
    }
    inline bool ParseGroup(const std::string& text, int& code, std::vector<int>& slots, std::string& race)
    {
        bool noFace = false;
        return ParseGroup(text, code, slots, race, noFace);
    }
    inline bool ParseGroup(const std::string& text, int& code, std::vector<int>& slots)
    {
        std::string race;
        return ParseGroup(text, code, slots, race) && code != 3 && code != 12;
    }
    // 0.7.23: slot of a confirmed Reset waiting for the menu to close (its unsaved behaviour edits are dropped), or -1.
    inline int QueuedResetSlot()
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        return queued && queued->action == 4 ? queued->slot : -1;
    }
    inline std::optional<Request> TakeOnClose()
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        selection.reset(); // Closing without confirmation cancels the proposal.
        auto request = queued;
        queued.reset();
        return request;
    }
    // log false: the lines are already in the notification log (0.7.47: the after-menu chain logs each answer itself).
    inline void Complete(std::uint64_t token, std::string message, bool log = true)
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        if (token == stateGeneration) {
            if (log) { NotificationLog::Add(message); } // 0.7.37: after-close answers in the notification log
            result = std::move(message);
        }
    }
    inline std::string Result()
    {
        std::scoped_lock lock(mutex);
        Synchronize();
        return result;
    }
}