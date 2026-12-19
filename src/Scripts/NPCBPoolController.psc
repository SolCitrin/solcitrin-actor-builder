Scriptname NPCBPoolController extends Quest

; Twenty persistent references, prepared once backstage; never recycled.
Actor[] Property Slots Auto
Int NextSlot = 0
Bool Busy = False
; 0 deployed (also legacy allocated actors), 1 backstage, 2 retired.
Int[] SlotStates
Bool[] PreviousAI
Bool MenuOpen = False
Bool[] StationMoveLocks
Bool[] AddedBackstageFaction
ObjectReference ReturnMarker
Bool ReturnPointValid = False
Bool TravelBusy = False
Float ReturnHeading = 0.0
Bool FastTravelVisitTracked = False
Bool FastTravelWasEnabled = False
Cell DepartureCell
WorldSpace DepartureWorld
Int PendingPreparation = -1
Bool PoolPrepared = False
; Persistent per-character history. Never reset/restart a previously used pool.
Bool InitializationAttempted = False
Bool InitializationInProgress = False

; Per-save appearance assignments, indexed by persistent slot, never NPC name.
String[] AppearancePresets
Race[] AppearanceRaces
Bool[] AppearanceRestoring
; 0.3.15: last human look (for beast -> human) and the look before the first
; NPCB race change (for Reset). Separate arrays so older saves keep their data.
String[] HumanPresets
String[] OriginalPresets
; 0.3.20: chosen voice per slot (None = the plugin's original voice). SKSE's
; SetVoiceType is not saved, so the DLL calls RestoreMenuSlotVoices on every load.
VoiceType[] AssignedVoices
; 0.3.23: chosen combat style per slot (None = the plugin's original style). SKSE's
; SetCombatStyle is not saved either: the DLL calls RestoreMenuSlotCombatStyles on every load.
CombatStyle[] AssignedCombatStyles
; 0.3.25: chosen class per slot (None = the plugin's class; base-form, reapplied on load like
; voices) and the level the class stats were last written at (0 = never). The stats themselves
; are SetActorValue on the reference, saved with the game.
Class[] AssignedClasses
Int[] ClassStatsLevel
; 0.3.21: follower/marriage eligibility. Faction memberships exist only while the
; NPC is deployed (a locked backstage NPC must not be recruited); the Added* flags
; make sure NPCB only ever removes memberships it added itself.
Bool[] FollowerEligible
Bool[] MarriageEligible
Bool[] AddedFollowerFaction
Bool[] AddedMarriageFaction
Bool[] AssistanceRaised
Float[] PreviousAssistance
; 0.3.27: behaviour (user design 2026-11-08). ProtectionChoice: 0 never set (= essential, the
; default), 1 essential, 2 protected, 3 mortal; applied through NPCBBehaviourQuest's aliases
; (NPCBuilder.esp 0x1302: aliases 0-19 Essential, 20-39 Protected). PersonalityChoice: 0 never set,
; else 10000 + aggression*1000 + confidence*100 + morality*10 + assistance (the values are
; SetActorValue on the reference, saved with the game; the choice is kept so the menu can tell
; NPCB's value from another mod's).
Int[] ProtectionChoice
Int[] PersonalityChoice
; 0.3.29: saves made before NPCBuilder.esp 0.3.27 keep the old plugin personality (Unaggressive 0,
; Foolhardy 4) in each NPC's saved actor values; moved once to the new plugin defaults (DevBench 2026-11-08).
Bool BehaviourDefaultsMigrated
; 0.3.33: the once-per-save check of leftover essential base flags on NPCs already set to Mortal/Protected ran.
Bool LeftoverEssentialChecked
; 0.3.67 (item 75): the once-per-save removal of the old default-outfit clothes ran (ClearDefaultOutfits).
Bool DefaultOutfitCleared
; 1.0.1-test7 (child Actors, route C): the race each slot had before it became one of Actor Builder's child races.
Race[] ChildFromRace
; 1.2.1-test1 (roadmap 167): the clothes token (Hearthfire / Prince and the Pauper) whose outfit each child wears now; it
; goes back into the child's inventory when the outfit changes again. ChildClothesMoved: the once-per-save move of 1.2.0's
; loose Child's Clothes to Actor Builder's child outfit ran.
MiscObject[] TokenWorn
Bool ChildClothesMoved
; 1.2.1-test2 (2026-12-18): children wear Hearthfire's outfit 02 (Child's Clothes, green) with its token recorded,
; so their clothes swap like any token's. ChildGreenMoved: the once-per-save move of test1's NPCB_ChildOutfit to it ran.
Bool ChildGreenMoved
; 1.2.1-test3: one outfit change per child at a time (test2: two tokens in one trade ran side by side). Not saved state
; that matters: a lock left over by a save mid-change is cleared after 10 seconds of waiting.
Bool[] ClothesBusy
; 0.3.55 (menu 0.7.92, S2 step 3, docs/PLAN-S2-OWN-STARTING-DATA.md): 0 = this save was set up before the Actors had
; their own starting faces (or not set up yet), 2 = S2 (set up with the new faces, or migrated). LegacyStartingData: the
; save started before S2 and its old faces were adopted as Actor Builder looks (NPCB_Legacy_NN), so the DLL keeps the old
; plugin skin tones too. Old saves read both as 0 / False.
Int StartingData
Bool LegacyStartingData

Event OnInit()
    Debug.Trace("[NPCBuilder] OnInit running=" + IsRunning() + "; next=" + NextSlot + "; pending=" + PendingPreparation + "; prepared=" + PoolPrepared)
    ; Initialization is explicit via the menu. Even a running OnInit must not
    ; prepare actors during new-game/Alternate Perspective startup.
EndEvent

; Read-only status: 0 fresh, 1 initializing/busy, 2 ready, 3 partial/problem,
; 4 previously used but stopped, 5 unsafe request, 6 missing dependency.
Int Function GetInitializationStatus()
    If InitializationInProgress || IsStarting() || IsStopping()
        Return 1
    EndIf
    If !IsRunning()
        If InitializationAttempted || PoolPrepared || NextSlot > 0 || PendingPreparation >= 0
            Return 4
        EndIf
        Return 0
    EndIf
    If Busy || MenuOpen || TravelBusy
        Return 1
    EndIf
    If PoolPrepared && NextSlot == 20 && PendingPreparation == -1
        Actor playerRef = Game.GetPlayer()
        Spell access = Game.GetFormFromFile(0x1300, "NPCBuilder.esp") as Spell
        If playerRef != None && access != None && playerRef.HasSpell(access)
            Return 2
        EndIf
    EndIf
    Return 3
EndFunction

Int Function InitializeFromMenu()
    Int status = GetInitializationStatus()
    If status == 1 || status == 4 || status == 6
        Return status
    EndIf
    If status == 2
        ; Recognize existing initialized saves without preparing/restarting them.
        Return 2
    EndIf
    ; Do not automatically repair a partial pool. Only restore the access power
    ; when preparation is already complete; this cannot move/reallocate actors.
    If status == 3 && (!PoolPrepared || NextSlot != 20 || PendingPreparation != -1)
        Debug.Trace("[NPCBuilder] Menu initialization refused partial pool; no reset/restart.")
        Return 3
    EndIf
    Actor playerRef = Game.GetPlayer()
    If playerRef == None || playerRef.IsDead() || playerRef.GetParentCell() == None
        Return 5
    EndIf
    If Utility.IsInMenuMode() || playerRef.IsInCombat() || playerRef.IsInDialogueWithPlayer() || playerRef.GetCurrentScene() != None || playerRef.IsOnMount() || !Game.IsMovementControlsEnabled() || !Game.IsFightingControlsEnabled()
        Return 5
    EndIf
    If UI.IsMenuOpen("RaceSex Menu") || UI.IsMenuOpen("Loading Menu") || UI.IsMenuOpen("Main Menu")
        Return 5
    EndIf
    If !Game.IsPluginInstalled("NPCBBackstagecell.esp") || GetBackstageFaction() == None || Game.GetFormFromFile(0x1300, "NPCBuilder.esp") == None
        Return 6
    EndIf
    InitializationInProgress = True
    If status == 0
        InitializationAttempted = True
        ; 0.3.55 (S2): a save set up from now on starts with the plugin's own starting faces: never migrated.
        StartingData = 2
        Bool started = Start()
        ; Start may trigger OnInit; it intentionally has no actor side effects.
        ; It also resets this script's variables, so all three are set again. 1.1.0-test34 (item 161): StartingData was
        ; missing here, and a fresh save was taken for one from before S2 at its first load.
        InitializationAttempted = True
        InitializationInProgress = True
        StartingData = 2
        If !started || !IsRunning()
            InitializationInProgress = False
            Debug.Trace("[NPCBuilder] Menu quest start failed; automatic restart disabled.")
            Return 4
        EndIf
        If !PrepareBackstagePool()
            InitializationInProgress = False
            Debug.Trace("[NPCBuilder] Menu pool preparation incomplete; partial state preserved.")
            Return 3
        EndIf
    EndIf
    ; Grant only after preparation succeeds. Controls are in the framework menu.
    GrantAccessPower()
    InitializationInProgress = False
    Debug.Trace("[NPCBuilder] Menu initialization finished; prepared=" + PoolPrepared + "; next=" + NextSlot)
    Return GetInitializationStatus()
EndFunction

; Read-only menu accessors. Never initialize/repair lifecycle or actor state.
String Function GetMenuSlotName(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Unavailable"
    EndIf
    Actor npc = Slots[index]
    If npc == None
        Return "Missing reference"
    EndIf
    Return npc.GetDisplayName()
EndFunction

String Function GetMenuSlotState(Int index)
    If index < 0 || index >= 20
        Return "Unavailable"
    EndIf
    If Busy || InitializationInProgress || IsStarting() || IsStopping()
        Return "Busy"
    EndIf
    If !IsRunning()
        Return "Not running"
    EndIf
    If index >= NextSlot
        Return "Unprepared"
    EndIf
    If SlotStates.Length != 20
        Return "Invalid state"
    EndIf
    If SlotStates[index] < 0 || SlotStates[index] > 2
        Return "Invalid state"
    EndIf
    Return StateLabel(index)
EndFunction

; 0.3.71 (menu 1.1.0, review finding 4): closing the menu first hands over behaviour edits (RecordMenuSlotBehaviour) and
; then the confirmed action, which used to be refused as "busy" by that very record. Every action entry of
; NPCBMenuBridge waits here first, while Busy ONLY and at most 10 s; the action then does all its own checks as before.
; Two free looks in a row: several records may be waiting for each other.
Function WaitWhileBusy()
    If !Busy
        Return
    EndIf
    Int waited = 0
    Int free = 0
    While waited < 100 && free < 2
        Utility.Wait(0.1)
        waited += 1
        If Busy
            free = 0
        Else
            free += 1
        EndIf
    EndWhile
    Debug.Trace("[NPCBuilder] An action waited " + waited + " x 0.1 s for the change before it; still busy=" + Busy)
EndFunction

; Menu adapter only: reuse existing operations, then report verified outcomes.
; actionCode 0 = deploy/move nearby, 1 = recall; never retire/reset from this path.
String Function RunMenuSlotAction(Int index, Int actionCode)
    If index < 0 || index >= 20 || actionCode < 0 || actionCode > 1
        Return "Invalid slot or actionCode. No change made."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. No change made."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping()
        Return "Actor Builder is busy. No change made."
    EndIf
    If Utility.IsInMenuMode() || UI.IsMenuOpen("RaceSex Menu") || UI.IsMenuOpen("Loading Menu") || UI.IsMenuOpen("Main Menu")
        Return "Close other menus and return to gameplay. No change made."
    EndIf
    If !Game.IsMovementControlsEnabled() || !Game.IsFightingControlsEnabled()
        Return "Player controls are restricted. No change made."
    EndIf
    ; Move to Player (0) may fetch a follower; Recall (1) may not.
    String blocker = ManageBlocker(index, actionCode == 0)
    If blocker != ""
        Return blocker + " No change made."
    EndIf
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    Faction backstage = GetBackstageFaction()
    If backstage == None
        Return "Backstage faction unavailable. No change made."
    EndIf
    If actionCode == 0
        Cell targetCell = playerRef.GetParentCell()
        WorldSpace targetWorld = playerRef.GetWorldSpace()
        DeploySlot(index, True) ; 0.3.41: ManageBlocker above already checked (allowFollower True)
        If SlotStates[index] == 0 && !npc.IsInFaction(backstage) && !StationMoveLocks[index] && IsDeploymentDestination(npc, targetCell, targetWorld)
            Float separation = npc.GetDistance(playerRef)
            If separation >= 0.0 && separation <= 96.0
                Return "Deployment verified nearby."
            EndIf
            Return "Deployed; backstage exclusion cleared. Close placement not verified."
        EndIf
        Return "Deployment incomplete or unverified. Check the notification/log; no reset performed."
    EndIf
    ; Recall always uses the assigned visible station, never the retire fallback.
    ObjectReference station = GetStation(index)
    If station == None || station.GetParentCell() == None
        Return "Recall station unavailable. No change made."
    EndIf
    MoveBackstage(index, False, True) ; 0.3.41: ManageBlocker above already checked
    If SlotStates[index] == 1 && npc.IsInFaction(backstage) && StationMoveLocks[index] && !npc.IsDisabled() && !npc.IsDead() && npc.GetParentCell() == station.GetParentCell() && npc.GetDistance(station) <= 96.0
        Return "Recall verified at assigned backstage station."
    EndIf
    Return "Recall incomplete or position unverified. Check the notification/log; no reset performed."
EndFunction

; Reference-level naming only; no actor-base or SkyrimNet data edits.
String Function RenameMenuSlot(Int index, String newName)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. No name changed."
    EndIf
    Int nameLength = StringUtil.GetLength(newName)
    If nameLength < 1 || nameLength > 64
        Return "Name must contain 1 to 64 characters."
    EndIf
    Int i = 0
    Bool hasVisible = False
    While i < nameLength
        Int code = StringUtil.AsOrd(StringUtil.GetNthChar(newName, i))
        If code < 32 || code == 127
            Return "Control characters are not allowed in names."
        EndIf
        If code != 32
            hasVisible = True
        EndIf
        i += 1
    EndWhile
    If !hasVisible
        Return "A name cannot contain only spaces."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. No name changed."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. No name changed."
    EndIf
        ; Disabled for renaming: CanManage protects actor movement operations.
    ; Changing a display name does not require ending follower activity,
    ; combat, dialogue, scenes, mounted state or commanded activity.
    ; Keep name validation and controller readiness/busy checks above.
    ; If !CanManage(index)
    ;     Return "Rename blocked by actor/player safety checks."
    ; EndIf
    Actor npc = Slots[index]
    If npc == None
        Return "NPC slot is unavailable. No name changed."
    EndIf
    Busy = True
    Bool renamed = npc.SetDisplayName(newName, False)
    String actualName = npc.GetDisplayName()
    Busy = False
    If !renamed
        Return "Rename refused by Skyrim; alias naming was not forced. Current name: " + actualName
    EndIf
    If actualName != newName
        Return "Name change could not be verified. Current name: " + actualName
    EndIf
    Return "NPC name updated: " + actualName
EndFunction

; Explicit whitelist: the ten playable races and (0.3.58) their ten vampire races. No base-record edits.
Race Function ResolveMenuRace(String raceKey)
    Int formID = 0
    If raceKey == "Breton"
        formID = 0x13741
    ElseIf raceKey == "DarkElf"
        formID = 0x13742
    ElseIf raceKey == "HighElf"
        formID = 0x13743
    ElseIf raceKey == "Imperial"
        formID = 0x13744
    ElseIf raceKey == "Nord"
        formID = 0x13746
    ElseIf raceKey == "Orc"
        formID = 0x13747
    ElseIf raceKey == "Redguard"
        formID = 0x13748
    ElseIf raceKey == "WoodElf"
        formID = 0x13749
    ElseIf raceKey == "Argonian"
        formID = 0x13740
    ElseIf raceKey == "Khajiit"
        formID = 0x13745
    ; 0.3.58 (menu 0.7.95, docs/PLAN-VAMPIRISM-BUILD.md): the Skyrim.esm vampire races, the same table as the DLL's RaceTable.h.
    ElseIf raceKey == "NordVampire"
        formID = 0x088794
    ElseIf raceKey == "BretonVampire"
        formID = 0x08883C
    ElseIf raceKey == "DarkElfVampire"
        formID = 0x08883D
    ElseIf raceKey == "HighElfVampire"
        formID = 0x088840
    ElseIf raceKey == "ImperialVampire"
        formID = 0x088844
    ElseIf raceKey == "RedguardVampire"
        formID = 0x088846
    ElseIf raceKey == "WoodElfVampire"
        formID = 0x088884
    ElseIf raceKey == "OrcVampire"
        formID = 0x0A82B9
    ElseIf raceKey == "KhajiitVampire"
        formID = 0x088845
    ElseIf raceKey == "ArgonianVampire"
        formID = 0x08883A
    EndIf
    If formID == 0
        Return None
    EndIf
    Return Game.GetFormFromFile(formID, "Skyrim.esm") as Race
EndFunction

Bool Function IsMenuRace(Race candidate)
    If candidate == None
        Return False
    EndIf
    Return candidate == ResolveMenuRace("Breton") || candidate == ResolveMenuRace("DarkElf") || candidate == ResolveMenuRace("HighElf") || candidate == ResolveMenuRace("Imperial") || candidate == ResolveMenuRace("Nord") || candidate == ResolveMenuRace("Orc") || candidate == ResolveMenuRace("Redguard") || candidate == ResolveMenuRace("WoodElf") || IsBeastRace(candidate) || IsHumanVampireRace(candidate)
EndFunction

; 0.3.58: the eight human, elf and orc vampire races.
Bool Function IsHumanVampireRace(Race candidate)
    If candidate == None
        Return False
    EndIf
    Return candidate == ResolveMenuRace("NordVampire") || candidate == ResolveMenuRace("BretonVampire") || candidate == ResolveMenuRace("DarkElfVampire") || candidate == ResolveMenuRace("HighElfVampire") || candidate == ResolveMenuRace("ImperialVampire") || candidate == ResolveMenuRace("RedguardVampire") || candidate == ResolveMenuRace("WoodElfVampire") || candidate == ResolveMenuRace("OrcVampire")
EndFunction

; The race all 20 NPCB actors start with (every NPC_ in NPCBuilder.esp has
; RNAM NordRace). Never read it back from the ActorBase: race switches
; overwrite the base's race in memory.
Race Function OriginalRace()
    Return ResolveMenuRace("Nord")
EndFunction

; Argonian and Khajiit (0.3.58: and their vampire races) have their own head meshes: a human appearance can never
; be loaded onto them (RaceMenu ApplyPreset force-applies every preset head part).
Bool Function IsBeastRace(Race candidate)
    If candidate == None
        Return False
    EndIf
    Return candidate == ResolveMenuRace("Argonian") || candidate == ResolveMenuRace("Khajiit") || candidate == ResolveMenuRace("ArgonianVampire") || candidate == ResolveMenuRace("KhajiitVampire")
EndFunction

; 0.3.61: a beast race and its own vampire race, either way round (the only beast changes that can keep the face).
Bool Function IsBeastPartner(Race current, Race desired)
    If current == None || desired == None || current == desired
        Return False
    EndIf
    If (current == ResolveMenuRace("Khajiit") && desired == ResolveMenuRace("KhajiitVampire")) || (current == ResolveMenuRace("KhajiitVampire") && desired == ResolveMenuRace("Khajiit"))
        Return True
    EndIf
    Return (current == ResolveMenuRace("Argonian") && desired == ResolveMenuRace("ArgonianVampire")) || (current == ResolveMenuRace("ArgonianVampire") && desired == ResolveMenuRace("Argonian"))
EndFunction

; Read-only starter presets shipped with the mod, built from vanilla Skyrim.esm
; (0.3.58: a vampire race gets its normal race's starter face)
; commoners (race default head parts + their vanilla face tint).
String Function StarterPreset(Race target, Actor npc)
    If npc == None || target == None
        Return ""
    EndIf
    String sex = "Male"
    If npc.GetActorBase().GetSex() == 1
        sex = "Female"
    EndIf
    String raceName = ""
    If target == ResolveMenuRace("Argonian") || target == ResolveMenuRace("ArgonianVampire")
        raceName = "Argonian"
    ElseIf target == ResolveMenuRace("Khajiit") || target == ResolveMenuRace("KhajiitVampire")
        raceName = "Khajiit"
    ElseIf target == ResolveMenuRace("Breton") || target == ResolveMenuRace("BretonVampire")
        raceName = "Breton"
    ElseIf target == ResolveMenuRace("DarkElf") || target == ResolveMenuRace("DarkElfVampire")
        raceName = "DarkElf"
    ElseIf target == ResolveMenuRace("HighElf") || target == ResolveMenuRace("HighElfVampire")
        raceName = "HighElf"
    ElseIf target == ResolveMenuRace("Imperial") || target == ResolveMenuRace("ImperialVampire")
        raceName = "Imperial"
    ElseIf target == ResolveMenuRace("Nord") || target == ResolveMenuRace("NordVampire")
        raceName = "Nord"
    ElseIf target == ResolveMenuRace("Orc") || target == ResolveMenuRace("OrcVampire")
        raceName = "Orc"
    ElseIf target == ResolveMenuRace("Redguard") || target == ResolveMenuRace("RedguardVampire")
        raceName = "Redguard"
    ElseIf target == ResolveMenuRace("WoodElf") || target == ResolveMenuRace("WoodElfVampire")
        raceName = "WoodElf"
    EndIf
    If raceName == ""
        Return ""
    EndIf
    Return "NPCB_Start_" + raceName + sex
EndFunction

; 0.3.72 (1.1.0-test16): the starter of one of Actor Builder's child races (vanilla child face, mouth, eyes and that race's
; default child hair; "" for any other race). Shipped with the mod like the adult ones; read-only.
String Function ChildStarterPreset(Race target, Actor npc)
    If npc == None || target == None
        Return ""
    EndIf
    String people = ""
    If target == ScabChildRace("Nord")
        people = "Nord"
    ElseIf target == ScabChildRace("Imperial")
        people = "Imperial"
    ElseIf target == ScabChildRace("Redguard")
        people = "Redguard"
    ElseIf target == ScabChildRace("Breton")
        people = "Breton"
    EndIf
    If people == ""
        Return ""
    EndIf
    If npc.GetActorBase().GetSex() == 1
        Return "NPCB_Start_" + people + "ChildFemale"
    EndIf
    Return "NPCB_Start_" + people + "ChildMale"
EndFunction

; 0.3.58 (menu 0.7.95): how the answers name a race: " Dark Elf", " Dark Elf vampire". It STARTS WITH A SPACE on
; purpose: Papyrus strings share the game's case-insensitive string table, so a bare "Imperial" can come back as
; "IMPERIAL" (knowledge base); " Imperial" is a string of its own and keeps its spelling. Callers write
; "Race applied:" + RaceLabel(r). Any other race: its in-game name.
String Function RaceLabel(Race candidate)
    If candidate == None
        Return " (none)"
    EndIf
    If candidate == ResolveMenuRace("Argonian")
        Return " Argonian"
    ElseIf candidate == ResolveMenuRace("ArgonianVampire")
        Return " Argonian vampire"
    ElseIf candidate == ResolveMenuRace("Breton")
        Return " Breton"
    ElseIf candidate == ResolveMenuRace("BretonVampire")
        Return " Breton vampire"
    ElseIf candidate == ResolveMenuRace("DarkElf")
        Return " Dark Elf"
    ElseIf candidate == ResolveMenuRace("DarkElfVampire")
        Return " Dark Elf vampire"
    ElseIf candidate == ResolveMenuRace("HighElf")
        Return " High Elf"
    ElseIf candidate == ResolveMenuRace("HighElfVampire")
        Return " High Elf vampire"
    ElseIf candidate == ResolveMenuRace("Imperial")
        Return " Imperial"
    ElseIf candidate == ResolveMenuRace("ImperialVampire")
        Return " Imperial vampire"
    ElseIf candidate == ResolveMenuRace("Khajiit")
        Return " Khajiit"
    ElseIf candidate == ResolveMenuRace("KhajiitVampire")
        Return " Khajiit vampire"
    ElseIf candidate == ResolveMenuRace("Nord")
        Return " Nord"
    ElseIf candidate == ResolveMenuRace("NordVampire")
        Return " Nord vampire"
    ElseIf candidate == ResolveMenuRace("Orc")
        Return " Orc"
    ElseIf candidate == ResolveMenuRace("OrcVampire")
        Return " Orc vampire"
    ElseIf candidate == ResolveMenuRace("Redguard")
        Return " Redguard"
    ElseIf candidate == ResolveMenuRace("RedguardVampire")
        Return " Redguard vampire"
    ElseIf candidate == ResolveMenuRace("WoodElf")
        Return " Wood Elf"
    ElseIf candidate == ResolveMenuRace("WoodElfVampire")
        Return " Wood Elf vampire"
    ElseIf candidate == ScabChildRace("Nord") ; 0.3.73 (item 134): the child races' records are named just "Nord"
        Return " Nord Child"
    ElseIf candidate == ScabChildRace("Imperial")
        Return " Imperial Child"
    ElseIf candidate == ScabChildRace("Redguard")
        Return " Redguard Child"
    ElseIf candidate == ScabChildRace("Breton")
        Return " Breton Child"
    EndIf
    Return " " + candidate.GetName()
EndFunction

String Function GetMenuSlotRace(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Unavailable"
    EndIf
    Actor npc = Slots[index]
    If npc == None
        Return "Unavailable"
    EndIf
    Race current = npc.GetRace()
    If current == None
        Return "Unavailable"
    EndIf
    If IsHumanVampireRace(current) || current == ResolveMenuRace("ArgonianVampire") || current == ResolveMenuRace("KhajiitVampire") || IsScabChildRace(current)
        Return StringUtil.Substring(RaceLabel(current), 1) ; 0.3.58: "Nord vampire"
    EndIf
    Return current.GetName()
EndFunction

; keepFace: human targets only. False (menu default since 0.7.9) = the target
; race's plain starter face; True = carry the current human face over.
String Function ChangeMenuSlotRace(Int index, String raceKey, Bool keepFace = False)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. No race changed."
    EndIf
    ; 1.0.1-test7 (race window sections, user 2026-12-09): "NordChild" etc. = Actor Builder's child races (the child path).
    Int childLen = StringUtil.GetLength(raceKey)
    If childLen > 5 && StringUtil.Substring(raceKey, childLen - 5) == "Child"
        Return ChangeMenuSlotChildRace(index, StringUtil.Substring(raceKey, 0, childLen - 5))
    EndIf
    ; A child Actor picking an adult race: give back the race it had before it became a child, then change on from there.
    String leftChild = ""
    If Slots.Length == 20 && Slots[index] != None && IsScabChildRace(Slots[index].GetRace())
        leftChild = ChangeMenuSlotChildRace(index, "")
        If StringUtil.Find(leftChild, "no longer a child") < 0
            Return leftChild
        EndIf
        If Slots[index].GetRace() == ResolveMenuRace(raceKey)
            Return leftChild
        EndIf
    EndIf
    Race desired = ResolveMenuRace(raceKey)
    If desired == None
        Return "Unsupported race. No race changed."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. No race changed."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. No race changed."
    EndIf
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    If npc == None || playerRef == None || npc == playerRef
        Return "NPC slot or player unavailable. No race changed."
    EndIf
    If npc.IsDead() || npc.IsDisabled() || !npc.Is3DLoaded() || playerRef.IsDead()
        Return "NPC must be alive and loaded nearby. No race changed."
    EndIf
    If !IsMenuRace(npc.GetRace())
        Return "Current race is unsupported. Custom races are excluded."
    EndIf
    If npc.IsInCombat() || playerRef.IsInCombat() || npc.IsInDialogueWithPlayer() || npc.GetCurrentScene() != None || npc.IsOnMount() || npc.IsCommandedActor()
        Return "Finish combat, dialogue, scenes or commanded activity before changing race."
    EndIf
    If npc.GetRace() == desired
        Return "NPC already has the selected race."
    EndIf
    If CharGen.IsExternalEnabled()
        Return "Race changes require the tested non-external RaceMenu mode. No setting changed."
    EndIf
    If !NPCBAppearance.HasFace(npc)
        Return "No usable current face. Load a pre-race-change save; no replacement appearance generated."
    EndIf
    If !EnsureAppearanceStorage()
        Return "Appearance storage unavailable. No race changed."
    EndIf
    If AppearanceRestoring[index]
        Return "Appearance restoration is already running. No race changed."
    EndIf
    ; Which appearance goes onto the new race. A RaceMenu preset is
    ; only ever loaded onto the race it fits: by default every target gets its
    ; race's starter face; with keepFace a human target keeps the current human
    ; face, or the last recorded human look when coming from a beast race.
    ; 0.3.61 (menu 0.7.114, user 2026-12-02): a beast race and its own vampire race (Khajiit <-> Khajiit vampire,
    ; Argonian <-> Argonian vampire) share the head meshes, so keepFace there keeps the current beast face too: it is
    ; snapshotted like a human face (never into HumanPresets). Any other change onto a beast race: the starter face.
    Bool toBeast = IsBeastRace(desired)
    Bool fromBeast = IsBeastRace(npc.GetRace())
    Bool beastSwap = keepFace && IsBeastPartner(npc.GetRace(), desired)
    Bool useStarter = (toBeast && !beastSwap) || !keepFace
    String sourceKey = ""
    If useStarter
        sourceKey = StarterPreset(desired, npc)
        If sourceKey == "" || !NPCBAppearance.HasPreset(sourceKey)
            Return "Starter appearance files for this race are missing from the NPCB mod. No race changed."
        EndIf
    ElseIf fromBeast && !beastSwap
        sourceKey = HumanPresets[index]
        If sourceKey == "" || !NPCBAppearance.HasPreset(sourceKey)
            Return "No earlier human appearance is recorded for this NPC. Use Reset to restore the original look. No race changed."
        EndIf
    EndIf
    Busy = True
    ; 0.3.58: the NPC's own eyes back on its record first (it may wear its vampire race's), so snapshots never hold
    ; vampire eyes and "keep face" onto a normal race brings its own eyes back.
    Bool ownEyesShown = NPCBAppearance.ShowOwnEyes(npc)
    ; 0.3.30: full LoreRim (2026-11-08) replaces the default heads, and the NPC's live face can have no tint file:
    ; the current face then cannot be saved. A starter-face change goes ahead without the snapshot (Reset falls back
    ; to the plugin's face); Keep current face needs the snapshot and is refused.
    Bool snapshotMissing = False
    If !fromBeast || beastSwap
        ; Snapshot the current look first, so it can be restored later (Reset, Keep face).
        ; CharGen.SaveCharacter exports the PLAYER: never use it for this NPC.
        ; Installed SaveCharacterPreset implementation saves the supplied actor.
        String presetKey = NPCBAppearance.NewPresetKey(npc)
        If presetKey == ""
            If ownEyesShown
                NPCBAppearance.ApplyRaceEyes(npc) ; 0.3.58
            EndIf
            Busy = False
            Return "Could not reserve an appearance snapshot. No race changed."
        EndIf
        CharGen.SaveCharacterPreset(npc, presetKey)
        If NPCBAppearance.StagePreset(presetKey, npc)
            ; Before the first NPCB change the face is still the original one: keep it
            ; for Reset. Saves changed by 0.7.4 or older have no recorded original.
            If AppearancePresets[index] == "" && OriginalPresets[index] == "" && npc.GetRace() == OriginalRace()
                OriginalPresets[index] = presetKey
            EndIf
            If !fromBeast
                HumanPresets[index] = presetKey ; 0.3.61: a beast face is never a human look to go back to
            EndIf
            If !useStarter
                sourceKey = presetKey
            EndIf
        ElseIf !useStarter
            If ownEyesShown
                NPCBAppearance.ApplyRaceEyes(npc) ; 0.3.58: nothing changes, so its race's eyes go back on
            EndIf
            Busy = False
            Return "The current face could not be saved (no skin tint found for it; NPCBMenu.log says why), so Keep current face is not possible. Change race without it. No race changed."
        Else
            snapshotMissing = True
            Debug.Trace("[NPCBuilder Appearance] Face snapshot unavailable slot=" + index + "; starter-face race change continues without it")
        EndIf
    EndIf
    AppearancePresets[index] = sourceKey
    AppearanceRaces[index] = desired
    AppearanceRestoring[index] = True
    ShareLook(index) ; 0.3.53
    ; 0.3.20: a race change never changes the voice (user decision); the menu
    ; only suggests a race voice. Put it back if the engine or RaceMenu changed it.
    VoiceType voiceBefore = npc.GetActorBase().GetVoiceType()
    ; Preserve the same reference. Never recycle, respawn or rewrite ActorBase.
    npc.SetRace(desired)
    Int attempts = 0
    While npc.GetRace() != desired && attempts < 50
        Utility.Wait(0.1)
        attempts += 1
    EndWhile
    Bool verified = npc.GetRace() == desired
    ; Human looks captured from NPCs carry no skin tone, so a starter's green or
    ; fur tone would stay on the body: put the NPC's original tone back first.
    If !toBeast
        NPCBAppearance.RestoreSkinTone(npc, sourceKey)
    EndIf
    ; RaceMenu's LoadCharacter rebuilds the face for the new race and clears the
    ; overlay race; SetRace alone does not.
    ; 0.3.59 (fix B): on a human, elf or orc vampire race RaceMenu loads a copy of the look with the race's eyes, so its
    ; own apply keeps the NPC's head (the saved assignment stays sourceKey, the NPC's own eyes).
    String loadKey = NPCBAppearance.RaceLookKey(sourceKey, npc)
    Bool applied = CharGen.LoadCharacter(npc, desired, loadKey)
    Utility.Wait(0.1)
    If applied
        applied = CharGen.LoadCharacter(npc, desired, loadKey)
    EndIf
    Utility.Wait(0.1)
    If applied
        NPCBAppearance.MarkOwnLook(npc) ; 0.3.52: the DLL notes the look Actor Builder gave
    EndIf
    ; Capture the final race-applied appearance, not only its pre-switch backup.
    ; Never overwrite the immutable preset already associated with an older save.
    ; Starter slots keep pointing at their read-only starter: NPC captures drop
    ; the skin tone the starter carries, and the starter itself is deterministic.
    If applied && !useStarter && NPCBAppearance.HasFace(npc)
        String finalPreset = NPCBAppearance.NewPresetKey(npc)
        If finalPreset != ""
            CharGen.SaveCharacterPreset(npc, finalPreset)
            If NPCBAppearance.StagePreset(finalPreset, npc)
                AppearancePresets[index] = finalPreset
            Else
                applied = False
            EndIf
        Else
            applied = False
        EndIf
    EndIf
    ; 0.3.58 (docs/PLAN-VAMPIRISM-BUILD.md section 3): a vampire race shows its own eyes (and mouth), as the game does
    ; for vampires; after the final capture, so the saved look keeps the NPC's own eyes. A normal race: nothing.
    ; 0.3.59: only the Khajiit and Argonian vampires still get them this way (the others through RaceLookKey above).
    If applied
        NPCBAppearance.ApplyRaceEyes(npc)
    EndIf
    VoiceType voiceAfter = npc.GetActorBase().GetVoiceType()
    If voiceBefore != None && voiceAfter != voiceBefore
        npc.GetActorBase().SetVoiceType(voiceBefore)
        Debug.Trace("[NPCBuilder Voice] Race change altered voice slot=" + index + " (" + NPCBAppearance.VoiceName(voiceAfter) + "); put back " + NPCBAppearance.VoiceName(voiceBefore))
    EndIf
    AppearanceRestoring[index] = False
    ShareLook(index) ; 0.3.53
    ; 0.3.25: racial skill bonuses changed: rewrite the class stats for the new race.
    ApplyClassStats(index)
    Busy = False
    If !verified || !applied || !NPCBAppearance.HasFace(npc)
        Return "Race/appearance incomplete. Snapshot retained; stop testing and preserve logs. No reset performed."
    EndIf
    Debug.Trace("[NPCBuilder Appearance] Race and final preset applied slot=" + index + "; preset=" + AppearancePresets[index])
    String voiceNote = " Voice unchanged (" + NPCBAppearance.VoiceName(npc.GetActorBase().GetVoiceType()) + "); Change voice suggests one for this race."
    If snapshotMissing
        voiceNote += " Note: the face it had before could not be saved first (no skin tint file for it), so Reset will give it Actor Builder's plugin face, not that one."
    EndIf
    If useStarter
        Return "Race applied:" + RaceLabel(desired) + " with a plain starter face." + voiceNote
    EndIf
    Return "Race and appearance applied:" + RaceLabel(desired) + ". Restart/cell-load verification required." + voiceNote
EndFunction

Bool Function EnsureAppearanceStorage()
    If AppearancePresets.Length == 0 && AppearanceRaces.Length == 0 && AppearanceRestoring.Length == 0
        AppearancePresets = New String[20]
        AppearanceRaces = New Race[20]
        AppearanceRestoring = New Bool[20]
    EndIf
    ; Added in 0.3.15; created on demand for saves made with older controllers.
    If HumanPresets.Length == 0
        HumanPresets = New String[20]
    EndIf
    If OriginalPresets.Length == 0
        OriginalPresets = New String[20]
    EndIf
    Return AppearancePresets.Length == 20 && AppearanceRaces.Length == 20 && AppearanceRestoring.Length == 20 && HumanPresets.Length == 20 && OriginalPresets.Length == 20
EndFunction

Bool Function EnsureVoiceStorage()
    If AssignedVoices.Length == 0
        AssignedVoices = New VoiceType[20]
    EndIf
    Return AssignedVoices.Length == 20
EndFunction

; Voice type of the slot's ActorBase (base-form data: every load re-applies it).
; Same actor reference; no faction, plugin or SkyrimNet changes.
String Function ChangeMenuSlotVoice(Int index, String voiceKey)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. No voice changed."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. No voice changed."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. No voice changed."
    EndIf
    Actor npc = Slots[index]
    If npc == None || npc.IsDead()
        Return "NPC slot unavailable or dead. No voice changed."
    EndIf
    If npc.IsInDialogueWithPlayer()
        Return "Finish the conversation first. No voice changed."
    EndIf
    If !EnsureVoiceStorage()
        Return "Voice storage unavailable. No voice changed."
    EndIf
    VoiceType desired = NPCBAppearance.ResolveVoice(voiceKey, npc)
    If desired == None
        Return "That voice is not available for this NPC. No voice changed."
    EndIf
    ; 0.3.73 (item 130): the rules for the two child voices live in the DLL (ChildVoices.h).
    String refusal = NPCBAppearance.ChildVoiceRefusal(npc, desired)
    If refusal != ""
        Return refusal + " No voice changed."
    EndIf
    VoiceType original = NPCBAppearance.OriginalVoice(npc)
    ActorBase base = npc.GetActorBase()
    base.SetVoiceType(desired)
    If base.GetVoiceType() != desired
        Return "Skyrim did not accept the voice change. No voice changed."
    EndIf
    If desired == original
        AssignedVoices[index] = None
    Else
        AssignedVoices[index] = desired
    EndIf
    Debug.Trace("[NPCBuilder Voice] slot=" + index + "; voice=" + NPCBAppearance.VoiceName(desired) + "; original=" + (desired == original))
    MarkChildVoice(index)
    String report = "Voice set to " + NPCBAppearance.VoiceName(desired) + ". It is used from the next line spoken."
    ; 0.3.73: a child voice counts as a child: no marriage, no Lover (NPCBMenuBridge.AfterMenu looks for this sentence).
    If NPCBAppearance.IsChildVoice(desired) && EnsureSocialStorage()
        String note = ChildMarriageOff(index)
        If note != ""
            report += " With a child voice:" + note + "."
        EndIf
    EndIf
    Return report
EndFunction

; 0.3.73 (item 130): a child race OR a child voice: no marriage, no Lover, Ally at most.
Bool Function CountsAsChild(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20 || Slots[index] == None
        Return False
    EndIf
    Return IsScabChildRace(Slots[index].GetRace()) || NPCBAppearance.IsChildVoice(Slots[index].GetActorBase().GetVoiceType())
EndFunction

; 0.3.73 (item 130): in NPCB_ChildVoiceFaction while it has a child voice. Only SkyrimNet's prompt line reads it ("no
; romance"), see external/npcb.backstage. Nothing in the game depends on it.
Function MarkChildVoice(Int index)
    Faction marks = Game.GetFormFromFile(0x1532, "NPCBuilder.esp") as Faction
    If marks == None || index < 0 || index >= 20 || Slots.Length != 20 || Slots[index] == None
        Return
    EndIf
    Bool has = NPCBAppearance.IsChildVoice(Slots[index].GetActorBase().GetVoiceType())
    If has && !Slots[index].IsInFaction(marks)
        Slots[index].AddToFaction(marks)
    ElseIf !has && Slots[index].IsInFaction(marks)
        Slots[index].RemoveFromFaction(marks)
    EndIf
EndFunction

; 0.3.73: an adult that has a child voice where adults cannot have one (it just grew up) gets its own voice back.
; Returns "" or a sentence for the report.
String Function AdultVoiceLimit(Int index)
    Actor npc = Slots[index]
    ActorBase base = npc.GetActorBase()
    String refusal = NPCBAppearance.ChildVoiceRefusal(npc, base.GetVoiceType())
    VoiceType original = NPCBAppearance.OriginalVoice(npc)
    If refusal == "" || original == None
        Return ""
    EndIf
    base.SetVoiceType(original)
    MarkChildVoice(index)
    If EnsureVoiceStorage()
        AssignedVoices[index] = None
    EndIf
    Debug.Trace("[NPCBuilder Voice] slot=" + index + "; child voice taken back, own voice " + NPCBAppearance.VoiceName(original) + ": " + refusal)
    Return " " + refusal + " It has its own voice back (" + NPCBAppearance.VoiceName(original) + ")."
EndFunction

; Called through the DLL after each save load (the DLL first resets all 20
; bases to their original voices). Only touches slots with an assignment.
String Function RestoreMenuSlotVoices()
    If AssignedVoices.Length != 20 || Slots.Length != 20
        Return "No NPCB voice assignments in this save."
    EndIf
    String refused = ""
    Int applied = 0
    Int i = 0
    While i < 20
        VoiceType voice = AssignedVoices[i]
        ; 0.3.73 (item 130): a child voice this Actor cannot have (any more): the DLL already put its own voice back.
        If voice != None && Slots[i] != None && NPCBAppearance.ChildVoiceRefusal(Slots[i], voice) != ""
            refused += " Slot " + (i + 1) + " keeps its own voice: " + NPCBAppearance.ChildVoiceRefusal(Slots[i], voice)
            AssignedVoices[i] = None
        ElseIf voice != None && Slots[i] != None
            ActorBase base = Slots[i].GetActorBase()
            base.SetVoiceType(voice)
            If base.GetVoiceType() == voice
                applied += 1
            EndIf
        EndIf
        MarkChildVoice(i)
        i += 1
    EndWhile
    Return "Reapplied " + applied + " assigned voice(s)." + refused
EndFunction

Bool Function EnsureClassStorage()
    If AssignedClasses.Length == 0
        AssignedClasses = New Class[20]
    EndIf
    If ClassStatsLevel.Length == 0
        ClassStatsLevel = New Int[20]
    EndIf
    Return AssignedClasses.Length == 20 && ClassStatsLevel.Length == 20
EndFunction

String[] Function ClassSkillNames()
    String[] names = New String[18]
    names[0] = "OneHanded"
    names[1] = "TwoHanded"
    names[2] = "Marksman"
    names[3] = "Block"
    names[4] = "Smithing"
    names[5] = "HeavyArmor"
    names[6] = "LightArmor"
    names[7] = "Pickpocket"
    names[8] = "Lockpicking"
    names[9] = "Sneak"
    names[10] = "Alchemy"
    names[11] = "Speechcraft"
    names[12] = "Alteration"
    names[13] = "Conjuration"
    names[14] = "Destruction"
    names[15] = "Illusion"
    names[16] = "Restoration"
    names[17] = "Enchanting"
    Return names
EndFunction

; Writes the class's skills, health, magicka and stamina for the NPC's current level and race
; onto the reference (vanilla auto-calc formula, computed natively).
Bool Function ApplyClassStats(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20 || !EnsureClassStorage()
        Return False
    EndIf
    Actor npc = Slots[index]
    If npc == None || npc.IsDead()
        Return False
    EndIf
    Float[] values = NPCBAppearance.ClassStats(npc, npc.GetActorBase().GetClass())
    If values.Length != 21
        Return False
    EndIf
    String[] names = ClassSkillNames()
    Int i = 0
    While i < 18
        npc.SetActorValue(names[i], values[i])
        i += 1
    EndWhile
    npc.SetActorValue("Health", values[18])
    npc.SetActorValue("Magicka", values[19])
    npc.SetActorValue("Stamina", values[20])
    ClassStatsLevel[index] = npc.GetLevel()
    ; 0.3.47: every class change, race change, Reset, preset load and level sync ends here.
    NPCBAppearance.SyncRequiemPerks(npc)
    Return True
EndFunction

; Class of the slot's ActorBase (base-form data: every load re-applies it) plus its stats.
; No perks or spells are granted.
String Function ChangeMenuSlotClass(Int index, String classKey)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. No class changed."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. No class changed."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. No class changed."
    EndIf
    Actor npc = Slots[index]
    If npc == None || npc.IsDead()
        Return "NPC slot unavailable or dead. No class changed."
    EndIf
    If !EnsureClassStorage()
        Return "Class storage unavailable. No class changed."
    EndIf
    Class desired = NPCBAppearance.ResolveClass(classKey, npc)
    If desired == None
        Return "That class is not available. No class changed."
    EndIf
    Class original = NPCBAppearance.OriginalClass(npc)
    ActorBase base = npc.GetActorBase()
    base.SetClass(desired)
    If base.GetClass() != desired
        Return "Skyrim did not accept the class change. No class changed."
    EndIf
    String label = NPCBAppearance.ClassName(desired)
    If desired == original
        AssignedClasses[index] = None
        label = "Original"
    Else
        AssignedClasses[index] = desired
    EndIf
    Bool statsOk = ApplyClassStats(index)
    Debug.Trace("[NPCBuilder Class] slot=" + index + "; class=" + NPCBAppearance.ClassName(desired) + "; original=" + (desired == original) + "; level=" + npc.GetLevel() + "; stats=" + statsOk)
    If !statsOk
        Return "Class set to " + label + ", but its skills and attributes could NOT be applied."
    EndIf
    Return "Class set to " + label + " (level " + npc.GetLevel() + "): health " + (npc.GetBaseActorValue("Health") as Int) + ", magicka " + (npc.GetBaseActorValue("Magicka") as Int) + ", stamina " + (npc.GetBaseActorValue("Stamina") as Int) + ". Skills follow the class (perks: Perks & effects tab)."
EndFunction

; Rewrites stats only for NPCs whose level changed since their stats were last written.
String Function SyncMenuSlotClassStats()
    If Slots.Length != 20 || !EnsureClassStorage()
        Return "Class storage unavailable."
    EndIf
    Int updated = 0
    Int i = 0
    While i < 20
        If Slots[i] != None && !Slots[i].IsDead() && ClassStatsLevel[i] != Slots[i].GetLevel()
            If ApplyClassStats(i)
                updated += 1
            EndIf
        EndIf
        i += 1
    EndWhile
    Return "Class stats updated for " + updated + " NPC(s) whose level changed."
EndFunction

; Called through the DLL after each save load (the DLL first resets all 20 bases to their
; original classes): reapplies assigned classes, then syncs stats to current levels.
String Function RestoreMenuSlotClasses()
    If Slots.Length != 20 || !EnsureClassStorage()
        Return "Class storage unavailable."
    EndIf
    Int applied = 0
    Int i = 0
    While i < 20
        Class assigned = AssignedClasses[i]
        If assigned != None && Slots[i] != None
            ActorBase base = Slots[i].GetActorBase()
            base.SetClass(assigned)
            If base.GetClass() == assigned
                applied += 1
            EndIf
        EndIf
        i += 1
    EndWhile
    Return "Reapplied " + applied + " assigned class(es). " + SyncMenuSlotClassStats()
EndFunction

Bool Function EnsureCombatStyleStorage()
    If AssignedCombatStyles.Length == 0
        AssignedCombatStyles = New CombatStyle[20]
    EndIf
    Return AssignedCombatStyles.Length == 20
EndFunction

; Combat style of the slot's ActorBase (base-form data: every load re-applies it).
; Grants no spells, weapons or perks; the class is not changed (user decision).
; A fight already running keeps its style (engine locks it for the combat).
String Function ChangeMenuSlotCombatStyle(Int index, String styleKey)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. No combat style changed."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. No combat style changed."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. No combat style changed."
    EndIf
    Actor npc = Slots[index]
    If npc == None || npc.IsDead()
        Return "NPC slot unavailable or dead. No combat style changed."
    EndIf
    If !EnsureCombatStyleStorage()
        Return "Combat style storage unavailable. No combat style changed."
    EndIf
    CombatStyle desired = NPCBAppearance.ResolveCombatStyle(styleKey, npc)
    If desired == None
        Return "That combat style is not available. No combat style changed."
    EndIf
    CombatStyle original = NPCBAppearance.OriginalCombatStyle(npc)
    ActorBase base = npc.GetActorBase()
    base.SetCombatStyle(desired)
    If base.GetCombatStyle() != desired
        Return "Skyrim did not accept the combat style change. No combat style changed."
    EndIf
    String label = NPCBAppearance.CombatStyleName(desired)
    If desired == original
        AssignedCombatStyles[index] = None
        label = "Original"
    Else
        AssignedCombatStyles[index] = desired
    EndIf
    Debug.Trace("[NPCBuilder CombatStyle] slot=" + index + "; style=" + NPCBAppearance.CombatStyleName(desired) + "; original=" + (desired == original) + "; inCombat=" + npc.IsInCombat())
    String report = "Combat style set to " + label + ". It applies from the next fight"
    If npc.IsInCombat()
        report += " (the fight it is in now keeps the old style)"
    EndIf
    Return report + ". A style grants no spells or weapons: give it the gear and spells the style needs."
EndFunction

; Called through the DLL after each save load (the DLL first resets all 20
; bases to their original styles). Only touches slots with an assignment.
String Function RestoreMenuSlotCombatStyles()
    If AssignedCombatStyles.Length != 20 || Slots.Length != 20
        Return "No NPCB combat style assignments in this save."
    EndIf
    Int applied = 0
    Int i = 0
    While i < 20
        CombatStyle style = AssignedCombatStyles[i]
        If style != None && Slots[i] != None
            ActorBase base = Slots[i].GetActorBase()
            base.SetCombatStyle(style)
            If base.GetCombatStyle() == style
                applied += 1
            EndIf
        EndIf
        i += 1
    EndWhile
    Return "Reapplied " + applied + " assigned combat style(s)."
EndFunction

Bool Function EnsureSocialStorage()
    If FollowerEligible.Length == 0
        FollowerEligible = New Bool[20]
        MarriageEligible = New Bool[20]
        AddedFollowerFaction = New Bool[20]
        AddedMarriageFaction = New Bool[20]
        AssistanceRaised = New Bool[20]
        PreviousAssistance = New Float[20]
    EndIf
    Return FollowerEligible.Length == 20 && MarriageEligible.Length == 20 && AddedFollowerFaction.Length == 20 && AddedMarriageFaction.Length == 20 && AssistanceRaised.Length == 20 && PreviousAssistance.Length == 20
EndFunction

; Vanilla records the recruit/marriage dialogue checks (read from the installed
; plugins, docs/PLAN-077-FOLLOWERS.md). Referenced as anchors, never copied.
Faction Function PotentialFollowerFaction()
    Return Game.GetFormFromFile(0x5C84D, "Skyrim.esm") as Faction
EndFunction
Faction Function PotentialMarriageFaction()
    Return Game.GetFormFromFile(0x19809, "Skyrim.esm") as Faction
EndFunction
Faction Function PlayerMarriedFaction()
    Return Game.GetFormFromFile(0xC6472, "Skyrim.esm") as Faction
EndFunction
Bool Function WeddingRunning()
    Quest wedding = Game.GetFormFromFile(0x7404E, "Skyrim.esm") as Quest
    Return wedding != None && wedding.IsRunning()
EndFunction

; Eligible slots are in the potential follower/marriage factions while deployed,
; never while backstage or retired. Only memberships NPCB added are removed.
Function ApplySocialFactions(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20 || !EnsureSocialStorage()
        Return
    EndIf
    Actor npc = Slots[index]
    Faction follower = PotentialFollowerFaction()
    Faction marriage = PotentialMarriageFaction()
    Faction backstage = GetBackstageFaction()
    If npc == None || follower == None || marriage == None
        Return
    EndIf
    Bool deployed = SlotStates.Length == 20 && SlotStates[index] == 0 && (backstage == None || !npc.IsInFaction(backstage))
    If deployed && FollowerEligible[index]
        If npc.GetFactionRank(follower) < 0
            npc.AddToFaction(follower)
            AddedFollowerFaction[index] = True
        EndIf
    ElseIf AddedFollowerFaction[index]
        npc.RemoveFromFaction(follower)
        AddedFollowerFaction[index] = False
    EndIf
    If deployed && MarriageEligible[index] && !CountsAsChild(index) ; 0.3.73: the last gate
        If npc.GetFactionRank(marriage) < 0
            npc.AddToFaction(marriage)
            AddedMarriageFaction[index] = True
        EndIf
    ElseIf AddedMarriageFaction[index]
        npc.RemoveFromFaction(marriage)
        AddedMarriageFaction[index] = False
    EndIf
EndFunction

; 0.3.21-0.3.26 raised Assistance to 2 while follower-eligible. Since 0.3.27 Assistance belongs to
; the Behaviour settings (the plugin already gives 2), so this only ever undoes an old raise.
Function ApplyFollowerAssistance(Int index, Bool follower)
    Actor npc = Slots[index]
    If follower && !AssistanceRaised[index]
        Float current = npc.GetActorValue("Assistance")
        If current < 2.0
            PreviousAssistance[index] = current
            npc.SetActorValue("Assistance", 2.0)
            AssistanceRaised[index] = True
        EndIf
    ElseIf !follower && AssistanceRaised[index]
        npc.SetActorValue("Assistance", PreviousAssistance[index])
        AssistanceRaised[index] = False
    EndIf
EndFunction

String Function RelationshipName(Int rank)
    If rank <= -4
        Return "Archnemesis"
    ElseIf rank == -3
        Return "Enemy"
    ElseIf rank == -2
        Return "Foe"
    ElseIf rank == -1
        Return "Rival"
    ElseIf rank == 0
        Return "Acquaintance"
    ElseIf rank == 1
        Return "Friend"
    ElseIf rank == 2
        Return "Confidant"
    ElseIf rank == 3
        Return "Ally"
    EndIf
    Return "Lover"
EndFunction

; Menu: follower eligibility, marriage eligibility and relationship with the
; player in one confirmed action. Recruiting and proposing stay vanilla dialogue
; (Simple Follower Framework or vanilla handles the follower). Same reference;
; no plugin edits; CurrentFollowerFaction and active followers are never touched.
String Function SetMenuSlotSocial(Int index, Bool follower, Bool marriage, Int rank)
    If index < 0 || index >= 20 || Slots.Length != 20 || rank < -4 || rank > 4
        Return "Invalid slot or relationship. Nothing changed."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. Nothing changed."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. Nothing changed."
    EndIf
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    If npc == None || playerRef == None || npc.IsDead()
        Return "NPC slot unavailable or dead. Nothing changed."
    EndIf
    If !EnsureSocialStorage() || !EnsureLifecycle()
        Return "Follower storage unavailable. Nothing changed."
    EndIf
    Faction married = PlayerMarriedFaction()
    If married != None && npc.IsInFaction(married)
        Return npc.GetDisplayName() + " is your spouse: follower, marriage and relationship settings are locked (divorce is not supported)."
    EndIf
    ; 0.3.22: relationship and marriage may change while following; removing
    ; follower eligibility needs a dismissal first (vanilla dismissal handles state).
    If npc.IsPlayerTeammate() && !follower
        Return npc.GetDisplayName() + " is following you: dismiss them first to remove follower eligibility. Nothing changed."
    EndIf
    If npc.IsInDialogueWithPlayer()
        Return "Finish the conversation first. Nothing changed."
    EndIf
    If MarriageEligible[index] && !marriage && WeddingRunning()
        Return "A wedding is being arranged. Marriage eligibility cannot be removed now."
    EndIf
    ; 1.0.1-test7 (child Actors): never marriage-eligible, never Lover; Ally (3) is the highest rank.
    String childNote = ""
    ; 0.3.73 (item 130): the same with a child voice.
    If CountsAsChild(index) && (marriage || rank > 3)
        marriage = False
        If rank > 3
            rank = 3
        EndIf
        childNote = " Children cannot be Lovers or marriage-eligible: relationship set to Ally at most, marriage off."
        If !IsScabChildRace(npc.GetRace())
            childNote = " With a child voice there is no marriage and no Lover: relationship set to Ally at most, marriage off."
        EndIf
    EndIf
    If (follower || marriage) && rank < 1
        rank = 1
    EndIf
    Busy = True
    If npc.GetRelationshipRank(playerRef) != rank
        npc.SetRelationshipRank(playerRef, rank)
    EndIf
    Int actual = npc.GetRelationshipRank(playerRef)
    ; 0.3.27: no longer raises Assistance (Behaviour owns it); only undoes a raise from 0.3.21-0.3.26.
    ApplyFollowerAssistance(index, False)
    FollowerEligible[index] = follower
    MarriageEligible[index] = marriage
    ApplySocialFactions(index)
    Busy = False
    Debug.Trace("[NPCBuilder Social] slot=" + index + "; follower=" + follower + "; marriage=" + marriage + "; rank=" + actual + "; factions=" + AddedFollowerFaction[index] + "/" + AddedMarriageFaction[index])
    If actual != rank
        Return "Relationship could not be set (now " + RelationshipName(actual) + "). Eligibility saved; check the Papyrus log."
    EndIf
    String report = npc.GetDisplayName() + ": relationship " + RelationshipName(actual) + "; follower "
    If follower
        report += "yes"
    Else
        report += "no"
    EndIf
    report += "; marriage "
    If marriage
        report += "yes."
    Else
        report += "no."
    EndIf
    If (follower || marriage) && SlotStates[index] != 0
        report += " Takes effect once deployed (Deploy / Move to Player)."
    ElseIf follower
        report += " Talk to them to recruit."
    EndIf
    Return report + childNote
EndFunction

; Menu roster summary "F1M0R2T0W0": follower/marriage eligible, relationship
; rank with the player, following now (teammate), married to the player.
String Function GetMenuSlotSocial(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20 || Slots[index] == None
        Return ""
    EndIf
    Actor npc = Slots[index]
    Bool follower = FollowerEligible.Length == 20 && FollowerEligible[index]
    Bool marriage = MarriageEligible.Length == 20 && MarriageEligible[index]
    Faction married = PlayerMarriedFaction()
    Bool wed = married != None && npc.IsInFaction(married)
    Return "F" + (follower as Int) + "M" + (marriage as Int) + "R" + npc.GetRelationshipRank(Game.GetPlayer()) + "T" + (npc.IsPlayerTeammate() as Int) + "W" + (wed as Int)
EndFunction

; Menu Reset: back to the NPC's starting race, original face, base name and its
; own backstage station. NPA's look is NOT touched (running NPA's console command
; from Papyrus crashed the game in 0.7.7); the report tells the player to use
; NPA's own Revert. Same reference throughout:
; no recycling, ResetAI-style console reset, ActorBase record edit or respawn.
; SkyrimNet data is deliberately untouched.
String Function ResetMenuSlot(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. Nothing reset."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. Nothing reset."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. Nothing reset."
    EndIf
    If !Game.IsMovementControlsEnabled() || !Game.IsFightingControlsEnabled()
        Return "Player controls are restricted. Nothing reset."
    EndIf
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    If npc == None || playerRef == None || npc == playerRef
        Return "NPC slot or player unavailable. Nothing reset."
    EndIf
    ; 0.3.42 (user 2026-11-12): Reset on a dead NPC revives it first (and brings it over when it is not loaded nearby).
    String revivedNote = ""
    If npc.IsDead() && !playerRef.IsDead()
        Faction spouseFaction = PlayerMarriedFaction()
        If spouseFaction != None && npc.IsInFaction(spouseFaction)
            Return "Reset is not available for your spouse (divorce is not supported). Nothing reset."
        EndIf
        If CharGen.IsExternalEnabled()
            Return "Reset requires the tested non-external RaceMenu mode. Nothing reset."
        EndIf
        revivedNote = ResetReviveFirst(index)
        If revivedNote == ""
            Return "Skyrim did not revive " + npc.GetDisplayName() + ". Nothing reset."
        EndIf
    EndIf
    ; 0.7.118 (test 0817, user 2026-12-03): "Reset should reset, not require the player to track them all down. Only
    ; followers and spouses don't get reset." A living NPC that is not loaded nearby (backstage, or far away) is brought
    ; to the player first, like a dead one (0.3.42); Reset sends it back to its station at the end anyway.
    If revivedNote == "" && !npc.IsDead() && !playerRef.IsDead() && (npc.IsDisabled() || !npc.Is3DLoaded())
        If npc.IsPlayerTeammate()
            Return npc.GetDisplayName() + " is your follower: dismiss them first (Reset sends them backstage). Nothing reset."
        EndIf
        Faction farSpouse = PlayerMarriedFaction()
        If farSpouse != None && npc.IsInFaction(farSpouse)
            Return "Reset is not available for your spouse (divorce is not supported). Nothing reset."
        EndIf
        If CharGen.IsExternalEnabled()
            Return "Reset requires the tested non-external RaceMenu mode. Nothing reset."
        EndIf
        String farBlocker = ManageBlocker(index)
        If farBlocker != ""
            Return farBlocker + " Nothing reset."
        EndIf
        DeploySlot(index, True)
        Int farAttempts = 0
        While !npc.Is3DLoaded() && farAttempts < 50
            Utility.Wait(0.1)
            farAttempts += 1
        EndWhile
        revivedNote = "Brought to you first. "
    EndIf
    If npc.IsDead() || npc.IsDisabled() || !npc.Is3DLoaded() || playerRef.IsDead()
        Return revivedNote + "NPC must be alive and loaded nearby. Nothing reset."
    EndIf
    If npc.IsPlayerTeammate()
        Return npc.GetDisplayName() + " is your follower: dismiss them first (Reset sends them backstage). Nothing reset."
    EndIf
    If npc.IsInCombat() || playerRef.IsInCombat() || npc.IsInDialogueWithPlayer() || npc.GetCurrentScene() != None || npc.IsOnMount() || npc.IsCommandedActor()
        Return "Finish combat, dialogue, scenes or commanded activity first. Nothing reset."
    EndIf
    Faction married = PlayerMarriedFaction()
    If married != None && npc.IsInFaction(married)
        Return "Reset is not available for your spouse (divorce is not supported). Nothing reset."
    EndIf
    If CharGen.IsExternalEnabled()
        Return "Reset requires the tested non-external RaceMenu mode. Nothing reset."
    EndIf
    If !EnsureAppearanceStorage() || !EnsureLifecycle()
        Return "Appearance or lifecycle storage unavailable. Nothing reset."
    EndIf
    If AppearanceRestoring[index]
        Return "Appearance restoration is already running. Nothing reset."
    EndIf
    ActorBase base = npc.GetActorBase()
    ; NOT base.GetRace(): RaceMenu/engine race switches overwrite the base's race
    ; in memory too (seen in 0.7.6: base of a changed NPC reported Argonian).
    Race baseRace = OriginalRace()
    String original = OriginalPresets[index]
    Bool changed = AppearancePresets[index] != "" || npc.GetRace() != baseRace
    Bool hasOriginal = original != "" && NPCBAppearance.HasPreset(original)
    ; 0.3.72 (1.1.0-test16): a child wears the child's head, which must never stay on the adult it becomes again.
    Bool wasChild = IsScabChildRace(npc.GetRace())
    Busy = True
    AppearanceRestoring[index] = True
    ; 1. NPCB stops reapplying its assignment on load.
    AppearancePresets[index] = ""
    AppearanceRaces[index] = None
    HumanPresets[index] = ""
    ShareLook(index) ; 0.3.53
    ; 3. Race and face. With an original snapshot: the same path as a normal
    ; change back to a human race (which the user saw work), loading the
    ; original look and keeping it as this slot's assignment so it is restored
    ; on load. Without one (changed by 0.7.4 or older): clear RaceMenu's preset
    ; and let the CK face show (fallback, may look off; reported).
    Bool raceOk = True
    Bool faceOk = True
    If changed || hasOriginal
        NPCBAppearance.ShowOwnEyes(npc) ; 0.3.58: before its LoadCharacter, so the original look comes back with its own eyes
        If npc.GetRace() != baseRace
            npc.SetRace(baseRace)
            Int attempts = 0
            While npc.GetRace() != baseRace && attempts < 50
                Utility.Wait(0.1)
                attempts += 1
            EndWhile
        EndIf
        raceOk = npc.GetRace() == baseRace
        If raceOk && ChildFromRace.Length == 20
            ChildFromRace[index] = None ; 0.3.72: an adult again, nothing to go back to
        EndIf
        If raceOk && wasChild
            TakeChildOutfit(index, npc) ; 1.2.1-test1 (roadmap 167): as child -> adult (token back, child outfit off)
        EndIf
        If raceOk
            NPCBAppearance.RestoreSkinTone(npc, original)
        EndIf
        If raceOk && hasOriginal
            ; 0.3.72: through RaceLookKey, so the Actor's own face skin is back on its record before the head is built.
            faceOk = LoadLookTwice(npc, baseRace, original)
            If faceOk
                AppearancePresets[index] = original
                AppearanceRaces[index] = baseRace
                NPCBAppearance.MarkOwnLook(npc) ; 0.3.52
            EndIf
        EndIf
        If raceOk && wasChild && (!hasOriginal || !faceOk)
            ; 0.3.72: no original face to load after a child: the Nord starter face (RaceMenu's ClearPreset would leave the
            ; child's head on the adult body).
            String plain = StarterPreset(baseRace, npc)
            faceOk = plain != "" && NPCBAppearance.HasPreset(plain) && LoadLookTwice(npc, baseRace, plain)
            If faceOk
                AppearancePresets[index] = plain
                AppearanceRaces[index] = baseRace
                NPCBAppearance.MarkOwnLook(npc)
            EndIf
        ElseIf raceOk && !hasOriginal
            CharGen.ClearPreset(base)
            npc.QueueNiNodeUpdate()
            Utility.Wait(0.2)
            NPCBAppearance.MarkOwnLook(npc) ; 0.3.52: Reset hands the look back to Actor Builder
        EndIf
    EndIf
    AppearanceRestoring[index] = False
    ShareLook(index) ; 0.3.53
    ; 1.2.1-test1 (roadmap 167, hub 2026-12-18): Reset always gives a clothes token back and forgets it, child or not.
    ReturnClothesToken(index, npc)
    ; 4. Name back to the base record's name.
    String baseName = base.GetName()
    Bool nameOk = True
    If baseName != "" && npc.GetDisplayName() != baseName
        npc.SetDisplayName(baseName, False)
        nameOk = npc.GetDisplayName() == baseName
    EndIf
    ; 0.3.20: original voice back (user decision), assignment cleared.
    Bool voiceOk = True
    VoiceType originalVoice = NPCBAppearance.OriginalVoice(npc)
    If originalVoice != None && base.GetVoiceType() != originalVoice
        base.SetVoiceType(originalVoice)
        voiceOk = base.GetVoiceType() == originalVoice
    EndIf
    MarkChildVoice(index) ; 0.3.73
    If EnsureVoiceStorage() && voiceOk
        AssignedVoices[index] = None
    EndIf
    ; 0.3.23: original combat style back (user decision), assignment cleared.
    Bool styleOk = True
    CombatStyle originalStyle = NPCBAppearance.OriginalCombatStyle(npc)
    If originalStyle != None && base.GetCombatStyle() != originalStyle
        base.SetCombatStyle(originalStyle)
        styleOk = base.GetCombatStyle() == originalStyle
    EndIf
    If EnsureCombatStyleStorage() && styleOk
        AssignedCombatStyles[index] = None
    EndIf
    ; 0.3.25: original class back (user decision pattern), assignment cleared, stats rewritten.
    Bool classOk = True
    Class originalClass = NPCBAppearance.OriginalClass(npc)
    If originalClass != None && base.GetClass() != originalClass
        base.SetClass(originalClass)
        classOk = base.GetClass() == originalClass
    EndIf
    If EnsureClassStorage() && classOk
        AssignedClasses[index] = None
        ApplyClassStats(index)
    EndIf
    ; 0.3.26: spells back to none (user decision 2026-11-07): every spell added to this NPC that a
    ; spell tome teaches (NPCB- or console-taught). Spells from the record/SPID and other mods' hidden
    ; abilities are left alone (RemoveSpell cannot remove record spells anyway). Never UnequipSpell:
    ; DevBench showed it stops the NPC's AI from choosing that spell again.
    Int spellsRemoved = 0
    Spell[] taught = NPCBAppearance.CatalogSpellsKnown(npc)
    Int spellIndex = 0
    While spellIndex < taught.Length
        If taught[spellIndex] != None
            npc.RemoveSpell(taught[spellIndex])
            spellsRemoved += 1
        EndIf
        spellIndex += 1
    EndWhile
    Bool spellsOk = NPCBAppearance.CatalogSpellsKnown(npc).Length == 0
    ; 0.3.27: personality back to the plugin's values and NPCB's essential default (user decision
    ; 2026-11-08). Other mods' aliases are never touched; the base flag only when it is NPCB's leftover (0.3.33).
    Bool behaviourOk = False
    Bool leftoverCleared = False
    If EnsureBehaviourStorage()
        ProtectionChoice[index] = 0
        PersonalityChoice[index] = 0
        ; 0.3.33: Reset means "back to the plugin", whose record is not essential.
        If ClearLeftoverBaseEssential(index) == 1
            leftoverCleared = True
        EndIf
        Int[] plugin = NPCBAppearance.OriginalPersonality(npc)
        Bool personalityOk = plugin.Length == 4 && ApplyPersonality(index, plugin[0], plugin[1], plugin[2], plugin[3])
        behaviourOk = personalityOk && ApplyProtection(index)
    EndIf
    ; 0.3.21: follower/marriage eligibility off, relationship back to Acquaintance
    ; (user decision); Assistance back to its earlier value.
    Bool socialOk = True
    If EnsureSocialStorage()
        If !(MarriageEligible[index] && WeddingRunning())
            ApplyFollowerAssistance(index, False)
            FollowerEligible[index] = False
            MarriageEligible[index] = False
            ApplySocialFactions(index)
            If npc.GetRelationshipRank(playerRef) != 0
                npc.SetRelationshipRank(playerRef, 0)
            EndIf
            socialOk = npc.GetRelationshipRank(playerRef) == 0
        Else
            socialOk = False
        EndIf
    EndIf
    Busy = False
    ; 5. Back to its own station with the movement lock (existing recall path).
    ObjectReference station = GetStation(index)
    Bool stationOk = False
    If station != None && station.GetParentCell() != None
        MoveBackstage(index, False)
        stationOk = SlotStates[index] == 1 && StationMoveLocks[index] && npc.GetParentCell() == station.GetParentCell() && npc.GetDistance(station) <= 96.0
    EndIf
    Debug.Trace("[NPCBuilder Reset] slot=" + index + "; changed=" + changed + "; original=" + hasOriginal + "; race=" + raceOk + "; face=" + faceOk + "; name=" + nameOk + "; station=" + stationOk + "; voice=" + voiceOk + "; combatStyle=" + styleOk + "; class=" + classOk + "; spellsRemoved=" + spellsRemoved + "; spells=" + spellsOk + "; social=" + socialOk + "; behaviour=" + behaviourOk)
    String report = revivedNote + "Reset " + npc.GetDisplayName() + ": "
    If !raceOk
        report += "race could NOT be restored; "
    ElseIf !faceOk
        report += "race restored, original face could NOT be reapplied; "
    ElseIf changed && !hasOriginal
        report += "race restored; no original snapshot (changed before 0.7.5), CK face shown but later race changes may carry old head parts; "
    Else
        report += "race and face restored; "
    EndIf
    If !nameOk
        report += "name NOT restored; "
    EndIf
    If !voiceOk
        report += "voice NOT restored; "
    EndIf
    If !styleOk
        report += "combat style NOT restored; "
    EndIf
    If !classOk
        report += "class NOT restored; "
    EndIf
    If !socialOk
        report += "follower/marriage settings NOT cleared (wedding pending?); "
    EndIf
    If spellsRemoved > 0
        report += "removed " + spellsRemoved + " taught spell(s); "
    EndIf
    If !spellsOk
        report += "some taught spells could NOT be removed; "
    EndIf
    If !behaviourOk
        report += "personality/essential NOT restored; "
    EndIf
    If leftoverCleared
        report += "old essential base flag cleared; "
    EndIf
    If stationOk
        report += "back at its station."
    Else
        report += "station return not verified."
    EndIf
    report += " If it wears an NPA look, open NPA (Shift+N) and press Revert."
    Return report
EndFunction

; ---------------------------------------------------------------------------------------------
; ---------------------------------------------------------------------------------------------
; 0.3.35 NPC presets (user design 2026-11-09, docs/PLAN-080-NPC-PRESETS.md). The files live under
; SKSE/Plugins/NPCB/Presets and are shared by every save; NPCBAppearance's natives read and write them.

; "Save NPC" (runs when the menu closes). 0.3.45 (user 2026-11-14: "make NPA the primary source of visual
; transformation"): presets carry no face any more (face=none, like Copy NPC captures), so nothing is captured and
; the NPC no longer has to be nearby. The 0.3.35 face capture is kept below, commented out, in case it comes back.
String Function SaveMenuSlotPreset(Int index, String presetName)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. Nothing saved."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. Nothing saved."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. Nothing saved."
    EndIf
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    If npc == None || playerRef == None || npc.IsDead()
        Return "NPC slot unavailable or dead. Nothing saved."
    EndIf
    If !EnsureAppearanceStorage() || !EnsureBehaviourStorage() || !EnsureSocialStorage()
        Return "Actor Builder storage unavailable. Nothing saved."
    EndIf
    ; No face key: NPCBAppearance.SavePreset writes face=none (0.7.56 DLL).
    String faceKey = ""
    ; 0.3.35-0.3.44 face capture (disabled 0.3.45, kept for a possible return):
    ; String faceKey = AppearancePresets[index]
    ; If faceKey == ""
    ;     If !npc.Is3DLoaded()
    ;         Return npc.GetDisplayName() + " still has its original face, which Actor Builder must capture first: bring it near you (Move to player) and save again. Nothing saved."
    ;     EndIf
    ;     If CharGen.IsExternalEnabled() || !NPCBAppearance.HasFace(npc)
    ;         Return "The face of " + npc.GetDisplayName() + " cannot be captured right now. Nothing saved."
    ;     EndIf
    ;     Busy = True
    ;     String captured = NPCBAppearance.NewPresetKey(npc)
    ;     If captured != ""
    ;         CharGen.SaveCharacterPreset(npc, captured)
    ;         If NPCBAppearance.StagePreset(captured, npc)
    ;             faceKey = captured
    ;             If OriginalPresets[index] == "" && npc.GetRace() == OriginalRace()
    ;                 OriginalPresets[index] = captured
    ;             EndIf
    ;         EndIf
    ;     EndIf
    ;     Busy = False
    ;     If faceKey == ""
    ;         Return "The face of " + npc.GetDisplayName() + " could not be captured (an NPA look has no face file: manage NPA looks in NPA). Nothing saved."
    ;     EndIf
    ; EndIf
    Int protection = ProtectionChoice[index]
    If protection < 1 || protection > 3
        protection = 1
    EndIf
    Int[] personality = New Int[4]
    personality[0] = npc.GetBaseActorValue("Aggression") as Int
    personality[1] = npc.GetBaseActorValue("Confidence") as Int
    personality[2] = npc.GetBaseActorValue("Morality") as Int
    personality[3] = npc.GetBaseActorValue("Assistance") as Int
    String result = NPCBAppearance.SavePreset(presetName, npc, faceKey, protection, personality, FollowerEligible[index], MarriageEligible[index], npc.GetRelationshipRank(playerRef))
    Debug.Trace("[NPCBuilder Presets] save slot=" + index + "; name=" + presetName + "; face=" + faceKey + "; result=" + result)
    Return result
EndFunction

; "Load NPC" (queued like a race change: the menu closes, the NPC must be alive and loaded nearby). Renames it,
; puts the preset's race and face on it, then voice, class, combat style, spells (taught spells replaced),
; behaviour and follower & relationship, each through the same function the menu uses.
String Function LoadMenuSlotPreset(Int index, String presetId)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. Nothing loaded."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. Nothing loaded."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. Nothing loaded."
    EndIf
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    If npc == None || playerRef == None || npc == playerRef
        Return "NPC slot or player unavailable. Nothing loaded."
    EndIf
    If npc.IsDead() || npc.IsDisabled() || !npc.Is3DLoaded() || playerRef.IsDead()
        Return npc.GetDisplayName() + " must be alive and loaded nearby (Move to player first). Nothing loaded."
    EndIf
    If npc.IsInCombat() || playerRef.IsInCombat() || npc.IsInDialogueWithPlayer() || npc.GetCurrentScene() != None || npc.IsOnMount() || npc.IsCommandedActor()
        Return "Finish combat, dialogue, scenes or commanded activity before loading a preset. Nothing loaded."
    EndIf
    If CharGen.IsExternalEnabled()
        Return "Presets require the tested non-external RaceMenu mode. Nothing loaded."
    EndIf
    ; 1.0.1-test7 (child Actors): a preset carries an adult race, face and marriage choice; none of them go onto a child.
    If IsScabChildRace(npc.GetRace())
        Return npc.GetDisplayName() + " is a child Actor: presets cannot be loaded onto children (turn them back to their race first). Nothing loaded."
    EndIf
    If !IsMenuRace(npc.GetRace()) || !NPCBAppearance.HasFace(npc) || !EnsureAppearanceStorage() || AppearanceRestoring[index]
        Return "The appearance of " + npc.GetDisplayName() + " cannot be changed right now. Nothing loaded."
    EndIf
    String[] f = NPCBAppearance.PresetFields(presetId)
    If f.Length < 17
        Return "That preset cannot be read (deleted or damaged?). Nothing loaded."
    EndIf
    Int sex = 0
    If f[2] == "Female"
        sex = 1
    EndIf
    If npc.GetActorBase().GetSex() != sex
        Return "Presets only load onto an NPC of the same sex. Nothing loaded."
    EndIf
    Race desired = ResolveMenuRace(f[3])
    If desired == None
        Return "The preset's race is not one Actor Builder supports. Nothing loaded."
    EndIf
    String sourceKey = ""
    ; 0.3.45 (user 2026-11-14: NPA is the source of looks): every preset loads without a face, whatever it was saved
    ; with: same race = the face is left alone, another race = that race's starter face, like a normal race change.
    ; Face files of presets saved by 0.3.35-0.3.44 stay in their folder, unused (NPCBAppearance.PresetImportFace kept).
    Bool keepFace = npc.GetRace() == desired
    If !keepFace
        sourceKey = StarterPreset(desired, npc)
        If sourceKey == "" || !NPCBAppearance.HasPreset(sourceKey)
            Return "Starter appearance files for this race are missing from the NPCB mod. Nothing loaded."
        EndIf
    EndIf
    String oldName = npc.GetDisplayName()
    Busy = True
    Bool raceOk = True
    Bool faceOk = True
    If !keepFace
        NPCBAppearance.ShowOwnEyes(npc) ; 0.3.58: no vampire eyes in a snapshot, none left on the record
        ; Before the first NPCB change the face is still the original one: keep it for Reset (as a race change does).
        If AppearancePresets[index] == "" && OriginalPresets[index] == "" && npc.GetRace() == OriginalRace()
            String original = NPCBAppearance.NewPresetKey(npc)
            If original != ""
                CharGen.SaveCharacterPreset(npc, original)
                If NPCBAppearance.StagePreset(original, npc)
                    OriginalPresets[index] = original
                EndIf
            EndIf
        EndIf
        AppearancePresets[index] = sourceKey
        AppearanceRaces[index] = desired
        AppearanceRestoring[index] = True
        ShareLook(index) ; 0.3.53
        If npc.GetRace() != desired
            npc.SetRace(desired)
            Int attempts = 0
            While npc.GetRace() != desired && attempts < 50
                Utility.Wait(0.1)
                attempts += 1
            EndWhile
        EndIf
        raceOk = npc.GetRace() == desired
        If !IsBeastRace(desired)
            NPCBAppearance.RestoreSkinTone(npc, sourceKey)
            HumanPresets[index] = sourceKey
        EndIf
        String loadKey = NPCBAppearance.RaceLookKey(sourceKey, npc) ; 0.3.59 (fix B)
        faceOk = CharGen.LoadCharacter(npc, desired, loadKey)
        Utility.Wait(0.1)
        If faceOk
            faceOk = CharGen.LoadCharacter(npc, desired, loadKey)
        EndIf
        Utility.Wait(0.1)
        If faceOk
            NPCBAppearance.MarkOwnLook(npc) ; 0.3.52
            NPCBAppearance.ApplyRaceEyes(npc) ; 0.3.58: a vampire race's own eyes
        EndIf
        AppearanceRestoring[index] = False
        ShareLook(index) ; 0.3.53
    EndIf
    Busy = False
    String problems = ""
    If !raceOk || !faceOk || !NPCBAppearance.HasFace(npc)
        problems += " Race/face incomplete (check NPCBMenu.log)."
    EndIf
    ; The rest through the menu's own functions (each records NPCB's choice for later loads).
    If f[1] != "" && f[1] != npc.GetDisplayName()
        String renamed = RenameMenuSlot(index, f[1])
        If npc.GetDisplayName() != f[1]
            problems += " Name: " + renamed
        EndIf
    EndIf
    String voice = ChangeMenuSlotVoice(index, f[4])
    If StringUtil.Find(voice, "Voice set to ") != 0 || StringUtil.Find(voice, "could NOT") >= 0
        problems += " Voice: " + voice
    EndIf
    String klass = ChangeMenuSlotClass(index, f[5])
    If StringUtil.Find(klass, "Class set to ") != 0 || StringUtil.Find(klass, "could NOT") >= 0
        problems += " Class: " + klass
    EndIf
    String style = ChangeMenuSlotCombatStyle(index, f[6])
    If StringUtil.Find(style, "Combat style set to ") != 0 || StringUtil.Find(style, "could NOT") >= 0
        problems += " Combat style: " + style
    EndIf
    ; Spells: the taught ones go (like Reset), the preset's come in.
    Spell[] taught = NPCBAppearance.CatalogSpellsKnown(npc)
    Int s = 0
    While s < taught.Length
        If taught[s] != None
            npc.RemoveSpell(taught[s])
        EndIf
        s += 1
    EndWhile
    Spell[] spells = NPCBAppearance.PresetSpells(presetId)
    Int added = 0
    s = 0
    While s < spells.Length
        If spells[s] != None && npc.AddSpell(spells[s], False)
            added += 1
        EndIf
        s += 1
    EndWhile
    If f[16] != "0"
        problems += " " + f[16] + " spell(s) skipped: their mod is not loaded."
    EndIf
    String behaviour = RecordMenuSlotBehaviour(index, f[8] as Int, f[9] as Int, f[10] as Int, f[11] as Int, f[12] as Int, True)
    If StringUtil.Find(behaviour, "could NOT") >= 0 || StringUtil.Find(behaviour, "Nothing recorded") >= 0
        problems += " Behaviour: " + behaviour
    EndIf
    String social = SetMenuSlotSocial(index, f[13] == "1", f[14] == "1", f[15] as Int)
    If StringUtil.Find(social, "Nothing changed") >= 0 || StringUtil.Find(social, "NOT") >= 0 || StringUtil.Find(social, "locked") >= 0 || StringUtil.Find(social, "set to Ally at most") >= 0
        problems += " Follower & relationship: " + social
    EndIf
    Debug.Trace("[NPCBuilder Presets] load slot=" + index + "; preset=" + presetId + "; face=" + sourceKey + "; race=" + raceOk + "; faceOk=" + faceOk + "; spells=" + added + "; problems=" + problems)
    String report = "Loaded preset \"" + f[0] + "\" onto " + oldName
    If oldName != npc.GetDisplayName()
        report += " (now " + npc.GetDisplayName() + ")"
    EndIf
    report += ":" + RaceLabel(desired) + ", " + added + " spell(s)."
    If problems != ""
        report += " Problems:" + problems
    EndIf
    Return report + " If it wears an NPA look, open NPA (Shift+N) and press Revert."
EndFunction

; 0.3.34: every top-left game message of the controller is also kept in the menu's notification log.
; 0.3.66 (1.0.1-test2): shown through the DLL like NPCBMenuBridge.Notify (names keep their spelling), so a test build's
; AI hooks `quiet` (filming) can keep it off the screen. Was Debug.Notification(text).
Function Note(String text)
    NPCBAppearance.ShowNotification(text)
    NPCBAppearance.LogNotification(text)
EndFunction

; 0.3.27 behaviour: personality + essential / protected / mortal, and Revive.
Quest Function BehaviourQuest()
    Return Game.GetFormFromFile(0x1302, "NPCBuilder.esp") as Quest
EndFunction

Bool Function EnsureBehaviourStorage()
    If ProtectionChoice.Length == 0
        ProtectionChoice = New Int[20]
    EndIf
    If PersonalityChoice.Length == 0
        PersonalityChoice = New Int[20]
    EndIf
    Return ProtectionChoice.Length == 20 && PersonalityChoice.Length == 20
EndFunction

; Start Game Enabled, so it normally runs already; started here for saves where it did not.
Bool Function EnsureBehaviourQuest()
    Quest behaviour = BehaviourQuest()
    If behaviour == None
        Return False
    EndIf
    If !behaviour.IsRunning()
        behaviour.Start()
    EndIf
    Return behaviour.IsRunning()
EndFunction

; Puts the slot in the Essential alias, the Protected alias or neither. Never touches any other
; mod's aliases or the base record flag: other sources keep working and the menu names them.
; (The one exception, ClearLeftoverBaseEssential below, runs only for Mortal/Protected and Reset.)
Bool Function ApplyProtection(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20 || !EnsureBehaviourStorage() || !EnsureBehaviourQuest()
        Return False
    EndIf
    Actor npc = Slots[index]
    Quest behaviour = BehaviourQuest()
    ReferenceAlias essential = behaviour.GetAlias(index) as ReferenceAlias
    ReferenceAlias protect = behaviour.GetAlias(20 + index) as ReferenceAlias
    If npc == None || essential == None || protect == None
        Return False
    EndIf
    Int choice = ProtectionChoice[index]
    If choice == 0
        choice = 1
    EndIf
    If choice != 1 && essential.GetReference() != None
        essential.Clear()
    EndIf
    If choice != 2 && protect.GetReference() != None
        protect.Clear()
    EndIf
    If choice == 1 && essential.GetActorReference() != npc
        essential.ForceRefTo(npc)
    ElseIf choice == 2 && protect.GetActorReference() != npc
        protect.ForceRefTo(npc)
    EndIf
    If choice == 1
        Return essential.GetActorReference() == npc && protect.GetReference() == None
    ElseIf choice == 2
        Return protect.GetActorReference() == npc && essential.GetReference() == None
    EndIf
    Return essential.GetReference() == None && protect.GetReference() == None
EndFunction

; 0.3.33 (user decision 2026-11-09, option B): a save that changed an NPCB base while the OLD plugin
; (<= 0.3.24) made it essential keeps that flag for good (the save stores the base's whole ACBS block,
; which wins over the plugin record; ReSaver 2026-11-09). Cleared only when the DLL says it is NPCB's own
; leftover (plugin record not essential, Simple Follower Framework not holding the NPC).
; Returns -1 cannot tell, 0 nothing to clear, 1 cleared, 2 found but the game kept the flag.
Int Function ClearLeftoverBaseEssential(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20 || Slots[index] == None
        Return -1
    EndIf
    Actor npc = Slots[index]
    Int verdict = NPCBAppearance.LeftoverBaseEssential(npc)
    If verdict != 1
        Return verdict
    EndIf
    ActorBase base = npc.GetActorBase()
    base.SetEssential(False)
    Bool cleared = !base.IsEssential()
    Debug.Trace("[NPCBuilder Behaviour] slot=" + index + "; leftover essential base flag cleared=" + cleared)
    If cleared
        Return 1
    EndIf
    Return 2
EndFunction

; Called through the DLL after every save load (alias fills are saved, so this normally changes
; nothing; it covers the first load after installing NPCBuilder.esp 0.3.27).
String Function RestoreMenuSlotBehaviour()
    If Slots.Length != 20 || !EnsureBehaviourStorage()
        Return "Behaviour: no NPCB slots in this save yet."
    EndIf
    If !EnsureBehaviourQuest()
        Return "Behaviour quest NPCBBehaviourQuest unavailable or not running: NPCB essential/protected cannot be applied."
    EndIf
    String leftover = ""
    If !LeftoverEssentialChecked
        ; Once per save: NPCs already set to Mortal/Protected before 0.3.33.
        Int cleared = 0
        Bool unknown = False
        Int c = 0
        While c < 20
            If ProtectionChoice[c] == 2 || ProtectionChoice[c] == 3
                Int verdict = ClearLeftoverBaseEssential(c)
                If verdict == 1
                    cleared += 1
                ElseIf verdict != 0
                    unknown = True
                EndIf
            EndIf
            c += 1
        EndWhile
        LeftoverEssentialChecked = !unknown
        leftover = " Old essential base flag cleared on " + cleared + " Mortal/Protected NPC(s)."
        If unknown
            leftover += " Some could not be checked; tried again next load."
        EndIf
    EndIf
    Int good = 0
    Int i = 0
    While i < 20
        If Slots[i] != None && ApplyProtection(i)
            good += 1
        EndIf
        i += 1
    EndWhile
    String migrated = ""
    If !BehaviourDefaultsMigrated
        migrated = " Old plugin personality moved to the new defaults on " + MigrateBehaviourDefaults() + " NPC(s)."
        BehaviourDefaultsMigrated = True
    EndIf
    String outfits = ""
    If !DefaultOutfitCleared
        outfits = " Default outfit removed from " + ClearDefaultOutfits() + " NPC(s)."
        DefaultOutfitCleared = True
    EndIf
    If !ChildClothesMoved
        outfits += MoveChildClothes()
        ChildClothesMoved = True
    EndIf
    If !ChildGreenMoved
        outfits += MoveToGreenOutfit()
        ChildGreenMoved = True
    EndIf
    Return "Behaviour: essential/protected aliases in place for " + good + " of 20 NPC(s)." + migrated + leftover + outfits + ClearChildMarriage()
EndFunction

; 0.3.67 (1.0.1-test4, item 75): once per save. NPCBuilder.esp now gives the 20 base records an empty default outfit
; (NPCB_EmptyOutfit 0x1500), so new games start naked. In a save made before that, each Actor still carries the old
; default-outfit clothes of the outfit 1.0.0's records used (Skyrim.esm 0x01DC10), which the engine put on it and keeps
; hidden from its inventory. The engine's SetOutfit removes the items of the outfit the base record holds at that moment
; (Actor::SetDefaultOutfit -> RemoveOutfitItems(npc->defaultOutfit)), and the base now holds the empty one. So: SetOutfit
; to the old outfit first (the base points at it again; items it already has stay), then to the empty one, which removes
; every item tagged as that old outfit's. Items the player gave the Actor carry no outfit tag and stay. An Actor whose
; base outfit something else changed (another mod's SetOutfit, kept in the save) is left alone.
; Skyrim.esm 0x01DC10 is read only as the key to match the old outfit items, never given out.
Int Function ClearDefaultOutfits()
    Outfit empty = Game.GetFormFromFile(0x1500, "NPCBuilder.esp") as Outfit
    Outfit old = Game.GetFormFromFile(0x01DC10, "Skyrim.esm") as Outfit
    If empty == None || old == None
        Return 0
    EndIf
    Int count = 0
    Int i = 0
    While i < 20
        Actor npc = Slots[i]
        If npc != None && npc.GetActorBase().GetOutfit(False) == empty
            ; What it wears now (player-given armour included), put back on afterwards if the outfit swap took it off.
            Form[] worn = New Form[32]
            Int n = 0
            Int bit = 0
            While bit < 32
                Form piece = npc.GetWornForm(Math.LeftShift(1, bit))
                If piece != None && worn.Find(piece) < 0
                    worn[n] = piece
                    n += 1
                EndIf
                bit += 1
            EndWhile
            npc.SetOutfit(old, False)
            npc.SetOutfit(empty, False)
            Utility.Wait(0.25) ; the outfit swap finishes on the engine's side first (SeverActions: "SetOutfit is async")
            Int k = 0
            While k < n
                If npc.GetItemCount(worn[k]) > 0 && !npc.IsEquipped(worn[k])
                    npc.EquipItem(worn[k], False, True)
                EndIf
                k += 1
            EndWhile
            count += 1
        EndIf
        i += 1
    EndWhile
    Return count
EndFunction

; Once per save: an NPC whose personality NPCB never set and that still has a value of the OLD plugin
; (0.3.11-0.3.24: aggression 0, confidence 4, morality 0, assistance 2) gets the current plugin's value
; for that field. Values anything else changed are left alone (the Behaviour tab shows them).
Int Function MigrateBehaviourDefaults()
    String[] names = New String[4]
    names[0] = "Aggression"
    names[1] = "Confidence"
    names[2] = "Morality"
    names[3] = "Assistance"
    Int[] old = New Int[4]
    old[0] = 0
    old[1] = 4
    old[2] = 0
    old[3] = 2
    Int changedNpcs = 0
    Int i = 0
    While i < 20
        Actor npc = Slots[i]
        If npc != None && PersonalityChoice[i] < 10000
            Int[] plugin = NPCBAppearance.OriginalPersonality(npc)
            Bool changed = False
            Int f = 0
            While plugin.Length == 4 && f < 4
                If plugin[f] != old[f] && (npc.GetBaseActorValue(names[f]) as Int) == old[f]
                    npc.SetActorValue(names[f], plugin[f] as Float)
                    changed = True
                EndIf
                f += 1
            EndWhile
            If changed
                changedNpcs += 1
            EndIf
        EndIf
        i += 1
    EndWhile
    Return changedNpcs
EndFunction


; "P<choice>" plus "A#C#M#S#" when NPCB set the personality. Read when the menu opens.
; 0.3.40 (menu 0.7.51, menu opening speed): the controller's own roster fields for all 20 slots in ONE call, asking the
; game almost nothing (quest state once instead of 60 times). The DLL reads names, races, relationship rank, teammate
; and marriage itself in C++. 0..19 state (as GetMenuSlotState), 20..39 "F<0/1>M<0/1>", 40..59 as GetMenuSlotBehaviour.
; 0.3.45 (menu 0.7.56): field 60 is the controller version, for the bug report's summary.txt.
; 0.3.52 (menu 0.7.81): field 60 is the plain version again (0.3.51 added "looks" flags for the removed 0.7.80 button).
; assignment from a race change or Load NPC), "0" elsewhere; the menu shows "Keep this NPC's current look" for the 1s.
String[] Function GetMenuRosterCore()
    String[] core = New String[61]
    String common = ""
    If Busy || InitializationInProgress || IsStarting() || IsStopping()
        common = "Busy"
    ElseIf !IsRunning()
        common = "Not running"
    EndIf
    Int i = 0
    While i < 20
        If common != ""
            core[i] = common
        ElseIf i >= NextSlot
            core[i] = "Unprepared"
        ElseIf SlotStates.Length != 20
            core[i] = "Invalid state"
        ElseIf SlotStates[i] < 0 || SlotStates[i] > 2
            core[i] = "Invalid state"
        Else
            core[i] = StateLabel(i)
        EndIf
        Bool follower = FollowerEligible.Length == 20 && FollowerEligible[i]
        Bool marriage = MarriageEligible.Length == 20 && MarriageEligible[i]
        core[i + 20] = "F" + (follower as Int) + "M" + (marriage as Int)
        core[i + 40] = GetMenuSlotBehaviour(i)
        i += 1
    EndWhile
    core[60] = "0.3.77" ; 0.3.77 1.2.1-test3: token clothes worn after the trade window closes (DLL), every part equipped, body checked by the DLL then 3D rebuilt or disable/enable, one outfit change per child at a time; 0.3.76 1.2.1-test2: token clothes put on at once (test1 C3), children wear the green token outfit (token recorded), test1 saves moved; 0.3.75 1.2.1-test1 (roadmap 167): children's clothes are an outfit given once (no load / Revive re-dressing), Reset Clothes, clothes tokens, 1.2.0 saves moved; 0.3.74 test20: "is now an Imperial Child" spelled right; 0.3.73 test19 (menu 1.1.0): child voices (item 130: a child voice counts as a child for marriage and Lover; refused as NPCBAppearance.ChildVoiceRefusal says), races read "Nord Child"; 0.3.72 test16 (menu 1.1.0): a child Actor gets its race's child head, its own adult face comes back; 0.3.71 test15 (menu 1.1.0): actions wait for a running record, Prepare to uninstall checks; 0.3.70 test9: child Actors get and wear Child's Clothes (race change, Revive, every load; item 114); 0.3.69 test8: worn clothes back on after a child race change and Revive; child -> adult rebuilds the face (item 112); 0.3.68 child Actors (route C, test7); 0.3.68 slow Move to Player fix (followers stop the placement wait); 1.0.1: Deploy / Move to Player allowed in combat (item 103); 0.3.66 Note() through the DLL; 0.3.67 no default outfit (item 75)
    Return core
EndFunction

String Function GetMenuSlotBehaviour(Int index)
    If index < 0 || index >= 20 || !EnsureBehaviourStorage()
        Return ""
    EndIf
    String text = "P" + ProtectionChoice[index]
    Int packed = PersonalityChoice[index]
    If packed >= 10000
        packed -= 10000
        text += "A" + (packed / 1000) + "C" + ((packed / 100) % 10) + "M" + ((packed / 10) % 10) + "S" + (packed % 10)
    EndIf
    Return text
EndFunction

String Function ProtectionWord(Int choice)
    If choice == 2
        Return "protected (only you can kill them)"
    ElseIf choice == 3
        Return "mortal (can die)"
    EndIf
    Return "essential (cannot die)"
EndFunction

String Function AggressionWord(Int value)
    If value <= 0
        Return "Unaggressive"
    ElseIf value == 1
        Return "Aggressive"
    ElseIf value == 2
        Return "Very aggressive"
    EndIf
    Return "Frenzied"
EndFunction

String Function ConfidenceWord(Int value)
    If value <= 0
        Return "Cowardly"
    ElseIf value == 1
        Return "Cautious"
    ElseIf value == 2
        Return "Average"
    ElseIf value == 3
        Return "Brave"
    EndIf
    Return "Foolhardy"
EndFunction

String Function MoralityWord(Int value)
    If value <= 0
        Return "any crime"
    ElseIf value == 1
        Return "violence against enemies only"
    ElseIf value == 2
        Return "property crime only"
    EndIf
    Return "no crime"
EndFunction

String Function AssistanceWord(Int value)
    If value <= 0
        Return "helps nobody"
    ElseIf value == 1
        Return "helps allies"
    EndIf
    Return "helps friends and allies"
EndFunction

Bool Function ApplyPersonality(Int index, Int aggression, Int confidence, Int morality, Int assistance)
    Actor npc = Slots[index]
    If npc == None
        Return False
    EndIf
    npc.SetActorValue("Aggression", aggression as Float)
    npc.SetActorValue("Confidence", confidence as Float)
    npc.SetActorValue("Morality", morality as Float)
    npc.SetActorValue("Assistance", assistance as Float)
    Return (npc.GetBaseActorValue("Aggression") as Int) == aggression && (npc.GetBaseActorValue("Confidence") as Int) == confidence && (npc.GetBaseActorValue("Morality") as Int) == morality && (npc.GetBaseActorValue("Assistance") as Int) == assistance
EndFunction

; 0.7.23 (menu stays open): the DLL already put the personality on the actor while the menu was open;
; when the menu closes it hands the edits here. Records NPCB's choice and applies survival (protection 0 =
; unchanged, 1 essential, 2 protected, 3 mortal). Waits for a running NPCB action instead of refusing.
String Function RecordMenuSlotBehaviour(Int index, Int protection, Int aggression, Int confidence, Int morality, Int assistance, Bool personalitySet)
    If index < 0 || index >= 20 || Slots.Length != 20 || protection < 0 || protection > 3 || aggression < 0 || aggression > 3 || confidence < 0 || confidence > 4 || morality < 0 || morality > 3 || assistance < 0 || assistance > 2
        Return "Invalid slot or behaviour values. Nothing recorded."
    EndIf
    Int waited = 0
    While (Busy || TravelBusy || InitializationInProgress) && waited < 100
        Utility.Wait(0.1)
        waited += 1
    EndWhile
    Actor npc = Slots[index]
    If npc == None || !EnsureBehaviourStorage()
        Return "NPC slot or behaviour storage unavailable. Nothing recorded."
    EndIf
    Busy = True
    Bool personalityOk = True
    If personalitySet
        PersonalityChoice[index] = 10000 + aggression * 1000 + confidence * 100 + morality * 10 + assistance
        personalityOk = ApplyPersonality(index, aggression, confidence, morality, assistance)
    EndIf
    String report = npc.GetDisplayName() + ": personality recorded."
    If protection > 0
        If npc.IsDead()
            Busy = False
            Return npc.GetDisplayName() + " died before the menu closed: survival not changed (use Revive)."
        EndIf
        ProtectionChoice[index] = protection
        Int leftover = 0
        If protection == 2 || protection == 3
            leftover = ClearLeftoverBaseEssential(index)
        EndIf
        Bool protectionOk = ApplyProtection(index)
        report = npc.GetDisplayName() + " is now " + ProtectionWord(protection) + "."
        If !protectionOk
            report += " It could NOT be applied (NPCBBehaviourQuest missing or not running? check the Papyrus log)."
        EndIf
        If leftover == 1
            report += " Its old essential base flag (left by an earlier Actor Builder version) was cleared."
        ElseIf leftover == 2
            report += " Its old essential base flag could NOT be cleared (check the Papyrus log)."
        EndIf
        String others = NPCBAppearance.OtherEssentialSources(npc)
        If protection != 1 && others != ""
            report += " Still kept alive by another source: " + others + "."
        EndIf
    EndIf
    Busy = False
    If !personalityOk
        report += " Personality values differ from the recorded choice (check the Behaviour tab)."
    EndIf
    Debug.Trace("[NPCBuilder Behaviour] slot=" + index + "; protection=" + protection + "; personality=" + personalitySet + " " + aggression + "/" + confidence + "/" + morality + "/" + assistance + "; ok=" + personalityOk)
    Return report
EndFunction

; Menu: bring a dead NPCB NPC back (Actor.Resurrect, same reference), then put NPCB's
; behaviour, class stats and look back on it.
; 0.3.42: the first part of Reset on a dead NPC. Skyrim's Resurrect (like Revive; it empties the inventory), then, when
; the NPC is not loaded nearby (died far away or backstage), a Deploy so Reset can rebuild its face; Reset sends it
; back to its station at the end anyway. Look and behaviour are not restored here: Reset sets them right after.
; Returns "" when Skyrim did not revive the NPC, otherwise the note that starts Reset's report.
String Function ResetReviveFirst(Int index)
    Actor npc = Slots[index]
    npc.Resurrect()
    Int attempts = 0
    While npc.IsDead() && attempts < 50
        Utility.Wait(0.1)
        attempts += 1
    EndWhile
    If npc.IsDead()
        Return ""
    EndIf
    If !npc.IsDisabled() && npc.Is3DLoaded()
        Return "Revived first. "
    EndIf
    String blocker = ManageBlocker(index, True)
    If blocker != ""
        Return "Revived, but could not be brought to you: " + blocker + " "
    EndIf
    DeploySlot(index, True)
    attempts = 0
    While !npc.Is3DLoaded() && attempts < 50
        Utility.Wait(0.1)
        attempts += 1
    EndWhile
    Return "Revived and brought to you first. "
EndFunction

String Function ReviveMenuSlot(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. Nobody revived."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. Nobody revived."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. Nobody revived."
    EndIf
    Actor npc = Slots[index]
    If npc == None
        Return "NPC slot unavailable. Nobody revived."
    EndIf
    If !npc.IsDead()
        Return npc.GetDisplayName() + " is alive. Nothing to revive."
    EndIf
    Busy = True
    ; 0.3.69 (1.0.1-test8, user test7 C3): Resurrect takes the clothes off; note them and put them back on.
    Form[] worn = WornNow(npc)
    npc.Resurrect()
    Int attempts = 0
    While npc.IsDead() && attempts < 50
        Utility.Wait(0.1)
        attempts += 1
    EndWhile
    If npc.IsDead()
        Busy = False
        Return "Skyrim did not revive " + npc.GetDisplayName() + "."
    EndIf
    WearAgain(npc, ChildPieces(npc, worn))
    ; 1.2.1-test1 (roadmap 167): no new Child's Clothes. The outfit the base has (Actor Builder's, a token's, another
    ; mod's) is what the engine gives back; OutfitBackAfterRevive only helps it once if nothing came back.
    String dressed = OutfitBackAfterRevive(npc)
    Bool protectionOk = ApplyProtection(index)
    Bool personalityOk = True
    If EnsureBehaviourStorage() && PersonalityChoice[index] >= 10000
        Int packed = PersonalityChoice[index] - 10000
        personalityOk = ApplyPersonality(index, packed / 1000, (packed / 100) % 10, (packed / 10) % 10, packed % 10)
    EndIf
    Bool statsOk = ApplyClassStats(index)
    Busy = False
    String look = RestoreMenuSlotAppearance(index, True)
    Debug.Trace("[NPCBuilder Behaviour] revive slot=" + index + "; protection=" + protectionOk + "; personality=" + personalityOk + "; stats=" + statsOk + "; look=" + look)
    String report = "Revived " + npc.GetDisplayName() + "."
    If !protectionOk || !personalityOk
        report += " Behaviour settings could NOT all be reapplied (check the Behaviour tab)."
    EndIf
    If !statsOk
        report += " Class stats could NOT be reapplied."
    EndIf
    Return report + dressed
EndFunction

; 0.3.53 (menu 0.7.84, S1): tells the DLL this NPC's saved look assignment whenever the controller changes it; the DLL
; restores Actor Builder's looks after a load from what it knows (no Papyrus round trip per NPC).
; 0.3.72 (1.1.0-test16): for a child the DLL hears "its race's child starter"; the arrays keep its own adult look untouched.
Function ShareLook(Int index)
    If Slots[index] != None
        Race current = Slots[index].GetRace()
        String childKey = ChildStarterPreset(current, Slots[index])
        If childKey != ""
            NPCBAppearance.NoteLookAssignment(Slots[index], childKey, current, AppearanceRestoring[index])
            Return
        EndIf
    EndIf
    NPCBAppearance.NoteLookAssignment(Slots[index], AppearancePresets[index], AppearanceRaces[index], AppearanceRestoring[index])
EndFunction

; 0.3.55 (menu 0.7.92, S2 step 3; plan choices M1 / R1 / W1): a save set up before the Actors got their own
; starting faces keeps every face. Once per save (StartingData 0, pool prepared), when the 20 local legacy looks
; NPCB_Legacy_01..20 (the faces of the plugin before S2, mod "NPCB Local - Legacy Looks") exist: every NPC that has no
; Actor Builder look of its own and still the original race gets its old face as its Actor Builder look, and every NPC
; without a recorded original look gets it as the look Reset gives back (R1). The DLL then re-applies a legacy look only
; while the NPC shows the plugin's NEW face (W1), so another tool's look is left alone. Called by the bridge right before
; the DLL reads the assignments, so it does NOT tell the DLL per NPC (ShareLook would mark the NPC "just given its look"
; and skip this load's restore): the answer that follows carries the table. Returns the number adopted, or -1 nothing to
; do (already S2 / not set up), -2 storage unavailable, -3 legacy looks missing (nothing changed; StartingData stays 0).
Int Function AdoptLegacyLooks()
    If StartingData != 0 || !PoolPrepared || !IsRunning()
        Return -1
    EndIf
    If !EnsureAppearanceStorage() || Slots.Length != 20
        Return -2
    EndIf
    Int i = 0
    While i < 20
        If !NPCBAppearance.HasPreset(LegacyLookKey(i))
            Debug.Trace("[NPCBuilder Appearance] S2: legacy look " + LegacyLookKey(i) + " missing; this save's Actors keep no old face (nothing changed).")
            Return -3
        EndIf
        i += 1
    EndWhile
    Race nord = OriginalRace()
    Int adopted = 0
    Int originals = 0
    i = 0
    While i < 20
        Actor npc = Slots[i]
        String legacyKey = LegacyLookKey(i)
        If npc != None && AppearancePresets[i] == "" && nord != None && npc.GetRace() == nord
            AppearancePresets[i] = legacyKey
            AppearanceRaces[i] = nord
            adopted += 1
        EndIf
        If OriginalPresets[i] == ""
            OriginalPresets[i] = legacyKey
            originals += 1
        EndIf
        i += 1
    EndWhile
    StartingData = 2
    LegacyStartingData = True
    Debug.Trace("[NPCBuilder Appearance] S2: legacy looks adopted: " + adopted + " NPC(s) keep their old face; " + originals + " get it back on Reset.")
    Return adopted
EndFunction

; NPCB_Legacy_01 .. NPCB_Legacy_20 (index 0..19).
String Function LegacyLookKey(Int index)
    If index < 9
        Return "NPCB_Legacy_0" + (index + 1)
    EndIf
    Return "NPCB_Legacy_" + (index + 1)
EndFunction

Bool Function IsLegacyLookKey(String presetKey)
    Int i = 0
    While i < 20
        If presetKey == LegacyLookKey(i)
            Return True
        EndIf
        i += 1
    EndWhile
    Return False
EndFunction

; 0.3.53 (menu 0.7.84, S1): every saved look assignment in one answer, read by the DLL once per load. 42 fields:
; [0] "ready" when Actor Builder is set up in this save, [1] "external" when RaceMenu's external heads mode is on (the DLL
; then restores nothing), [2..21] preset keys, [22..41] the assigned races' form IDs (only the ten menu races). Read only.
; 0.3.55 (S2): a 43rd field: "legacy" when this save's old faces were adopted (LegacyStartingData), "missing" when the
; save was set up before S2 but the legacy looks were missing (StartingData still 0), else "". The DLL takes 42 or 43.
String[] Function GetMenuLookAssignments()
    String[] fields = New String[43]
    Int i = 0
    While i < 43
        fields[i] = ""
        i += 1
    EndWhile
    If IsRunning() && PoolPrepared
        fields[0] = "ready"
    EndIf
    If CharGen.IsExternalEnabled()
        fields[1] = "external"
    EndIf
    If AppearancePresets.Length == 20 && AppearanceRaces.Length == 20
        Race assigned = None
        i = 0
        While i < 20
            assigned = AppearanceRaces[i]
            If AppearancePresets[i] != "" && assigned != None && IsMenuRace(assigned)
                fields[2 + i] = AppearancePresets[i]
                fields[22 + i] = "" + assigned.GetFormID()
            EndIf
            i += 1
        EndWhile
    EndIf
    ; 0.3.72 (1.1.0-test16): an Actor that is a child gets its race's child starter, whatever adult look is stored for it
    ; (that one stays stored). So a child made by an older version gets a child's head at its first load.
    If Slots.Length == 20
        Race nordChild = ScabChildRace("Nord")
        Race imperialChild = ScabChildRace("Imperial")
        Race redguardChild = ScabChildRace("Redguard")
        Race bretonChild = ScabChildRace("Breton")
        Race current = None
        i = 0
        While i < 20
            If Slots[i] != None
                current = Slots[i].GetRace()
                If current != None && (current == nordChild || current == imperialChild || current == redguardChild || current == bretonChild)
                    fields[2 + i] = ChildStarterPreset(current, Slots[i])
                    fields[22 + i] = "" + current.GetFormID()
                EndIf
            EndIf
            i += 1
        EndWhile
    EndIf
    If LegacyStartingData
        fields[42] = "legacy"
    ElseIf StartingData == 0 && PoolPrepared && IsRunning()
        fields[42] = "missing"
    EndIf
    Return fields
EndFunction

; 0.3.57 (menu 0.7.94): KeepMenuSlotLook ("Keep this NPC's current look", 0.3.51 / 0.3.56) was removed: its only
; button left the NPC page in menu 0.7.81, when Actor Builder began keeping another tool's look by itself.

; 0.3.53 (menu 0.7.84): FALLBACK ONLY. The DLL now restores Actor Builder's looks itself after a load (one
; CharGen.LoadCharacter per NPC, from the assignments GetMenuLookAssignments hands it); it calls this only when
; that is unavailable. Also the manual repair through DevBench (NPCBMenuBridge.RestoreAppearanceOnLoad).
; No pool preparation, movement, name changes or cross-character JSON assignments.
String Function RestoreMenuSlotAppearance(Int index, Bool restorePresent = False)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid appearance slot."
    EndIf
    If AppearancePresets.Length != 20 || AppearanceRaces.Length != 20 || AppearanceRestoring.Length != 20
        Return "No NPCB appearance snapshots in this save."
    EndIf
    String presetKey = AppearancePresets[index]
    Race desired = AppearanceRaces[index]
    ; 0.3.72: a child gets its race's child starter (Revive, and the fallback after a load), never its stored adult look.
    String childKey = ""
    If Slots[index] != None
        childKey = ChildStarterPreset(Slots[index].GetRace(), Slots[index])
    EndIf
    If childKey != ""
        presetKey = childKey
        desired = Slots[index].GetRace()
    EndIf
    If presetKey == "" || desired == None
        Return "No appearance assignment for slot."
    EndIf
    If !IsRunning() || !PoolPrepared || Busy || MenuOpen || TravelBusy || InitializationInProgress || AppearanceRestoring[index]
        Return "Appearance restoration declined while busy."
    EndIf
    Actor npc = Slots[index]
    If npc == None || npc.IsDead() || npc.IsDisabled() || !npc.Is3DLoaded()
        Return "Appearance restoration deferred until actor loads."
    EndIf
    If npc.GetRace() != desired || (childKey == "" && !IsMenuRace(desired))
        Return "Race differs from assignment. External changes respected."
    EndIf
    ; 0.3.52 (menu 0.7.81, user 2026-11-23): another tool changed this look after Actor Builder's (the DLL compared it when
    ; the game saved): leave it alone. Actor Builder's next race change, Load NPC or Reset hands the look back.
    If childKey == "" && NPCBAppearance.LookKeptByOtherTool(npc)
        Return "Look changed by another tool after Actor Builder's. Actor Builder keeps that look."
    EndIf
    ; A head existing does not prove the assigned appearance survived loading.
    ; Native lifecycle requests one assigned restoration per save generation.
    ; Subsequent cell-load checks still leave healthy heads alone.
    ; 0.3.55 (S2, W1): an old face adopted from before S2 is put back only while the NPC shows the plugin's new face (or
    ; no face); any other face is another tool's look (NPA, RaceMenu...) and stays. Same rule as the DLL's.
    If restorePresent && IsLegacyLookKey(presetKey) && NPCBAppearance.HasFace(npc) && !NPCBAppearance.ShowsPluginFace(npc)
        Return "Not Actor Builder's new starting face: another tool's look is kept."
    EndIf
    If NPCBAppearance.HasFace(npc) && !restorePresent
        Return "Face already present. No appearance overwritten."
    EndIf
    If !NPCBAppearance.HasPreset(presetKey) || CharGen.IsExternalEnabled()
        Debug.Trace("[NPCBuilder Appearance] Missing preset or unsupported external mode slot=" + index)
        Return "Restoration snapshot unavailable. No actor reset."
    EndIf
    AppearanceRestoring[index] = True
    If !IsBeastRace(desired)
        NPCBAppearance.RestoreSkinTone(npc, presetKey)
    EndIf
    String loadKey = NPCBAppearance.RaceLookKey(presetKey, npc) ; 0.3.59 (fix B)
    Bool applied = CharGen.LoadCharacter(npc, desired, loadKey)
    Utility.Wait(0.1)
    If applied
        applied = CharGen.LoadCharacter(npc, desired, loadKey)
    EndIf
    Utility.Wait(0.1)
    AppearanceRestoring[index] = False
    Bool facePresent = NPCBAppearance.HasFace(npc)
    Debug.Trace("[NPCBuilder Appearance] Restored slot=" + index + "; applied=" + applied + "; facePresent=" + facePresent)
    If !applied || !facePresent
        Return "Appearance restoration failed. Snapshot retained; no reset."
    EndIf
    NPCBAppearance.MarkOwnLook(npc) ; 0.3.52
    NPCBAppearance.ApplyRaceEyes(npc) ; 0.3.58: a vampire race's own eyes, as the DLL's load restore does
    Return "Appearance restoration applied."
EndFunction

Function GrantAccessPower()
    MaintainBackstageFastTravel()
    Spell access = Game.GetFormFromFile(0x1300, "NPCBuilder.esp") as Spell
    Actor playerRef = Game.GetPlayer()
    If access != None && playerRef != None
        If !playerRef.HasSpell(access)
            playerRef.AddSpell(access, False)
            Note("Actor Builder: Backstage Access added to Powers.")
        EndIf
    EndIf
EndFunction

Function MaintainBackstageFastTravel()
    Actor playerRef = Game.GetPlayer()
    If playerRef == None
        Return
    EndIf
    Cell backstage = None
    If Game.IsPluginInstalled("NPCBBackstagecell.esp")
        backstage = Game.GetFormFromFile(0xD62, "NPCBBackstagecell.esp") as Cell
    EndIf
    If backstage != None && playerRef.GetParentCell() == backstage
        If !FastTravelVisitTracked
            FastTravelWasEnabled = Game.IsFastTravelControlsEnabled()
            FastTravelVisitTracked = True
        EndIf
        Game.EnableFastTravel(False)
    ElseIf FastTravelVisitTracked && !TravelBusy
        ; Restore only a setting NPCB originally found enabled. Do not enable a
        ; control already disabled by LoreRim before the visit.
        If FastTravelWasEnabled
            Game.EnableFastTravel(True)
        EndIf
        FastTravelVisitTracked = False
        FastTravelWasEnabled = False
    EndIf
    ; Watch only a tracked visit, including alternate exits. The access power arms visits
    ; entered through coc; a bare coc entry without either is not covered.
    If FastTravelVisitTracked
        RegisterForSingleUpdate(1.0)
    EndIf
EndFunction

Event OnUpdate()
    MaintainBackstageFastTravel()
EndEvent

; 0.3.54 (menu 0.7.91, follower front door step 2): SeverActions' chat recruits and dismissals reach Actor Builder's
; follower router. SeverActions sends SeverActions_FollowerCalledByPlayer (strArg "recruit" / "dismiss" / "wait" /
; "follow", form = the actor) with ModEvent, which reaches only Papyrus scripts, never a DLL; the DLL asks for this
; registration on every load and new game (when SeverActions is installed). The DLL decides what, if anything, to do.
Bool Function ListenToFollowerChat()
    RegisterForModEvent("SeverActions_FollowerCalledByPlayer", "OnNPCBFollowerChat")
    Return True
EndFunction

Event OnNPCBFollowerChat(String asEventName, String asVerb, Float afNumArg, Form akSender)
    NPCBMenuBridge.FollowerChatEvent(akSender, asVerb)
EndEvent

Function ToggleBackstageAccess()
    If TravelBusy || Busy || MenuOpen
        Note("Actor Builder: finish the current operation first.")
        Return
    EndIf
    If !IsRunning()
        Note("Actor Builder: start NPCBPoolQuest before using access.")
        Return
    EndIf
    Actor playerRef = Game.GetPlayer()
    If playerRef == None
        Return
    EndIf
    If playerRef.IsDead() || playerRef.IsInCombat() || playerRef.IsOnMount() || playerRef.IsSwimming() || playerRef.IsInDialogueWithPlayer() || playerRef.GetCurrentScene() != None || !Game.IsMovementControlsEnabled() || !Game.IsFightingControlsEnabled()
        Note("Actor Builder: access unavailable during combat, scenes, mounting, swimming or restricted controls.")
        Return
    EndIf
    If !Game.IsPluginInstalled("NPCBBackstagecell.esp")
        Debug.MessageBox("Actor Builder: backstage room plugin is not installed. No travel performed.")
        Return
    EndIf
    Cell backstage = Game.GetFormFromFile(0xD62, "NPCBBackstagecell.esp") as Cell
    ObjectReference arrival = Game.GetFormFromFile(0x12D7, "NPCBBackstagecell.esp") as ObjectReference
    If backstage == None || arrival == None || arrival.GetParentCell() != backstage
        Debug.MessageBox("Actor Builder: backstage arrival is unavailable. No travel performed.")
        Return
    EndIf
    TravelBusy = True
    If playerRef.GetParentCell() == backstage
        If !ReturnPointValid || ReturnMarker == None
            ; 0.3.31 (full LoreRim 2026-11-08): a death respawn, coc or another mod can put the player here without
            ; the power. Go to the last departure point (kept after use), else to Whiterun Stables' map marker.
            ReturnWithoutDeparture(playerRef, backstage)
        ElseIf ReturnMarker.GetParentCell() == backstage
            Debug.MessageBox("Actor Builder diagnostic: return marker reports backstage as its parent. No travel performed. Marker=" + ReturnMarker)
        ElseIf ReturnMarker.GetParentCell() == None && ReturnMarker.GetWorldSpace() == None && DepartureCell == None && DepartureWorld == None
            Debug.MessageBox("Actor Builder diagnostic: return marker has no parent/worldspace and no saved departure context. No travel performed. Marker=" + ReturnMarker + ". Use a pre-trip test save; do not reset the quest.")
        Else
            playerRef.MoveTo(ReturnMarker, 0.0, 0.0, 0.0, True)
            playerRef.SetAngle(0.0, 0.0, ReturnHeading)
            If playerRef.GetParentCell() != backstage && playerRef.GetDistance(ReturnMarker) < 128.0
                ReturnPointValid = False
                Note("Actor Builder: returned to departure point.")
            Else
                Debug.MessageBox("Actor Builder: return position could not be verified. Departure point retained. Player cell=" + playerRef.GetParentCell() + "; marker cell=" + ReturnMarker.GetParentCell() + "; saved cell=" + DepartureCell)
            EndIf
        EndIf
    Else
        If ReturnMarker == None
            Form markerBase = Game.GetForm(0x34)
            If markerBase != None
                ReturnMarker = playerRef.PlaceAtMe(markerBase, 1, True, False)
            EndIf
        EndIf
        If ReturnMarker == None
            Debug.MessageBox("Actor Builder: return marker could not be created. No travel performed.")
        Else
            ; Save valid departure BEFORE the latent player move. Never do this inside backstage.
            ReturnMarker.MoveTo(playerRef, 0.0, 0.0, 0.0, True)
            ReturnHeading = playerRef.GetAngleZ()
            DepartureCell = playerRef.GetParentCell()
            DepartureWorld = playerRef.GetWorldSpace()
            ReturnPointValid = ReturnMarker.GetParentCell() == playerRef.GetParentCell() && ReturnMarker.GetDistance(playerRef) < 128.0
            If ReturnPointValid
                playerRef.MoveTo(arrival, 0.0, 0.0, 0.0, True)
                If playerRef.GetParentCell() == backstage
                    MaintainBackstageFastTravel()
                    Note("Actor Builder: use Backstage Access again to return.")
                Else
                    Debug.MessageBox("Actor Builder: backstage entry could not be verified. Departure marker retained.")
                EndIf
            Else
                Debug.MessageBox("Actor Builder: departure marker could not be verified. No travel performed.")
            EndIf
        EndIf
    EndIf
    TravelBusy = False
    MaintainBackstageFastTravel()
EndFunction

; The player is backstage but did not arrive through Backstage Access. Never guesses a place inside the backstage.
Function ReturnWithoutDeparture(Actor playerRef, Cell backstage)
    ObjectReference destination = None
    String how = ""
    If ReturnMarker != None && ReturnMarker.GetParentCell() != backstage && (ReturnMarker.GetParentCell() != None || ReturnMarker.GetWorldSpace() != None)
        destination = ReturnMarker
        how = "returned to your last departure point"
    Else
        destination = Game.GetFormFromFile(0x72879, "Skyrim.esm") as ObjectReference
        how = "no departure point was ever saved, so you were sent to Whiterun Stables"
    EndIf
    If destination == None
        Debug.MessageBox("Actor Builder: you did not arrive through Backstage Access and no safe destination is available. No travel performed.")
        Return
    EndIf
    playerRef.MoveTo(destination, 0.0, 0.0, 0.0, True)
    If playerRef.GetParentCell() != backstage
        ReturnPointValid = False
        Note("Actor Builder: you did not arrive through Backstage Access; " + how + ".")
    Else
        Debug.MessageBox("Actor Builder: leaving the backstage could not be verified. Try Backstage Access again.")
    EndIf
EndFunction

Function SpawnNext()
    ; Compatibility entry point: prepared actors are selected, not reallocated.
    ShowRoster()
EndFunction

Function ShowStatus()
    Debug.MessageBox("Actor Builder: " + NextSlot + "/20 persistent slots reserved. Prepared=" + PoolPrepared + ". Use Actor Builder in SKSE Menu Framework for the roster. Deploy Nearby releases an actor from backstage; Recall returns it to its numbered station. No recycling.")
EndFunction

Int Function GetAllocatedCount()
    Return NextSlot
EndFunction

Bool Function EnsureLifecycle()
    ; Validate each input separately so runtime failures identify the actual field.
    If Slots.Length != 20
        Debug.MessageBox("Actor Builder diagnostic: Slots length=" + Slots.Length + "; allocated=" + NextSlot + ". Expected 20. No actors changed.")
        Return False
    EndIf
    If NextSlot < 0 || NextSlot > 20
        Debug.MessageBox("Actor Builder diagnostic: invalid allocation count=" + NextSlot + ". No actors changed.")
        Return False
    EndIf
    If SlotStates.Length == 0 && PreviousAI.Length == 0
        ; Initialize together only for a legacy/uninitialized lifecycle state.
        SlotStates = New Int[20]
        PreviousAI = New Bool[20]
    EndIf
    If SlotStates.Length != 20 || PreviousAI.Length != 20
        Debug.MessageBox("Actor Builder diagnostic: lifecycle lengths=" + SlotStates.Length + ", " + PreviousAI.Length + ". Expected 20, 20. Existing state was not reset.")
        Return False
    EndIf
    If StationMoveLocks.Length == 0
        StationMoveLocks = New Bool[20]
    EndIf
    If StationMoveLocks.Length != 20
        Debug.MessageBox("Actor Builder diagnostic: invalid station lock array. Existing state was not reset.")
        Return False
    EndIf
    If AddedBackstageFaction.Length == 0
        AddedBackstageFaction = New Bool[20]
    EndIf
    If AddedBackstageFaction.Length != 20
        Debug.MessageBox("Actor Builder: invalid backstage membership tracking. No action taken.")
        Return False
    EndIf
    Return True
EndFunction

ObjectReference Function GetStation(Int index)
    If index < 0 || index >= 20 || !Game.IsPluginInstalled("NPCBBackstagecell.esp")
        Return None
    EndIf
    ; Explicit verified mapping, not an assumption about CK allocation order.
    Int[] ids = New Int[20]
    ids[0] = 0x2314
    ids[1] = 0x2315
    ids[2] = 0x2316
    ids[3] = 0x2317
    ids[4] = 0x287A
    ids[5] = 0x287B
    ids[6] = 0x287C
    ids[7] = 0x287D
    ids[8] = 0x287E
    ids[9] = 0x287F
    ids[10] = 0x2880
    ids[11] = 0x2881
    ids[12] = 0x2882
    ids[13] = 0x2883
    ; 0.3.19: west-wall markers were placed out of sequence in the CK (checked
    ; against their positions in NPCBBackstageCell.esp and by the user in game).
    ; Map slots 15-20 to the markers standing at their places; marker editor IDs
    ; keep their old numbers. No plugin change.
    ids[14] = 0x2887
    ids[15] = 0x2886
    ids[16] = 0x2884
    ids[17] = 0x2885
    ids[18] = 0x2889
    ids[19] = 0x2888
    Return Game.GetFormFromFile(ids[index], "NPCBBackstagecell.esp") as ObjectReference
EndFunction

Bool Function PrepareBackstagePool()
    Debug.Trace("[NPCBuilder] Prepare requested running=" + IsRunning() + "; next=" + NextSlot + "; pending=" + PendingPreparation + "; prepared=" + PoolPrepared)
    If !IsRunning()
        Return False
    EndIf
    If Busy || MenuOpen || TravelBusy || !EnsureLifecycle()
        Return False
    EndIf
    Cell room = Game.GetFormFromFile(0xD62, "NPCBBackstagecell.esp") as Cell
    If room == None || GetBackstageFaction() == None
        Note("Actor Builder: matching backstage room/faction required to prepare pool.")
        Return False
    EndIf
    ; Preflight every station and reference before mutating any actor.
    Int i = 0
    While i < 20
        ObjectReference marker = GetStation(i)
        If marker == None || marker.GetParentCell() != room || Slots[i] == None || Slots[i] == Game.GetPlayer()
            Debug.MessageBox("Actor Builder: invalid station/actor for slot " + (i + 1) + ". Pool preparation stopped; no quest reset needed.")
            Return False
        EndIf
        i += 1
    EndWhile
    If PendingPreparation < -1 || PendingPreparation >= NextSlot
        Debug.MessageBox("Actor Builder: invalid pending preparation index. Existing actors retained.")
        Return False
    EndIf
    Busy = True
    ; Repair exclusion for stored/retired slots only. Never recall deployed actors.
    i = 0
    While i < NextSlot
        If SlotStates[i] != 0
            If !MarkBackstage(i)
                Busy = False
                Return False
            EndIf
        EndIf
        i += 1
    EndWhile
    While NextSlot < 20 || PendingPreparation >= 0
        If PendingPreparation < 0
            i = NextSlot
            If Slots[i].IsDead() || !Slots[i].IsDisabled()
                Debug.Trace("[NPCBuilder] Unreserved actor refused index=" + i + "; actor=" + Slots[i] + "; dead=" + Slots[i].IsDead() + "; disabled=" + Slots[i].IsDisabled() + "; faction=" + Slots[i].IsInFaction(GetBackstageFaction()) + "; cell=" + Slots[i].GetParentCell())
                Debug.MessageBox("Actor Builder: unused slot " + (i + 1) + " cannot be prepared. Dead=" + Slots[i].IsDead() + "; disabled=" + Slots[i].IsDisabled() + ". No automatic takeover; existing actor preserved. Player travel remains available independently.")
                Busy = False
                Return False
            EndIf
            ; Reserve before latent calls; resume this same reference on retry.
            PreviousAI[i] = Slots[i].IsAIEnabled()
            PendingPreparation = i
            SlotStates[i] = 1
            NextSlot += 1
        EndIf
        i = PendingPreparation
        Actor npc = Slots[i]
        If npc.IsDead() || !MarkBackstage(i)
            Busy = False
            Return False
        EndIf
        ; Exclusion is verified before any enable; move while disabled first.
        npc.Disable(False)
        npc.EnableAI(True)
        npc.MoveTo(GetStation(i), 0.0, 0.0, 0.0, True)
        npc.SetDontMove(True)
        StationMoveLocks[i] = True
        If npc.GetParentCell() != room || npc.GetDistance(GetStation(i)) > 96.0
            Debug.MessageBox("Actor Builder: preparation placement failed for slot " + (i + 1) + ". Slot retained disabled/excluded. Check the log and menu status. Do not reset quest.")
            Busy = False
            Return False
        EndIf
        npc.Enable(False)
        PendingPreparation = -1
    EndWhile
    If !PoolPrepared
        Note("Actor Builder: twenty slots prepared; existing deployed actors left in place.")
    EndIf
    PoolPrepared = True
    Busy = False
    Return True
EndFunction

Faction Function GetBackstageFaction()
    Return Game.GetFormFromFile(0x1200, "NPCBuilder.esp") as Faction
EndFunction

Bool Function MarkBackstage(Int index)
    Faction backstage = GetBackstageFaction()
    If backstage == None
        Debug.MessageBox("Actor Builder: backstage faction missing. Install matching 0.2.3 plugin and script. No actor moved.")
        Return False
    EndIf
    Actor npc = Slots[index]
    If !npc.IsInFaction(backstage)
        ; Record ownership BEFORE changing membership, including when repairing removal.
        AddedBackstageFaction[index] = True
        npc.AddToFaction(backstage)
    EndIf
    If !npc.IsInFaction(backstage)
        Debug.MessageBox("Actor Builder: could not verify backstage membership. No actor moved.")
        Return False
    EndIf
    Return True
EndFunction

Bool Function ReleaseBackstage(Int index)
    Faction backstage = GetBackstageFaction()
    If backstage == None
        Debug.MessageBox("Actor Builder: backstage faction missing. Deployment refused.")
        Return False
    EndIf
    If AddedBackstageFaction[index]
        If Slots[index].IsInFaction(backstage)
            Slots[index].RemoveFromFaction(backstage)
        EndIf
        If Slots[index].IsInFaction(backstage)
            Debug.MessageBox("Actor Builder: backstage membership removal failed. Deployment remains incomplete.")
            Return False
        EndIf
        AddedBackstageFaction[index] = False
    EndIf
    ; Never report release success with exclusion still present. Do not take
    ; ownership of membership that NPCB did not record adding.
    If Slots[index].IsInFaction(backstage)
        Debug.MessageBox("Actor Builder: unowned backstage membership remains. Deployment cannot be committed. No unrelated factions were changed.")
        Return False
    EndIf
    Return True
EndFunction

String Function StateLabel(Int index)
    If SlotStates[index] == 1
        Return "Backstage"
    ElseIf SlotStates[index] == 2
        Return "Retired"
    EndIf
    Return "Deployed"
EndFunction

; 0.3.60 (menu 0.7.107, user 2026-12-01, a test save): an Actor can end up out in the world without a Deploy, e.g.
; SkyrimNet's chat "accompany" package walked her out of the backstage room and another mod teleported her. Actor Builder
; still counted her Backstage, so she had no follower factions and no Actor Builder lines (talking opened no dialogue).
; The DLL's follower check asks StrayState for NPCs it sees outside both Actor Builder cells, reads again about 4 s
; later, then calls AdoptStraySlot: she is counted deployed and gets what Deploy gives (backstage exclusion off, station
; lock off, AI as before storage, follower / marriage factions). No message boxes here: the check runs by itself.
Cell Function BackstageRoomCell()
    Return Game.GetFormFromFile(0xD62, "NPCBBackstagecell.esp") as Cell
EndFunction

Cell Function HoldingCell()
    Return Game.GetFormFromFile(0x1000, "NPCBuilder.esp") as Cell
EndFunction

; "" when the slot is in order (deployed, in an Actor Builder cell, disabled, dead, unloaded, or Actor Builder busy);
; otherwise the state Actor Builder wrongly counts ("Backstage" / "Retired").
String Function StrayState(Int index)
    If index < 0 || index >= NextSlot || Busy || TravelBusy || InitializationInProgress || PendingPreparation >= 0
        Return ""
    EndIf
    If Slots.Length != 20 || SlotStates.Length != 20 || PreviousAI.Length != 20 || StationMoveLocks.Length != 20 || AddedBackstageFaction.Length != 20
        Return ""
    EndIf
    If SlotStates[index] != 1 && SlotStates[index] != 2
        Return ""
    EndIf
    Actor npc = Slots[index]
    If npc == None || npc.IsDisabled() || npc.IsDead()
        Return ""
    EndIf
    Cell here = npc.GetParentCell()
    If here == None || here == BackstageRoomCell() || here == HoldingCell()
        Return ""
    EndIf
    Return StateLabel(index)
EndFunction

String Function AdoptStraySlot(Int index)
    String was = StrayState(index)
    If was == ""
        Return ""
    EndIf
    Actor npc = Slots[index]
    Faction backstage = GetBackstageFaction()
    If backstage != None && npc.IsInFaction(backstage)
        ; Only a membership Actor Builder added is removed (as in ReleaseBackstage).
        If !AddedBackstageFaction[index]
            Return "left alone: counted " + was + " and in the backstage faction, which Actor Builder did not add"
        EndIf
        npc.RemoveFromFaction(backstage)
        If npc.IsInFaction(backstage)
            Return "left alone: the backstage faction could not be removed"
        EndIf
        AddedBackstageFaction[index] = False
    EndIf
    Busy = True
    If StationMoveLocks[index]
        npc.SetDontMove(False)
        StationMoveLocks[index] = False
    EndIf
    npc.EnableAI(PreviousAI[index])
    SlotStates[index] = 0
    ApplySocialFactions(index)
    npc.EvaluatePackage()
    Busy = False
    Debug.Trace("[NPCBuilder] Stray slot " + (index + 1) + " out in the world while counted " + was + ": now deployed (0.3.60)")
    Return "now counted deployed (was " + was + ")"
EndFunction

Function ShowRoster()
    GrantAccessPower()
    If Busy || MenuOpen || TravelBusy
        Return
    EndIf
    If !PrepareBackstagePool()
        Return
    EndIf
    If !EnsureLifecycle()
        Debug.MessageBox("Actor Builder: invalid lifecycle state. Stop testing.")
        Return
    EndIf
    If NextSlot == 0
        ShowStatus()
        Return
    EndIf
    MenuOpen = True
    Int page = 0
    Bool done = False
    While !done
        Int pages = (NextSlot + 4) / 5
        Int visible = NextSlot - page * 5
        If visible > 5
            visible = 5
        EndIf
        Message roster = Game.GetFormFromFile(0x1100 + page * 5 + visible - 1, "NPCBuilder.esp") as Message
        If roster == None
            Debug.MessageBox("Actor Builder: roster records missing. Install the matching 0.2 plugin and script.")
            done = True
        Else
            Int choice = roster.Show(NextSlot)
            If choice >= 0 && choice < visible
                Int index = page * 5 + choice
                If index >= NextSlot
                    Debug.MessageBox("That slot has not been prepared. Check Actor Builder menu status; do not reset the quest.")
                Else
                    ShowActorActions(index)
                EndIf
            ElseIf choice == visible
                page = (page + 1) % pages
            ElseIf choice == visible + 1
                page = (page + pages - 1) % pages
            ElseIf choice == visible + 2
                ShowStatus()
            Else
                done = True
            EndIf
        EndIf
    EndWhile
    MenuOpen = False
EndFunction

Function ShowActorActions(Int index)
    Actor npc = Slots[index]
    If npc == None
        Debug.MessageBox("Actor Builder: missing actor reference. Stop testing.")
        Return
    EndIf
    Debug.MessageBox("Slot " + (index + 1) + ": " + npc.GetDisplayName() + "\nState: " + StateLabel(index) + "\nEnd all SkyrimNet/follower interactions before moving this actor. NPCB cannot detect all external activity.")
    Message actions = Game.GetFormFromFile(0x1120, "NPCBuilder.esp") as Message
    Message confirm = Game.GetFormFromFile(0x1121, "NPCBuilder.esp") as Message
    If actions == None || confirm == None
        Debug.MessageBox("Actor Builder: action records missing.")
        Return
    EndIf
    Int choice = actions.Show(index + 1)
    If choice == 0
        MoveBackstage(index, False)
    ElseIf choice == 1
        DeploySlot(index)
    ElseIf choice == 2
        ; Cancel is first/default. No reset, deletion, or slot release.
        If confirm.Show(index + 1) == 1
            MoveBackstage(index, True)
        EndIf
    EndIf
EndFunction

; 0.3.22: "" when the slot may be moved, otherwise the exact reason (one check
; per message, so the player knows what to fix). allowFollower: Move to Player
; may fetch a follower (user: a follower left behind must be fetchable).
String Function ManageBlocker(Int index, Bool allowFollower = False)
    If Busy || !EnsureLifecycle() || index < 0 || index >= NextSlot
        Return "Actor Builder is busy or the slot is not prepared."
    EndIf
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    If npc == None || npc == playerRef || npc.IsDead() || playerRef == None || playerRef.IsDead()
        Return "The NPC or the player is unavailable or dead."
    EndIf
    String who = npc.GetDisplayName()
    ; 1.0.1 (item 103, user 2026-12-08): Deploy / Move to Player (allowFollower) works in combat, so an Actor can be
    ; brought in to help. Recall and the other moves still wait until the fight is over.
    If playerRef.IsInCombat() && !allowFollower
        Return "You are in combat."
    ElseIf npc.IsInCombat() && !allowFollower
        Return who + " is in combat."
    ElseIf npc.IsInDialogueWithPlayer()
        Return who + " is talking to you."
    ElseIf npc.GetCurrentScene() != None
        Return who + " is busy in a scene; try again in a moment."
    ElseIf npc.IsOnMount()
        Return who + " is riding a horse."
    ElseIf npc.IsCommandedActor()
        Return who + " is a commanded actor."
    ElseIf npc.IsPlayerTeammate() && !allowFollower
        Return who + " is your follower: dismiss them first (Move to Player still works)."
    EndIf
    Return ""
EndFunction

Bool Function CanManage(Int index, Bool allowFollower = False)
    String reason = ManageBlocker(index, allowFollower)
    If reason != ""
        Debug.MessageBox("Actor Builder: " + reason + " No external state was cleared.")
        Return False
    EndIf
    Return True
EndFunction

; 0.3.41 (Deploy/Recall speed): checked = the caller already ran ManageBlocker (each check is ~12 frame-waiting calls).
Function MoveBackstage(Int index, Bool retire, Bool checked = False)
    If !checked && !CanManage(index)
        Return
    EndIf
    Float startedAt = Utility.GetCurrentRealTime()
    Actor npc = Slots[index]
    ObjectReference station = None
    Bool useStation = !retire && Game.IsPluginInstalled("NPCBBackstagecell.esp")
    If useStation
        station = GetStation(index)
        If station == None || station.GetParentCell() == None
            Debug.MessageBox("Actor Builder: assigned station missing. No change made. Check the matching room plugin.")
            Return
        EndIf
    EndIf
    Cell holding = Game.GetFormFromFile(0x1000, "NPCBuilder.esp") as Cell
    If holding == None
        Debug.MessageBox("Actor Builder: holding cell missing. No change made.")
        Return
    EndIf
    If useStation
        If SlotStates[index] == 0 && !npc.IsAIEnabled()
            Debug.MessageBox("Actor Builder: actor AI was already disabled. Station test refused; no change made.")
            Return
        ElseIf SlotStates[index] != 0 && !PreviousAI[index]
            Debug.MessageBox("Actor Builder: saved pre-storage AI state is disabled. Use Deploy Nearby to restore it; station test refused.")
            Return
        EndIf
    EndIf
    Busy = True
    If !MarkBackstage(index)
        Busy = False
        Return
    EndIf
    If SlotStates[index] == 0
        PreviousAI[index] = npc.IsAIEnabled()
    EndIf
    If StationMoveLocks[index]
        npc.SetDontMove(False)
        StationMoveLocks[index] = False
    EndIf
    If useStation
        ; Repair the previous experiment's paused AI before moving a loaded actor.
        ; Keep normal animation/interaction; use only the narrower movement lock.
        npc.EnableAI(True)
        npc.Enable(False)
        npc.MoveTo(station, 0.0, 0.0, 0.0, True)
        npc.SetAlpha(1.0, False) ; 0.3.43: never leave an NPC invisible after an interrupted Deploy
        npc.SetDontMove(True)
        StationMoveLocks[index] = True
        If npc.GetParentCell() != station.GetParentCell() || npc.GetDistance(station) > 96.0
            Debug.MessageBox("Actor Builder: station position could not be verified. Slot stays reserved; Deploy Nearby can recover it.")
        EndIf
    Else
        npc.EnableAI(False)
        npc.Disable(False)
        npc.MoveToMyEditorLocation()
        If npc.GetParentCell() != holding
            Debug.MessageBox("Actor Builder: holding move could not be verified. Actor remains reserved and disabled. Use Deploy Nearby to recover.")
        EndIf
    EndIf
    If retire
        SlotStates[index] = 2
    Else
        SlotStates[index] = 1
    EndIf
    ; 0.3.21: nobody can recruit or marry a locked backstage NPC.
    ApplySocialFactions(index)
    Busy = False
    Debug.Trace("[NPCBuilder] Recall/retire slot=" + (index + 1) + " took " + (Utility.GetCurrentRealTime() - startedAt) + " s (0.3.41 timing)")
    Note("Actor Builder slot " + (index + 1) + ": " + StateLabel(index))
    If useStation
        Note("Station " + (index + 1) + ": movement locked, backstage faction set.")
    EndIf
EndFunction

; Transfer is independent of proximity. Adjacent exterior cells in the same
; destination worldspace are valid; unrelated interiors/worldspaces are not.
Bool Function IsDeploymentDestination(Actor npc, Cell targetCell, WorldSpace targetWorld)
    If npc == None || targetCell == None
        Return False
    EndIf
    If npc.IsDisabled() || npc.IsDead()
        Return False
    EndIf
    Cell actorCell = npc.GetParentCell()
    If actorCell == None
        Return False
    EndIf
    If actorCell == targetCell
        Return True
    EndIf
    If targetCell.IsInterior() || actorCell.IsInterior()
        Return False
    EndIf
    Return targetWorld != None && npc.GetWorldSpace() == targetWorld
EndFunction

Bool Function CanCorrectDeployment(Actor npc, Actor playerRef, Cell targetCell, WorldSpace targetWorld)
    If !IsDeploymentDestination(npc, targetCell, targetWorld) || !IsDeploymentDestination(playerRef, targetCell, targetWorld)
        Return False
    EndIf
    If !npc.Is3DLoaded() || !playerRef.Is3DLoaded()
        Return False
    EndIf
    If npc.IsInCombat() || npc.IsInDialogueWithPlayer() || npc.GetCurrentScene() != None || npc.IsOnMount() || npc.IsCommandedActor() || npc.IsPlayerTeammate()
        Return False
    EndIf
    Return !playerRef.IsInCombat() && !playerRef.IsOnMount() && playerRef.GetCurrentScene() == None
EndFunction

; 0.3.68: loaded, and in a state CanCorrectDeployment refuses for longer than the 3 s placement check (a follower, a
; commanded or mounted Actor, a fight): no correction will come, so Deploy stops waiting for one.
Bool Function CorrectionNeverComes(Actor npc, Actor playerRef)
    If !npc.Is3DLoaded() || !playerRef.Is3DLoaded()
        Return False
    EndIf
    Return npc.IsPlayerTeammate() || npc.IsCommandedActor() || npc.IsOnMount() || playerRef.IsOnMount() || npc.IsInCombat() || playerRef.IsInCombat()
EndFunction

Function TraceDeployment(Int index, String phase, Actor playerRef)
    Actor npc = Slots[index]
    Debug.Trace("[NPCBuilder] Deploy " + phase + "; slot=" + (index + 1) + "; ref=" + npc + "; state=" + SlotStates[index] + "; faction=" + npc.IsInFaction(GetBackstageFaction()) + "; owned=" + AddedBackstageFaction[index] + "; lock=" + StationMoveLocks[index])
    Debug.Trace("[NPCBuilder] Deploy actor cell=" + npc.GetParentCell() + "; world=" + npc.GetWorldSpace() + "; xyz=" + npc.GetPositionX() + "," + npc.GetPositionY() + "," + npc.GetPositionZ() + "; loaded=" + npc.Is3DLoaded() + "; ai=" + npc.IsAIEnabled() + "; disabled=" + npc.IsDisabled() + "; dead=" + npc.IsDead())
    Debug.Trace("[NPCBuilder] Deploy player cell=" + playerRef.GetParentCell() + "; world=" + playerRef.GetWorldSpace() + "; xyz=" + playerRef.GetPositionX() + "," + playerRef.GetPositionY() + "," + playerRef.GetPositionZ() + "; loaded=" + playerRef.Is3DLoaded())
EndFunction

; 0.3.41 (Deploy/Recall speed, user 2026-11-12): checked = the caller already ran ManageBlocker. The 0.3.5/0.3.6
; placement-experiment traces (cell, position, AI ... about 25 frame-waiting calls each, written 5-6 times per Deploy)
; are gone; failures still trace, and one timing line sums up every Deploy.
Function DeploySlot(Int index, Bool checked = False)
    If !checked && !CanManage(index, True)
        Return
    EndIf
    Float startedAt = Utility.GetCurrentRealTime()
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    Cell targetCell = playerRef.GetParentCell()
    WorldSpace targetWorld = playerRef.GetWorldSpace()
    If targetCell == None
        Debug.MessageBox("Actor Builder: player destination unavailable. No actor moved.")
        Return
    EndIf
    Busy = True
    If GetBackstageFaction() == None
        Debug.MessageBox("Actor Builder: backstage faction missing. Deployment refused.")
        Busy = False
        Return
    EndIf
    ; 0.3.5: transfer/faction commitment is separate from close positioning.
    ; Only a failed transfer restores the old backstage lock. Once transferred,
    ; distance alone must never leave an actor excluded or station-locked.
    Bool hadStationLock = StationMoveLocks[index]
    ; 0.3.6 experiment: release NPCB's station lock before MoveTo, matching
    ; the unlocked teleport path observed in Swiftly Order Squad's source.
    ; Keep AI restoration, arrival/faction checks and correction unchanged.
    npc.SetDontMove(False)
    StationMoveLocks[index] = False
    ; Restore the same saved AI state as 0.3.5; change lock timing only.
    If SlotStates[index] != 0
        npc.EnableAI(PreviousAI[index])
    EndIf
    ; 0.3.43/0.3.44 (user 2026-11-14: "they land next to me, then teleport onto me"):
    ; The NPC is invisible while it moves and fades in once it stands next to the player.
    ; Two MoveTo calls straight after each other: the first brings the NPC into the player's cell but lands 180-1060
    ; units away; the second, sent while it is already there, lands next to the player (0.3.43 experiment, 4 of 4:
    ; 9-19 units, no correction, 0.43 s instead of 1.1-1.3 s). The correction below stays as the safety net.
    npc.SetAlpha(0.0, False)
    npc.MoveTo(playerRef, 0.0, 0.0, 0.0, True)
    npc.MoveTo(playerRef, 0.0, 0.0, 0.0, True)
    npc.SetAlpha(0.0, False) ; again: the first call may not stick while the NPC was not loaded
    npc.Enable(False)
    If SlotStates[index] != 0
        npc.EnableAI(PreviousAI[index])
    EndIf
    ; Bounded observation, with at most ONE corrective MoveTo after a loaded,
    ; idle arrival. This tests the observed successful same-region manual retry
    ; without assuming a proven engine warmup requirement. Never WaitFor3DLoad
    ; indefinitely and never cancel external activity to force a correction.
    Int attempt = 0
    Bool transferVerified = False
    Bool committed = False
    Bool placementVerified = False
    Bool corrected = False
    Bool gaveUp = False ; 0.3.68
    Float separation = -1.0
    Float firstDistance = -1.0
    While attempt < 12 && !placementVerified && !gaveUp
        If attempt > 0
            Utility.Wait(0.25)
        EndIf
        transferVerified = IsDeploymentDestination(npc, targetCell, targetWorld)
        If transferVerified && !committed
            If !ReleaseBackstage(index)
                ; Physical transfer succeeded even if membership removal failed.
                ; Do not retain the backstage movement lock outside storage.
                npc.SetDontMove(False)
                StationMoveLocks[index] = False
                npc.SetAlpha(1.0, False)
                Busy = False
                TraceDeployment(index, "faction-failure", playerRef)
                Return
            EndIf
            SlotStates[index] = 0
            committed = True
        EndIf
        separation = npc.GetDistance(playerRef)
        If attempt == 0
            firstDistance = separation
        EndIf
        placementVerified = transferVerified && IsDeploymentDestination(playerRef, targetCell, targetWorld) && separation >= 0.0 && separation <= 96.0
        ; 0.3.42: the correction may run on the first check already (it still needs the NPC loaded, see CanCorrectDeployment).
        If committed && !placementVerified && !corrected && attempt < 11
            If CanCorrectDeployment(npc, playerRef, targetCell, targetWorld)
                corrected = True
                npc.MoveTo(playerRef, 0.0, 0.0, 0.0, True)
            ElseIf CorrectionNeverComes(npc, playerRef)
                ; 0.3.68 (slow Move to Player, user 2026-12-09): a follower (teammate), a commanded or mounted Actor, or a
                ; fight is never corrected, so the rest of the 12 x 0.25 s checks only waited (7-8 s per follower). Stop.
                gaveUp = True
            EndIf
        EndIf
        attempt += 1
    EndWhile
    If !committed
        npc.SetDontMove(hadStationLock)
        StationMoveLocks[index] = hadStationLock
        npc.SetAlpha(1.0, False)
        Busy = False
        TraceDeployment(index, "transfer-failure", playerRef)
        Debug.MessageBox("Actor Builder: destination transfer could not be verified. Prior state/exclusion retained. See Papyrus log; do not reset quest.")
        Return
    EndIf
    npc.SetDontMove(False)
    StationMoveLocks[index] = False
    ; 0.3.21: follower/marriage eligibility applies only out in the world.
    ApplySocialFactions(index)
    npc.SetAlpha(1.0, True) ; 0.3.43 A: fade in where it stands now
    npc.EvaluatePackage()
    Busy = False
    Debug.Trace("[NPCBuilder] Deploy slot=" + (index + 1) + " took " + (Utility.GetCurrentRealTime() - startedAt) + " s; samples=" + attempt + "; first landing=" + firstDistance + "; corrected=" + corrected + "; stopped early=" + gaveUp + "; close=" + placementVerified + "; distance=" + separation + " (0.3.44 timing)")
    If placementVerified || gaveUp
        ; 0.3.68: a follower or fighter that landed further off walks over by itself (no correction is made for it).
        Note("Actor Builder: deployed slot " + (index + 1) + " nearby.")
    Else
        Note("Actor Builder: deployed slot " + (index + 1) + "; backstage exclusion cleared, close placement unverified. See Papyrus log.")
    EndIf
EndFunction

; 0.3.63 (menu 0.7.120, docs/PLAN-UNINSTALL-SAFETY.md, user 2026-12-04 "Build the button"): Settings > Prepare to
; uninstall. Removing Actor Builder only breaks a save where an Actor is the player's spouse (Skyrim cannot undo a
; marriage) or follower (the follower slot would point at a missing NPC). So: refuse and name them, otherwise send every
; Actor out in the world backstage. Actor Builder stays on: there is nothing to undo (Move to Player brings them back).
String Function PrepareUninstall()
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1 || Slots.Length != 20
        Return "Actor Builder is not set up in this save, so nothing needs preparing. Save, quit, and remove it."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. Nothing changed."
    EndIf
    If !Game.IsMovementControlsEnabled() || !Game.IsFightingControlsEnabled()
        Return "Player controls are restricted. Nothing changed."
    EndIf
    ; 0.3.71 (review finding 10): the player must not save inside a room that goes away with the mod, and a wedding that is
    ; being arranged would end with a missing spouse.
    Actor playerRef = Game.GetPlayer()
    If playerRef == None || InModCell(playerRef)
        Return "Not prepared: you are in the Actors' backstage room, which is removed together with Actor Builder. Leave it first, then try again. Nothing changed."
    EndIf
    If WeddingRunning()
        Faction marriage = PotentialMarriageFaction()
        Int w = 0
        While w < 20
            If Slots[w] != None && !Slots[w].IsDead() && ((MarriageEligible.Length == 20 && MarriageEligible[w]) || (marriage != None && Slots[w].IsInFaction(marriage)))
                Return "Not prepared: a wedding is being arranged and " + Slots[w].GetDisplayName() + " may be the one you marry. Finish or cancel the wedding first. Nothing changed."
            EndIf
            w += 1
        EndWhile
    EndIf
    Faction married = PlayerMarriedFaction()
    String spouses = ""
    String followers = ""
    String dead = ""
    Int i = 0
    While i < 20
        Actor npc = Slots[i]
        If npc != None && !npc.IsDead()
            If married != None && npc.IsInFaction(married)
                spouses += Listed(spouses, npc.GetDisplayName())
            ElseIf npc.IsPlayerTeammate()
                followers += Listed(followers, npc.GetDisplayName())
            EndIf
        ElseIf npc != None && !InModCell(npc)
            dead += Listed(dead, npc.GetDisplayName())
        EndIf
        i += 1
    EndWhile
    If spouses != ""
        Return "Not prepared: " + spouses + " is your spouse. Skyrim can't undo a marriage, so removing Actor Builder would break it. Keep Actor Builder in this save. Nothing changed."
    EndIf
    If followers != ""
        Return "Not prepared: dismiss your Actor followers first (" + followers + ": their page, Dismiss). Nothing changed."
    EndIf
    Int moved = 0
    String stuck = ""
    i = 0
    While i < 20
        Actor npc = Slots[i]
        If npc != None && !npc.IsDead() && SlotStates[i] == 0
            String blocker = ManageBlocker(i)
            ObjectReference station = GetStation(i)
            If blocker == "" && station != None && station.GetParentCell() != None
                MoveBackstage(i, False, True)
                ; 0.3.71: counted only when it really stands in its backstage room (MoveBackstage can stop early).
                If SlotStates[i] == 1 && npc.GetParentCell() == station.GetParentCell()
                    moved += 1
                Else
                    stuck += Listed(stuck, npc.GetDisplayName())
                EndIf
            Else
                stuck += Listed(stuck, npc.GetDisplayName())
            EndIf
        EndIf
        i += 1
    EndWhile
    Debug.Trace("[NPCBuilder] Prepare to uninstall: " + moved + " sent backstage; not moved: " + stuck + "; dead: " + dead)
    String deadNote = ""
    If dead != ""
        deadNote = " Dead, left where they fell: " + dead + " (body and belongings go away with the mod)."
    EndIf
    If stuck != ""
        Return "Partly prepared: " + moved + " Actor(s) sent backstage, but " + stuck + " could not be moved now (combat, dialogue or a scene?). Try again in a moment." + deadNote
    EndIf
    Return "Prepared to uninstall: no spouse or follower among the Actors; " + moved + " sent backstage." + deadNote + " Now save in a NEW slot, quit, and remove Actor Builder. Changed your mind? Just keep playing: nothing needs undoing."
EndFunction

; 0.3.71: in one of Actor Builder's own cells (the holding cell, or a backstage room holding a station).
Bool Function InModCell(Actor who)
    Cell here = who.GetParentCell()
    If here == None
        Return False
    EndIf
    If here == (Game.GetFormFromFile(0x1000, "NPCBuilder.esp") as Cell)
        Return True
    EndIf
    Int i = 0
    While i < 20
        ObjectReference station = GetStation(i)
        If station != None && station.GetParentCell() == here
            Return True
        EndIf
        i += 1
    EndWhile
    Return False
EndFunction

String Function Listed(String list, String name)
    If list == ""
        Return name
    EndIf
    Return ", " + name
EndFunction

; ---------------------------------------------------------------------------------------------------------------------
; 1.0.1-test7 child Actors, route C (vault "SCAB - Design child Actors route C", sections 2 and 3). Actor Builder's four
; child races (NPCBuilder.esp 0x1510-0x1513) keep the vanilla Child flag; the DLL lets these Actors be hurt and fight.
; Reached from the race window (CHILD RACES, single and Group edit) and the AI hook (`child slot=N people=...`).
; 0.3.72 (1.1.0-test16, user 2026-12-11): a child wears its race's child starter (NPCB_Start_<people>Child<sex>: a child's face
; and that race's default child hair). THE RULE: no function here writes the stored adult look (AppearancePresets,
; AppearanceRaces, HumanPresets, OriginalPresets) while the Actor is a child; only ChildKeepAdultFace (still an adult) and
; ChildLeftFace (an adult again) do. The DLL's StagePreset refuses a child's face as well.

Race Function ScabChildRace(String people)
    Int formID = 0
    If people == "Nord"
        formID = 0x1510
    ElseIf people == "Imperial"
        formID = 0x1511
    ElseIf people == "Redguard"
        formID = 0x1512
    ElseIf people == "Breton"
        formID = 0x1513
    EndIf
    If formID == 0
        Return None
    EndIf
    Return Game.GetFormFromFile(formID, "NPCBuilder.esp") as Race
EndFunction

Bool Function IsScabChildRace(Race candidate)
    If candidate == None
        Return False
    EndIf
    Return candidate == ScabChildRace("Nord") || candidate == ScabChildRace("Imperial") || candidate == ScabChildRace("Redguard") || candidate == ScabChildRace("Breton")
EndFunction

; Marriage off for good on a child: SCAB's flag, SCAB's membership, and PotentialMarriageFaction even when Actor Builder
; did not add it (the record or another mod might have); a Lover rank is lowered to Ally. Returns "" or a short note.
String Function ChildMarriageOff(Int index)
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    String note = ""
    If MarriageEligible[index] || AddedMarriageFaction[index]
        MarriageEligible[index] = False
        ApplySocialFactions(index)
        note = " marriage off"
    EndIf
    Faction marriage = PotentialMarriageFaction()
    If marriage != None && npc.IsInFaction(marriage)
        npc.RemoveFromFaction(marriage)
        AddedMarriageFaction[index] = False
        note = " marriage off"
    EndIf
    If playerRef != None && npc.GetRelationshipRank(playerRef) > 3
        npc.SetRelationshipRank(playerRef, 3)
        note += " relationship Lover -> Ally"
    EndIf
    Return note
EndFunction

; Every load (RestoreMenuSlotBehaviour): no child slot keeps marriage eligibility (older saves, console edits). 0.3.73: nor
; one with a child voice (AssignedVoices too: the voice itself may be put back a moment later).
String Function ClearChildMarriage()
    If Slots.Length != 20 || !EnsureSocialStorage()
        Return ""
    EndIf
    String fixed = ""
    Int i = 0
    While i < 20
        If Slots[i] != None && IsScabChildRace(Slots[i].GetRace())
            String note = ChildMarriageOff(i) ; 1.2.1-test1 (roadmap 167): no re-dressing at a load any more
            If note != ""
                fixed += " slot " + (i + 1) + ":" + note + ";"
                Debug.Trace("[NPCBuilder Child] load pass slot=" + (i + 1) + note)
            EndIf
        ElseIf Slots[i] != None && (CountsAsChild(i) || (AssignedVoices.Length == 20 && NPCBAppearance.IsChildVoice(AssignedVoices[i])))
            String voiceNote = ChildMarriageOff(i)
            If voiceNote != ""
                fixed += " slot " + (i + 1) + " (child voice):" + voiceNote + ";"
                Debug.Trace("[NPCBuilder Child] load pass slot=" + (i + 1) + " (child voice)" + voiceNote)
            EndIf
        EndIf
        i += 1
    EndWhile
    If fixed == ""
        Return ""
    EndIf
    Return " Child Actors:" + fixed
EndFunction

; people = "Nord" / "Imperial" / "Redguard" / "Breton": become that child race; "" = back to the race it had before.
String Function ChangeMenuSlotChildRace(Int index, String people)
    If index < 0 || index >= 20 || Slots.Length != 20
        Return "Invalid NPC slot. No race changed."
    EndIf
    If !IsRunning() || !PoolPrepared || NextSlot != 20 || PendingPreparation != -1
        Return "Actor Builder is not ready. No race changed."
    EndIf
    If Busy || MenuOpen || TravelBusy || InitializationInProgress || IsStarting() || IsStopping() || Utility.IsInMenuMode()
        Return "Actor Builder is busy or a menu is open. No race changed."
    EndIf
    Actor npc = Slots[index]
    Actor playerRef = Game.GetPlayer()
    If npc == None || playerRef == None || npc.IsDead() || npc.IsDisabled() || !npc.Is3DLoaded()
        Return "NPC must be alive and loaded nearby. No race changed."
    EndIf
    If npc.IsInCombat() || playerRef.IsInCombat() || npc.IsInDialogueWithPlayer() || npc.GetCurrentScene() != None || npc.IsOnMount() || npc.IsCommandedActor()
        Return "Finish combat, dialogue, scenes or commanded activity before changing race."
    EndIf
    If !EnsureSocialStorage()
        Return "Follower storage unavailable. No race changed."
    EndIf
    ; 0.3.72: both ways load a face now, like every other race change.
    If CharGen.IsExternalEnabled()
        Return "Race changes require the tested non-external RaceMenu mode. No race changed."
    EndIf
    If !EnsureAppearanceStorage()
        Return "Appearance storage unavailable. No race changed."
    EndIf
    If AppearanceRestoring[index]
        Return "Appearance restoration is already running. No race changed."
    EndIf
    If ChildFromRace.Length != 20
        ChildFromRace = new Race[20]
    EndIf
    Race current = npc.GetRace()
    Race desired = None
    String childKey = ""
    String keepNote = ""
    If people == ""
        If !IsScabChildRace(current)
            Return npc.GetDisplayName() + " is not one of Actor Builder's child Actors. No race changed."
        EndIf
        desired = ChildFromRace[index]
        If desired == None
            desired = ResolveMenuRace("Nord")
        EndIf
    Else
        desired = ScabChildRace(people)
        If desired == None
            Return "Unknown child race (Nord, Imperial, Redguard or Breton). No race changed."
        EndIf
        If current == desired
            Return npc.GetDisplayName() + " already has that race."
        EndIf
        childKey = ChildStarterPreset(desired, npc)
        If childKey == "" || !NPCBAppearance.HasPreset(childKey)
            Return "The child face files for this race are missing from the NPCB mod. No race changed."
        EndIf
        Faction married = PlayerMarriedFaction()
        If married != None && npc.IsInFaction(married)
            Return npc.GetDisplayName() + " is your spouse: cannot become a child. Nothing changed."
        EndIf
        If WeddingRunning() && (MarriageEligible[index] || npc.IsInFaction(PotentialMarriageFaction()))
            Return "A wedding is being arranged: " + npc.GetDisplayName() + " cannot become a child. Nothing changed."
        EndIf
        If !IsScabChildRace(current)
            If !IsMenuRace(current)
                Return "Current race is unsupported. Custom races are excluded."
            EndIf
            ChildFromRace[index] = current
            ; 0.3.69 (item 112): keep the adult face it has now, so leaving the child race can rebuild it.
            keepNote = ChildKeepAdultFace(index, npc, current)
        EndIf
    EndIf
    Bool becomesChild = !IsScabChildRace(current) ; 1.2.1-test1: "the first time it turns into a kid"
    Busy = True
    AppearanceRestoring[index] = True ; 0.3.72: the DLL restores no look while this runs
    ShareLook(index)
    VoiceType voiceBefore = npc.GetActorBase().GetVoiceType()
    ; 0.3.69 (1.0.1-test8, user test7 B3): SetRace takes the clothes off (Child's Clothes 000467BF included): note what
    ; the Actor wears now and put it back on after the change.
    Form[] worn = WornNow(npc)
    npc.SetRace(desired)
    Int attempts = 0
    While npc.GetRace() != desired && attempts < 50
        Utility.Wait(0.1)
        attempts += 1
    EndWhile
    If voiceBefore != None && npc.GetActorBase().GetVoiceType() != voiceBefore
        npc.GetActorBase().SetVoiceType(voiceBefore)
    EndIf
    String report = ""
    If npc.GetRace() != desired
        WearAgain(npc, worn) ; 1.2.1-test1: nothing new is put on (roadmap 167)
        AppearanceRestoring[index] = False
        ShareLook(index)
        Busy = False
        Return "Race change could not be verified. Check the Papyrus log."
    EndIf
    If people == ""
        ChildFromRace[index] = None
        report = npc.GetDisplayName() + " is no longer a child (" + desired.GetName() + ")."
        ; 0.3.69 (item 112, user test7 H3): after a save and relaunch the head the child had is gone, and SetRace alone
        ; left the adult with a black face. Rebuild the head with Actor Builder's look for this race (like a race change).
        ShareLook(index) ; 0.3.72: the DLL hears the adult look again
        ; 1.2.1-test1 (roadmap 167): a token's clothes come back as the token; the child outfit (ours or a token's) comes off.
        TakeChildOutfit(index, npc)
        report += ChildLeftFace(index, npc, desired)
    Else
        ; 0.3.72: dressed first (SetRace took the clothes off), then the child's head.
        report = ChildDressNow(npc, worn)
        worn = ChildPieces(npc, worn)
        ShareLook(index)
        report = ChildFace(npc, desired, childKey) + keepNote + report
        ; 0.3.74: the race's own label; "people" could come back as "IMPERIAL" (Papyrus keeps the first spelling it saw).
        String article = " is now a"
        If desired == ScabChildRace("Imperial")
            article = " is now an"
        EndIf
        report = npc.GetDisplayName() + article + RaceLabel(desired) + "." + ChildMarriageOff(index) + report
        ; Children flee at Cowardly (po3's note): a child that can fight gets Average confidence.
        If npc.GetBaseActorValue("Confidence") < 1.0
            npc.SetActorValue("Confidence", 2.0)
            report += " Confidence raised from Cowardly to Average so it can fight."
        EndIf
    EndIf
    WearAgain(npc, worn)
    ; 1.2.1-test1 (roadmap 167, 2026-12-17): an adult that becomes a child gets Actor Builder's child outfit ONCE
    ; (Child's Clothes + Children's Shoes). Child to child gives nothing new: it keeps what it wore, undergarments too.
    If people != "" && becomesChild
        report += GiveChildOutfit(index, npc)
    EndIf
    ; 0.3.72: RaceMenu's face load may change the voice like SetRace can.
    If voiceBefore != None && npc.GetActorBase().GetVoiceType() != voiceBefore
        npc.GetActorBase().SetVoiceType(voiceBefore)
    EndIf
    If people == ""
        report += AdultVoiceLimit(index) ; 0.3.73 (item 130)
    EndIf
    AppearanceRestoring[index] = False
    ShareLook(index)
    npc.EvaluatePackage()
    Busy = False
    Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + "; race=" + npc.GetRace() + "; " + report)
    Return report
EndFunction

; 0.3.72: one look onto an Actor, loaded twice like every race change (RaceMenu's LoadCharacter rebuilds the head; SetRace
; alone does not). RaceLookKey first puts the right face skin on the record: none for a child, its own for an adult it fits.
Bool Function LoadLookTwice(Actor npc, Race desired, String presetKey)
    String loadKey = NPCBAppearance.RaceLookKey(presetKey, npc)
    Bool applied = CharGen.LoadCharacter(npc, desired, loadKey)
    Utility.Wait(0.1)
    If applied
        applied = CharGen.LoadCharacter(npc, desired, loadKey)
    EndIf
    Utility.Wait(0.1)
    Return applied
EndFunction

; 0.3.72 (1.1.0-test16): the child's head for an Actor that just became a child. Stores nothing (see THE RULE above).
; Returns "" or a note for the report.
String Function ChildFace(Actor npc, Race desired, String childKey)
    Bool applied = LoadLookTwice(npc, desired, childKey)
    Debug.Trace("[NPCBuilder Child] " + npc.GetDisplayName() + ": child face " + childKey + "; applied=" + applied)
    If !applied
        Return " Its child face could not be loaded: save, quit to desktop and load that save to try again."
    EndIf
    NPCBAppearance.MarkOwnLook(npc)
    Return ""
EndFunction

; 0.3.69 (item 112): the face for an Actor that just left a child race. Its look assignment (AppearancePresets /
; AppearanceRaces) never changes while it is a child, so: the assigned look when it is for this race, otherwise the
; look Reset gives back when this is the plugin's race, otherwise this race's starter face. Returns "" or a note for the
; report. 0.3.72: the head in memory is the child's now, so some adult head is always loaded: when the stored look cannot
; be, this race's starter face for the moment (the stored look stays stored and is tried again at the next load).
String Function ChildLeftFace(Int index, Actor npc, Race desired)
    String presetKey = ""
    String starterKey = StarterPreset(desired, npc)
    If AppearancePresets[index] != "" && AppearanceRaces[index] == desired
        presetKey = AppearancePresets[index]
    ElseIf OriginalPresets[index] != "" && desired == OriginalRace()
        presetKey = OriginalPresets[index]
    Else
        presetKey = starterKey
    EndIf
    Bool applied = False
    If presetKey != "" && NPCBAppearance.HasPreset(presetKey)
        If !IsBeastRace(desired)
            NPCBAppearance.RestoreSkinTone(npc, presetKey)
        EndIf
        applied = LoadLookTwice(npc, desired, presetKey)
    EndIf
    Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + "; face rebuilt from " + presetKey + "; applied=" + applied)
    If applied
        NPCBAppearance.MarkOwnLook(npc)
        NPCBAppearance.ApplyRaceEyes(npc)
        If AppearancePresets[index] == "" || AppearanceRaces[index] != desired
            AppearancePresets[index] = presetKey
            AppearanceRaces[index] = desired
        EndIf
        Return ""
    EndIf
    If starterKey != "" && starterKey != presetKey && NPCBAppearance.HasPreset(starterKey) && LoadLookTwice(npc, desired, starterKey)
        NPCBAppearance.MarkOwnLook(npc)
        NPCBAppearance.ApplyRaceEyes(npc)
        Return " Its own face could not be loaded (" + presetKey + "), so it has its race's plain face for now; its own is tried again when you next load a save."
    EndIf
    Return " Its face could not be rebuilt: change its race once more if it looks wrong."
EndFunction

; 0.3.69 (item 112): before an adult becomes a child. An Actor whose look Actor Builder has not recorded for its current
; race (the plugin's own face, or another tool's) gets its face saved as its look, so ChildLeftFace can rebuild it when
; it leaves the child race. Nothing else changes; a failed snapshot only means a plain face later.
; 0.3.72: also when another tool changed the look after Actor Builder's: the face it shows now is the one that comes back.
; Returns "" or a note for the report.
String Function ChildKeepAdultFace(Int index, Actor npc, Race current)
    NPCBAppearance.ShowOwnEyes(npc) ; as before every race change: a vampire's own eyes back on its record
    Bool stored = AppearancePresets[index] != "" && AppearanceRaces[index] == current && NPCBAppearance.HasPreset(AppearancePresets[index])
    If stored && !NPCBAppearance.LookKeptByOtherTool(npc)
        Return ""
    EndIf
    String lost = " Note: its own face could not be saved first, so it gets a plain face when it is an adult again."
    If stored
        lost = " Note: the face another tool gave it could not be saved first, so Actor Builder's last look for it comes back when it is an adult again."
    EndIf
    String presetKey = NPCBAppearance.NewPresetKey(npc)
    If presetKey == ""
        Return lost
    EndIf
    CharGen.SaveCharacterPreset(npc, presetKey)
    If !NPCBAppearance.StagePreset(presetKey, npc)
        Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + "; adult face snapshot failed (kept as before)")
        Return lost
    EndIf
    If OriginalPresets[index] == "" && AppearancePresets[index] == "" && current == OriginalRace()
        OriginalPresets[index] = presetKey
    EndIf
    If !IsBeastRace(current)
        HumanPresets[index] = presetKey
    EndIf
    AppearancePresets[index] = presetKey
    AppearanceRaces[index] = current
    ShareLook(index)
    Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + "; adult face kept as " + presetKey)
    Return ""
EndFunction

; 0.3.69 (1.0.1-test8): what an Actor wears now (every biped slot, each item once; unused entries None).
Form[] Function WornNow(Actor npc)
    Form[] worn = New Form[32]
    Int n = 0
    Int bit = 0
    While bit < 32
        Form piece = npc.GetWornForm(Math.LeftShift(1, bit))
        If piece != None && worn.Find(piece) < 0
            worn[n] = piece
            n += 1
        EndIf
        bit += 1
    EndWhile
    Return worn
EndFunction

; ---- 1.2.1-test1 (roadmap 167, 2026-12-17) ----
; Children are dressed the way the game dresses its own children: through an Outfit. Actor Builder sets its child outfit
; ONCE (adult -> child, or the Reset Clothes button) and never watches it after that: another mod's SetOutfit (Simple
; Outfit System), a clothes token or the player's choice of undergarments stays. 1.0.1-1.2.0's DressChild (AddItem +
; EquipItem at every race change, Revive and load, plus the DLL's 3-second DressCheck) is gone.

Outfit Function ChildOutfit()
    Return Game.GetFormFromFile(0x1533, "NPCBuilder.esp") as Outfit ; NPCB_ChildOutfit: Child's Clothes 0467BF + Children's Shoes 0E80A8
EndFunction

Outfit Function EmptyOutfit()
    Return Game.GetFormFromFile(0x1500, "NPCBuilder.esp") as Outfit ; NPCB_EmptyOutfit (item 75)
EndFunction

Bool Function EnsureTokenStorage()
    If TokenWorn.Length != 20
        TokenWorn = new MiscObject[20]
    EndIf
    Return TokenWorn.Length == 20
EndFunction

; 1.2.1-test2: the child outfit is Hearthfire's ChildOutfit02 (Skyrim.esm 0958AC: Child's Clothes 0467BF + Children's
; Shoes 0E80A8), the outfit of the "Boy's/Girl's Outfit, Green" token, so a child's own clothes are a token like any
; other. NPCB_ChildOutfit (0x1533, same two items) is only the fallback if that record cannot be found.
Outfit Function DefaultChildOutfit()
    Outfit green = Game.GetFormFromFile(0x000958AC, "Skyrim.esm") as Outfit
    If green != None
        Return green
    EndIf
    Return ChildOutfit()
