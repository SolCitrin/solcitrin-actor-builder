#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// 0.7.88 front door, step 1 (docs/RESEARCH-ONE-PLACE-TO-RECRUIT.md option E): the rules of Actor Builder's one router for
// Recruit / Wait / Follow / Dismiss, with no game types so the native tests can check them. FollowerRouter.cpp reads the
// facts from the game afresh on every command (never cached) and does what Plan() says.
namespace NPCB::FollowerRoute
{
    enum class Command { Recruit, Wait, Follow, Dismiss };

    // 0.7.123 (test 0822 logs, 2026-12-04): any capitals. Papyrus keeps ONE spelling of each string, the first the game
    // saw in any case, so our script's "dismiss" reached the DLL as "Dismiss" once SeverActions had used that spelling,
    // and the dialogue line fell back to the old code.
    inline bool SameIgnoringCase(std::string_view a, std::string_view b)
    {
        if (a.size() != b.size()) { return false; }
        for (std::size_t i = 0; i < a.size(); ++i) {
            auto x = a[i], y = b[i];
            if (x >= 'A' && x <= 'Z') { x = static_cast<char>(x - 'A' + 'a'); }
            if (y >= 'A' && y <= 'Z') { y = static_cast<char>(y - 'A' + 'a'); }
            if (x != y) { return false; }
        }
        return true;
    }

    inline std::optional<Command> Parse(std::string_view text)
    {
        if (SameIgnoringCase(text, "recruit")) { return Command::Recruit; }
        if (SameIgnoringCase(text, "wait")) { return Command::Wait; }
        if (SameIgnoringCase(text, "follow")) { return Command::Follow; }
        if (SameIgnoringCase(text, "dismiss")) { return Command::Dismiss; }
        return {};
    }
    inline const char* Name(Command c)
    {
        switch (c) {
        case Command::Recruit: return "recruit";
        case Command::Wait: return "wait";
        case Command::Follow: return "follow";
        default: return "dismiss";
        }
    }

    // Who leads the NPC right now. NFF and SeverActions are detected already; routing to them is step 3, so for now
    // their followers get the state set directly (and a log line says so).
    enum class Leader { Nobody, Vanilla, SFF, NFF, SeverActions };
    inline const char* Name(Leader l)
    {
        switch (l) {
        case Leader::Vanilla: return "vanilla follower quest";
        case Leader::SFF: return "Simple Follower Framework";
        case Leader::NFF: return "Nether's Follower Framework";
        case Leader::SeverActions: return "SeverActions";
        default: return "nobody";
        }
    }

    // DialogueFollower (Skyrim.esm 0x750BA) aliases: 0 = Follower (vanilla's one seat, SFF's main seat), 1 = Animal,
    // 2..8 = SFF's ExtraFollower01-07 (read from Simple Follower Framework.esp).
    inline bool IsFollowerSeat(int aliasID) { return aliasID == 0 || (aliasID >= 2 && aliasID <= 8); }

    // SeverActions' "frameworkMode" setting: 0 = SeverActions leads the followers it recruits, 1 = Tracking (it leads
    // nobody). Read afresh before every command and sweep; -1 = not installed or could not be read.
    enum class SaMode { Unknown = -1, Leads = 0, Tracking = 1 };
    inline const char* Name(SaMode m) { return m == SaMode::Tracking ? "Tracking" : m == SaMode::Leads ? "SeverActions leads" : "unknown"; }

    struct Facts
    {
        bool sffInstalled = false;     // Simple Follower Framework.esp loaded
        int seat = -1;                 // the NPC's DialogueFollower follower seat (alias id), -1 none
        bool nffSeat = false;          // in an alias of NFF's controller quest
        bool saClaims = false;         // SeverActions' busy bit 1 ("led by it"): only a claim, see SaReallyLeads
        SaMode saMode = SaMode::Unknown;
        bool teammate = false;
        bool waiting = false;          // WaitingForPlayer != 0
        bool vanillaSeatTaken = false; // alias 0 holds another living NPC
        bool dialogueWithOther = false;// a dialogue window is open with a different NPC (SFF would pick that one)
        bool scriptReplaced = false;   // DialogueFollowerScript has functions vanilla's hasn't (a framework replaced it)
        bool unavailable = false;      // dead, disabled or not loaded
    };