EndFunction

; The green token for this child's sex (HearthFires.esm: boy 00C743, girl 00D81F), or None.
MiscObject Function GreenToken(Actor npc)
    If npc != None && npc.GetActorBase().GetSex() == 1
        Return Game.GetFormFromFile(0x0000D81F, "HearthFires.esm") as MiscObject
    EndIf
    Return Game.GetFormFromFile(0x0000C743, "HearthFires.esm") as MiscObject
EndFunction

Bool Function IsGreenToken(MiscObject token)
    Return token != None && (token == Game.GetFormFromFile(0x0000C743, "HearthFires.esm") || token == Game.GetFormFromFile(0x0000D81F, "HearthFires.esm"))
EndFunction

; 1.2.1-test2 (test1 C3, 2026-12-18: an invisible body after a token until the next load): SetOutfit alone did not
; show the new clothes. Like Hearthfire's EquipNewClothes, every item of the new outfit the child carries and does not
; wear yet is put on (no equip lock, so Simple Outfit System can still change it); if the body is still empty, its 3D is
; built again once. The wait also lets a trade window close first (Utility.Wait does not count menu time).
Function WearOutfitNow(Int index, Actor npc, Outfit chosen)
    If npc == None || chosen == None
        Return
    EndIf
    Utility.Wait(0.25)
    ; 1.2.1-test3 (test2 C5; DevBench 2026-12-18: the clothes WERE equipped, the body was just not drawn): the missing
    ; piece is a 3D rebuild after the outfit change. Parts not worn yet are still put on (another mod may have taken
    ; them off), then the 3D is always built again, then the DLL looks at the body; still not drawn: disable / enable,
    ; which a test proved shows the clothes (test1 C3). Every step writes a line.
    Int i = 0
    Int parts = chosen.GetNumParts()
    String equipped = ""
    While i < parts
        Armor piece = chosen.GetNthPart(i) as Armor
        If piece != None && npc.GetItemCount(piece) > 0 && !npc.IsEquipped(piece)
            npc.EquipItem(piece, False, True)
            equipped += " " + piece.GetName()
        EndIf
        i += 1
    EndWhile
    If equipped == ""
        equipped = " nothing (all parts already worn)"
    EndIf
    Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + ": outfit " + chosen + " set; equipped:" + equipped)
    Int seen = NPCBAppearance.ChildBodyDrawn(npc, "slot " + (index + 1) + " before the 3D rebuild")
    npc.QueueNiNodeUpdate()
    Utility.Wait(1.0)
    seen = NPCBAppearance.ChildBodyDrawn(npc, "slot " + (index + 1) + " after the 3D rebuild")
    If seen >= 2
        npc.Disable()
        npc.Enable()
        Utility.Wait(1.0)
        seen = NPCBAppearance.ChildBodyDrawn(npc, "slot " + (index + 1) + " after disable / enable")
    EndIf
    Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + ": body check " + seen + " (0 no 3D, 1 drawn, 2 worn not drawn, 3 nothing worn)")
EndFunction

; 1.2.1-test3: waits for the slot's running outfit change (at most 10 seconds), then takes the slot.
Function TakeClothesLock(Int index)
    If ClothesBusy.Length != 20
        ClothesBusy = new Bool[20]
    EndIf
    Int waited = 0
    While ClothesBusy[index] && waited < 100
        Utility.Wait(0.1)
        waited += 1
    EndWhile
    If waited >= 100
        Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + ": outfit lock was stuck for 10 s; taken anyway")
    EndIf
    ClothesBusy[index] = True
EndFunction

Function DropClothesLock(Int index)
    If ClothesBusy.Length == 20
        ClothesBusy[index] = False
    EndIf
EndFunction

; Adult -> child, Reset Clothes and the save move: the green outfit, put on, with its token recorded as worn (the token
; itself is not given: it comes back when another token is handed over, or when the child grows up / is Reset).
String Function GiveChildOutfit(Int index, Actor npc)
    Outfit kids = DefaultChildOutfit()
    If npc == None || kids == None || npc.IsDead()
        Return ""
    EndIf
    npc.SetOutfit(kids)
    WearOutfitNow(index, npc, kids)
    If EnsureTokenStorage() && index >= 0 && index < 20
        TokenWorn[index] = GreenToken(npc)
    EndIf
    Debug.Trace("[NPCBuilder Child] " + npc.GetDisplayName() + ": child outfit given (once), green token recorded")
    Return " Child's Clothes and shoes given."