    // 0.7.89 (0.7.88 test: SFF=false on every call in the vanilla test setup): Simple Follower Framework.esp is a LIGHT plugin
    // (ESL flag), and 0.7.88 only searched the full plugins. SFF counts as present when any of these holds: its plugin is
    // loaded (full or light), the follower quest has SFF's extra seats (aliases 2-8), or the follower script has SFF's
    // own functions. Any one is enough, so a renamed plugin or an older SFF still counts.
    inline bool SffPresent(bool pluginLoaded, bool questHasExtraSeats, bool scriptHasSffFunctions)
    {
        return pluginLoaded || questHasExtraSeats || scriptHasSffFunctions;
    }

    // 0.7.104: busy bit 1 alone is not trusted. In Tracking mode SeverActions leads nobody, yet its chat "Follow" sets
    // bit 1 on an NPC it doesn't lead (LoreRim 2026-11-29: bit 1, no teammate, no seat, CurrentFollowerFaction -2, and
    // Actor Builder answered "already following" while nobody led her). A follower SeverActions really leads (its own
    // mode's RegisterFollower) is always a teammate, so bit 1 counts only with the teammate flag and outside Tracking
    // mode. Mode unreadable: the teammate flag decides.
    inline bool SaReallyLeads(const Facts& f) { return f.saClaims && f.teammate && f.saMode != SaMode::Tracking; }

    inline Leader WhoLeads(const Facts& f)
    {
        if (f.nffSeat) { return Leader::NFF; }
        if (IsFollowerSeat(f.seat)) {
            if (f.sffInstalled) { return Leader::SFF; }
            if (f.seat == 0) { return Leader::Vanilla; }
        }
        if (SaReallyLeads(f)) { return Leader::SeverActions; }
        return Leader::Nobody;
    }

    enum class Step
    {
        Unavailable,  // dead / disabled / not loaded
        Already,      // recruit: someone already leads them
        NotFollowing, // wait / follow / dismiss: not a follower at all
        CallSFF,      // recruit: SFF SetFollower (SFF checks its own limit); commands: SFF_SetLastSpeaker + the command
        CallVanilla,  // recruit: vanilla SetFollower; commands: vanilla's (alias 0 holds this NPC)
        CapReached,   // recruit without SFF while vanilla's one seat holds someone else
        SetDirect,    // nobody Actor Builder can call seats them: set WaitingForPlayer / teammate directly
    };

    inline Step Plan(Command c, const Facts& f)
    {
        if (f.unavailable) { return Step::Unavailable; }
        const auto leader = WhoLeads(f);
        if (c == Command::Recruit) {
            if (leader != Leader::Nobody) { return Step::Already; }
            // A teammate nobody leads (an orphan), or an NPC SeverActions only claims (0.7.104), is seated like anyone else.
            if (f.sffInstalled) { return Step::CallSFF; }
            // A framework Actor Builder doesn't know may have replaced vanilla's script (and its one-seat limit): never
            // refuse on its behalf; call SetFollower and let the check afterwards tell.
            return f.vanillaSeatTaken && !f.scriptReplaced ? Step::CapReached : Step::CallVanilla;
        }
        if (leader == Leader::Nobody && !f.teammate) { return Step::NotFollowing; }
        // Wrong-follower fix: SFF's and vanilla's commands take no NPC, so they are called only when that framework
        // seats this NPC, and SFF only when no dialogue window with someone else is open.
        if (leader == Leader::SFF && !f.dialogueWithOther) { return Step::CallSFF; }
        if (leader == Leader::Vanilla) { return Step::CallVanilla; }
        return Step::SetDirect;
    }

    // Did the command take effect? (checked right after the call, and again about 1 s later)
    // 0.7.91: a dismissal also needs the follower seat empty (a seat left behind keeps the follow package running).
    inline bool TookEffect(Command c, const Facts& after)
    {
        switch (c) {
        case Command::Recruit: return after.teammate && (IsFollowerSeat(after.seat) || after.nffSeat || SaReallyLeads(after));
        case Command::Wait: return after.waiting;
        case Command::Follow: return !after.waiting;
        default: return !after.teammate && !IsFollowerSeat(after.seat);
        }
    }