EndFunction

; Child -> adult, and Reset: a token's clothes come back as the token, Actor Builder's or a token's outfit comes off (an
; outfit another mod set is left alone), and loose Child's Clothes from 1.0.1-1.2.0 go (non-playable: never seen).
Function TakeChildOutfit(Int index, Actor npc)
    If npc == None
        Return
    EndIf
    Bool tokenOutfit = EnsureTokenStorage() && TokenWorn[index] != None
    ReturnClothesToken(index, npc)
    Outfit empty = EmptyOutfit()
    Outfit now = npc.GetActorBase().GetOutfit(False)
    If empty != None && now != empty && (tokenOutfit || now == ChildOutfit() || now == DefaultChildOutfit())
        npc.SetOutfit(empty)
    EndIf
    Armor clothes = Game.GetFormFromFile(0x000467BF, "Skyrim.esm") as Armor
    Int loose = npc.GetItemCount(clothes)
    If loose > 0
        npc.RemoveItem(clothes, loose, True)
    EndIf
EndFunction

; Hearthfire puts the old clothes' token in the adopted child's chest; Actor Builder's children have none, so it goes back
; into the child's own inventory, where the player can trade it back. Only a token Actor Builder took comes back.
Function ReturnClothesToken(Int index, Actor npc)
    If npc != None && EnsureTokenStorage() && TokenWorn[index] != None
        npc.AddItem(TokenWorn[index], 1, True) ; no source container: the DLL's token watch ignores it
        Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + ": clothes token " + TokenWorn[index].GetName() + " given back")
    EndIf
    If TokenWorn.Length == 20
        TokenWorn[index] = None
    EndIf
EndFunction

; The DLL saw a clothes token (keyword BYOHAdoptionClothesKeyword) handed to one of Actor Builder's children and found its
; outfit (Hearthfire 01-05, Prince and the Pauper 06-09). Like Hearthfire's EquipNewClothes, without adoption, with the
; normal outfit (Hearthfire sets the sleep outfit) and no equip lock. The token is used up, as in Hearthfire.
String Function WearClothesToken(Int index, MiscObject token, Outfit chosen)
    If index < 0 || index >= 20 || Slots.Length != 20 || token == None || chosen == None
        Return ""
    EndIf
    Actor npc = Slots[index]
    If npc == None || npc.IsDead() || !IsScabChildRace(npc.GetRace())
        Return ""
    EndIf
    TakeClothesLock(index) ; 1.2.1-test3
    If npc.GetItemCount(token) < 1
        DropClothesLock(index)
        Return ""
    EndIf
    Debug.Trace("[NPCBuilder Child] slot=" + (index + 1) + ": clothes token " + token.GetName() + " -> outfit " + chosen)
    ReturnClothesToken(index, npc)
    npc.SetOutfit(chosen)
    npc.RemoveItem(token, 1, True)
    TokenWorn[index] = token
    WearOutfitNow(index, npc, chosen)
    DropClothesLock(index)
    Return npc.GetDisplayName() + " puts on the new clothes."