    // ---- 0.7.91 front door, step 2: chat hand-over, orphan sweep, SeverActions mode switches ----
    // SeverActions' busy bits (API/NATIVE_API.md): 1 = it leads the NPC, 1024 = on its roster (informational). Any
    // other bit (waiting, travelling, custody, captive, brawl, schedule hold, ...) means SeverActions holds the NPC for
    // something else, and its API asks other plugins to leave that NPC alone.
    constexpr std::uint32_t kSaLeads = 1, kSaRoster = 1024;
    inline bool SaHoldsForSomethingElse(std::uint32_t bits) { return (bits & ~(kSaLeads | kSaRoster)) != 0; }

    struct SweepFacts
    {
        Facts facts;
        bool saInstalled = false;
        SaMode saMode = SaMode::Unknown;
        std::uint32_t saBits = 0;
        bool currentFollower = false;    // in CurrentFollowerFaction (rank >= 0)
        bool chatRecruitRecent = false;  // SeverActions sent "recruit" for this NPC in the last 20 s
        bool chatDismissRecent = false;  // SeverActions sent "dismiss" for this NPC in the last 20 s
        bool chatFollowRecent = false;   // 0.7.104: SeverActions sent "follow" for this NPC in the last 20 s
        bool jobRunning = false;         // a router command for this NPC hasn't finished yet
    };

    enum class Fix
    {
        None,
        Seat,          // a follower nobody leads: recruit them through the recruit leader (SFF, else vanilla)
        FinishDismiss, // dismissed in chat but still a teammate: finish it (teammate off, dismissed faction, wait off)
        ClearSeat,     // still in a follower seat but no longer a teammate: dismiss them through the seat's framework
    };
    inline const char* Name(Fix f)
    {
        switch (f) {
        case Fix::Seat: return "seat in the follower framework";
        case Fix::FinishDismiss: return "finish the dismissal";
        case Fix::ClearSeat: return "clear the follower seat left behind";
        default: return "nothing";
        }
    }

    // What the sweep does for one Actor. A fix runs only when two reads about 4 s apart give the same answer
    // (FollowerRouter.cpp), so states the other mods pass through for a moment are never "fixed".
    inline Fix SweepFix(const SweepFacts& s)
    {
        auto f = s.facts;
        f.saMode = s.saMode;
        if (f.unavailable || s.jobRunning) { return Fix::None; }
        const auto leader = WhoLeads(f);
        if (leader == Leader::NFF || leader == Leader::SeverActions) { return Fix::None; }
        if (SaHoldsForSomethingElse(s.saBits)) { return Fix::None; }
        const bool roster = (s.saBits & kSaRoster) != 0;
        if (leader == Leader::SFF || leader == Leader::Vanilla) {
            // Seated and a teammate: a normal follower. Seated, not a teammate, and not on SeverActions' roster: a
            // dismissal that cleared the teammate flag but not the seat.
            return !f.teammate && !roster ? Fix::ClearSeat : Fix::None;
        }
        // Nobody leads them.
        if (f.saClaims) {
            // 0.7.104: SeverActions claims them (bit 1) but leads nobody (Tracking): its chat "Follow" or recruit left
            // them registered but unled. Seated only right after that chat event (SeverActions' wheel Dismiss leaves
            // bit 1 set too, and that NPC must stay dismissed); never in its own mode or with the mode unreadable, and
            // never dismissed by the sweep while SeverActions claims them.
            if (s.saMode != SaMode::Tracking) { return Fix::None; }
            return s.chatRecruitRecent || s.chatFollowRecent ? Fix::Seat : Fix::None;
        }
        if (roster) {
            // SeverActions counts them as a companion but leads nobody (Tracking). Never in its own mode: there it
            // leads them itself, and a second follow package would fight its own.
            if (s.saMode != SaMode::Tracking) { return Fix::None; }
            // A teammate it let go of (a switch from its own mode to Tracking keeps the teammate flag), or a chat
            // recruit, which in Tracking mode makes no teammate. The second only right after SeverActions' recruit
            // event: for a few seconds after any other dismissal SeverActions still lists the NPC too.
            return f.teammate || s.chatRecruitRecent ? Fix::Seat : Fix::None;
        }
        // A teammate that nobody leads and SeverActions doesn't list: SeverActions dismissed them in chat (it clears the
        // follower seat, and with it the seat's CurrentFollowerFaction, but leaves the teammate flag on a follower it
        // didn't lead) and won't adopt them again (its "dismissed" mark). Any other teammate SeverActions would have
        // adopted within ~2 s, so the 4 s second read tells them apart. 0.7.92: no CurrentFollowerFaction condition
        // (0.7.91 had one; the faction leaves with the seat, so a save with such an NPC was never cleaned up at load).
        // Without SeverActions, nothing here knows who made them a teammate: left alone.
        if (f.teammate && s.saInstalled) { return Fix::FinishDismiss; }
        return Fix::None;
    }

    // ---- 0.7.107 (user 2026-12-01) ----
    // SkyrimNet's chat "accompany" (ACCOMPANYTARGET, SeverActions' casual follow) registers SkyrimNet package
    // "FollowPlayer" (SkyrimNet_PlayerFollowPackage), which beats every alias package and is saved. Every follower order
    // Actor Builder gives removes it first (SkyrimNetApi.UnregisterPackage) when SkyrimNetApi.HasPackage answers 1, and
    // never puts it back. The accompany action itself stays on for NPCs who are not followers.
    constexpr const char* kAccompanyPackage = "FollowPlayer";
    inline bool DropAccompany(bool skyrimNetLoaded, int hasPackage) { return skyrimNetLoaded && hasPackage == 1; }
    // 0.7.110 (0807 step 5 FAIL, vanilla test 2026-12-01): SkyrimNet keys its package rows by an actor id built from the NPC's
    // name, but applies them through an override keyed by the form. Actor Builder's Rename ("Actor 1" -> "B") gave
    // the NPC a new id: the FollowPlayer row stayed with the old one (HasPackage 0, UnregisterPackage and
    // ClearAllPackages find nothing) while the override kept running SkyrimNet_PlayerFollowPackage. Registering
    // FollowPlayer under the new id and unregistering it removes that override (checked live by DevBench: the package
    // changed at once). Done only when SkyrimNet is loaded, HasPackage says 0 and the NPC runs SkyrimNet's follow package.
    inline bool FlushOrphanAccompany(bool skyrimNetLoaded, int hasPackage, bool runsAccompanyPackage)
    {
        return skyrimNetLoaded && hasPackage == 0 && runsAccompanyPackage;
    }

    // An Actor out in the world that Actor Builder still counts Backstage / Retired (vanilla test Save84: walked out of the
    // backstage room by that package, then teleported by another mod): no follower factions, no Actor Builder lines.
    // The DLL asks the controller only about NPCs it sees outside both Actor Builder cells (cheap native reads), and the
    // controller adopts one only when two answers about 4 s apart both name a wrong state.
    // 0.7.109 (hub 2026-12-01): SeverActions' casual follow. Chat "accompany" starts as SkyrimNet's FollowPlayer package,
    // but on every load SeverActions moves such casuals onto its own follow alias pool and unregisters FollowPlayer
    // (SeverActions_Follow.psc VerifyCasualFollowPackages, L391-435), so HasPackage reads 0 and the strip above does
    // nothing. Every follower order therefore also asks SeverActions to end a casual follow its own way
    // (SeverActions_Follow.StopFollowing, L1844-1886), only for an NPC SeverActions holds as a casual: in its follow pool
    // (IsInFollowerSlot, L1303) and not on its companion roster (SeverActionsNativeExt.Native_GetIsFollower, L538).
    inline bool EndSaCasual(bool saFollowQuest, bool saCompanion, bool inSaFollowSlot) { return saFollowQuest && !saCompanion && inSaFollowSlot; }