EndFunction

; The "Reset Clothes" button (menu, Follower page next to Child can fight; AI hook too): Actor Builder's child outfit
; again, once, equipped. Replaces any outfit; a token outfit's token comes back first.
String Function ResetChildClothes(Int index)
    If index < 0 || index >= 20 || Slots.Length != 20 || Slots[index] == None
        Return "Invalid NPC slot. No clothes changed."
    EndIf
    Actor npc = Slots[index]
    If !IsScabChildRace(npc.GetRace())
        Return "Only a child Actor can reset its clothes. No clothes changed."
    EndIf
    If npc.IsDead()
        Return npc.GetDisplayName() + " is dead. No clothes changed."
    EndIf
    Outfit empty = EmptyOutfit()
    If empty == None || DefaultChildOutfit() == None
        Return "Actor Builder's outfits are missing. No clothes changed."
    EndIf
    ; 1.2.1-test2: the green token it already wears is not given back (no free token from every Reset Clothes).
    If EnsureTokenStorage() && IsGreenToken(TokenWorn[index])
        TokenWorn[index] = None
    EndIf
    TakeClothesLock(index) ; 1.2.1-test3
    ReturnClothesToken(index, npc)
    npc.SetOutfit(empty) ; so the next SetOutfit adds the items again even when the outfit was ours already
    String note = GiveChildOutfit(index, npc) ; puts them on (WearOutfitNow)
    DropClothesLock(index)
    Return npc.GetDisplayName() + ":" + note