    inline bool OutsideNpcbCells(bool disabled, bool dead, bool hasCell, bool inBackstageRoom, bool inHoldingCell)
    {
        return !disabled && !dead && hasCell && !inBackstageRoom && !inHoldingCell;
    }
    // 0.7.109 (vanilla test Save84, 2026-12-01): Papyrus hands strings back with the case of the first identical-ignoring-case
    // string in its string table, so StateLabel's "Backstage" arrived as "backstage" and 0.7.107/0.7.108 never adopted.
    // Every answer from the controller is compared ignoring case.
    inline bool SameNoCase(std::string_view a, std::string_view b)
    {
        if (a.size() != b.size()) { return false; }
        for (std::size_t i = 0; i < a.size(); ++i) {
            const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
            if (lower(a[i]) != lower(b[i])) { return false; }
        }
        return true;
    }
    inline bool StartsNoCase(std::string_view text, std::string_view prefix)
    {
        return text.size() >= prefix.size() && SameNoCase(text.substr(0, prefix.size()), prefix);
    }
    // The controller's AdoptStraySlot answer when it adopted the NPC.
    inline bool StrayAdopted(const std::string& result) { return StartsNoCase(result, "now counted deployed"); }
    inline bool AdoptStray(const std::string& firstAnswer, const std::string& secondAnswer)
    {
        const auto wrong = [](const std::string& a) { return SameNoCase(a, "Backstage") || SameNoCase(a, "Retired"); };
        return wrong(firstAnswer) && wrong(secondAnswer);
    }
    inline std::string StrayMessage(const std::string& name)
    {
        return name + " was out in the world while Actor Builder counted them as backstage. They now count as deployed.";
    }

    inline std::string CapMessage(const std::string& name)
    {
        return name + " can't join: you already have as many followers as you can lead.";
    }
    inline std::string NoResponseMessage(const std::string& name)
    {
        return name + " didn't respond. Try again, or use their own dialogue.";
    }
    inline std::string DoneMessage(Command c, const std::string& name)
    {
        switch (c) {
        case Command::Recruit: return name + " is following you.";
        case Command::Wait: return name + " is waiting here.";
        case Command::Follow: return name + " is following you again.";
        default: return name + " has stopped following you.";
        }
    }
    // 1.1.0 (review finding 6): Actor Builder cannot dismiss through Nether's Follower Framework or SeverActions, it only
    // stops the following itself. led = who led the NPC BEFORE the dismissal (afterwards the teammate mark is gone, so
    // WhoLeads() can't tell). Said only while that mod still holds the NPC; in Tracking mode SeverActions never led.
    inline bool StillListedBy(Leader led, const Facts& after)
    {
        return (led == Leader::NFF && after.nffSeat) || (led == Leader::SeverActions && after.saClaims);
    }
    inline std::string StillListedMessage(Leader led, const std::string& name)
    {
        return name + " has stopped following you, but " + Name(led) + " still lists them as your follower. Dismiss them there too (" +
            (led == Leader::NFF ? "their own dialogue" : "its own menu or chat") + "), or they may follow you again.";
    }
    inline std::string AlreadyMessage(const std::string& name) { return name + " is already following you."; }
    inline std::string NotFollowingMessage(const std::string& name) { return name + " isn't following you."; }
    // 0.7.111 (0807 vanilla test run, 2026-12-01): an NPC who only accompanies you (SkyrimNet's chat follow package, or
    // SeverActions' casual follow) is no follower, but Wait here / Dismiss end that walk-along.
    inline std::string StoppedAccompanyMessage(const std::string& name, bool wait)
    {
        return name + (wait ? " stopped accompanying you and stays here." : " stopped accompanying you.");
    }
    // 0.7.112 (0807 step 19 FAIL, vanilla test 2026-12-01): the menu also counts an NPC SkyrimNet holds "FollowPlayer" for
    // (HasPackage = 1) whose running package isn't SkyrimNet's yet. HasPackage is a Papyrus call, so its answer is
    // cached and trusted only while fresh (asked again every 2 s while the menu is open).
    inline bool AccompanyingNow(bool runsPackage, int heldAnswer, bool answerFresh)
    {
        return runsPackage || (answerFresh && heldAnswer == 1);
    }
    inline std::string UnavailableMessage(const std::string& name)
    {
        return name + " must be alive and nearby. Nothing changed.";
    }
}