EndFunction

; Revive: the engine gives back the base's outfit with the reset inventory. Only if a child came back with nothing on its
; body, its outfit is set again once (off and on, so the engine adds its items).
String Function OutfitBackAfterRevive(Actor npc)
    If npc == None || !IsScabChildRace(npc.GetRace()) || npc.GetWornForm(0x00000004) != None
        Return ""
    EndIf
    Outfit now = npc.GetActorBase().GetOutfit(False)
    Outfit empty = EmptyOutfit()
    If now == None || empty == None || now == empty
        Return ""
    EndIf
    npc.SetOutfit(empty)
    npc.SetOutfit(now)
    WearOutfitNow(Slots.Find(npc), npc, now) ; 1.2.1-test3: with the body check
    Debug.Trace("[NPCBuilder Child] " + npc.GetDisplayName() + ": outfit set again after Revive (nothing came back on the body)")
    Return " Its outfit put back on."
EndFunction

; Once per save (1.2.0 -> 1.2.1): 1.0.1-1.2.0 gave children loose Child's Clothes (non-playable, AddItem). A child with
; Actor Builder's empty outfit wearing those (or nothing) gets the child outfit instead; an Actor with the empty outfit
; loses the loose copies. An Actor with another mod's outfit is left as it is.
String Function MoveChildClothes()
    If Slots.Length != 20
        Return ""
    EndIf
    Armor clothes = Game.GetFormFromFile(0x000467BF, "Skyrim.esm") as Armor
    Outfit empty = EmptyOutfit()
    If clothes == None || empty == None || DefaultChildOutfit() == None
        Return ""
    EndIf
    Int moved = 0
    Int i = 0
    While i < 20
        Actor npc = Slots[i]
        If npc != None
            Bool child = IsScabChildRace(npc.GetRace())
            Form body = npc.GetWornForm(0x00000004)
            Bool ours = npc.GetActorBase().GetOutfit(False) == empty
            ; Only with the empty outfit are all copies loose ones (GetItemCount also counts an outfit's own items).
            Int loose = 0
            If ours
                loose = npc.GetItemCount(clothes)
            EndIf
            If loose > 0
                npc.RemoveItem(clothes, loose, True)
            EndIf
            If child && ours && !npc.IsDead() && (body == None || body == clothes)
                GiveChildOutfit(i, npc)
                moved += 1
            EndIf
            If loose > 0 || (child && ours)
                Debug.Trace("[NPCBuilder Child] 1.2.1 move slot=" + (i + 1) + "; child=" + child + "; loose=" + loose + "; outfit given=" + (child && ours && (body == None || body == clothes)))
            EndIf
        EndIf
        i += 1
    EndWhile
    If moved == 0
        Return ""
    EndIf
    Return " Child's Clothes moved to the child outfit on " + moved + " child Actor(s)."
EndFunction

; 1.2.1-test2, once per save: a child still on test1's NPCB_ChildOutfit gets the green outfit (the same two items) and
; its token recorded. Children in a token's outfit, another mod's outfit or none are left alone.
String Function MoveToGreenOutfit()
    Outfit old = ChildOutfit()
    Outfit green = DefaultChildOutfit()
    If Slots.Length != 20 || old == None || green == None || old == green
        Return ""
    EndIf
    Int moved = 0
    Int i = 0
    While i < 20
        Actor npc = Slots[i]
        If npc != None && !npc.IsDead() && IsScabChildRace(npc.GetRace()) && npc.GetActorBase().GetOutfit(False) == old
            GiveChildOutfit(i, npc)
            moved += 1
            Debug.Trace("[NPCBuilder Child] 1.2.1-test2 move slot=" + (i + 1) + ": NPCB_ChildOutfit -> green outfit + token")
        EndIf
        i += 1
    EndWhile
    If moved == 0
        Return ""
    EndIf
    Return " Child clothes moved to the green token outfit on " + moved + " child Actor(s)."
EndFunction

; 0.3.72: right after SetRace took the clothes off (child to child): the child's body clothes it wore before back on at
; once. 1.2.1-test1: nothing new is given; a child that wore nothing on its body stays that way.
String Function ChildDressNow(Actor npc, Form[] worn)
    Int k = 0
    While k < worn.Length
        If OnBody(worn[k]) && FitsChild(worn[k]) && npc.GetItemCount(worn[k]) > 0
            npc.EquipItem(worn[k], False, True)
            k = worn.Length
        EndIf
        k += 1
    EndWhile
    Return ""
EndFunction

; 0.3.72: what of `worn` may go back on a child: everything except body clothing without a child's model (putting that on
; would take the child's clothes off and show nothing). An adult: everything.
Form[] Function ChildPieces(Actor npc, Form[] worn)
    If !IsScabChildRace(npc.GetRace())
        Return worn
    EndIf
    Int k = 0
    While k < worn.Length
        If OnBody(worn[k]) && !FitsChild(worn[k])
            worn[k] = None
        EndIf
        k += 1
    EndWhile
    Return worn
EndFunction

; Clothing or armour that covers the body slot (biped slot 32).
Bool Function OnBody(Form item)
    Armor piece = item as Armor
    Return piece != None && Math.LogicalAnd(piece.GetSlotMask(), 0x00000004) != 0
EndFunction

; 0.3.70: True when worn clothing has a model for children: one of its armour addons lists a vanilla child race (Nord,
; Imperial, Redguard or Breton child), as every vanilla child clothing does. Adult clothing and armour list none.
Bool Function FitsChild(Form item)
    Armor piece = item as Armor
    If piece == None
        Return False
    EndIf
    Int a = 0
    Int addons = piece.GetNumArmorAddons()
    While a < addons
        ArmorAddon addon = piece.GetNthArmorAddon(a)
        If addon != None
            Int r = 0
            Int count = addon.GetNumAdditionalRaces()
            While r < count
                Race extra = addon.GetNthAdditionalRace(r)
                If extra != None
                    Int id = extra.GetFormID()
                    If id == 0x0002C65B || id == 0x0002C659 || id == 0x0002C65A || id == 0x0002C65C
                        Return True
                    EndIf
                EndIf
                r += 1
            EndWhile
        EndIf
        a += 1
    EndWhile
    Return False
EndFunction

; 0.3.69: puts back on what WornNow noted, when the Actor still has it and no longer wears it (race change, Revive).
Function WearAgain(Actor npc, Form[] worn)
    Utility.Wait(0.25) ; the engine finishes its own equip pass first
    Int k = 0
    While k < worn.Length
        If worn[k] != None && npc.GetItemCount(worn[k]) > 0 && !npc.IsEquipped(worn[k])
            npc.EquipItem(worn[k], False, True)
        EndIf
        k += 1
    EndWhile
EndFunction
