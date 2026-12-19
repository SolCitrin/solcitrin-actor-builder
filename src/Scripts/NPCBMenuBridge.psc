Scriptname NPCBMenuBridge Hidden

; 0.3.53 (menu 0.7.84): every saved look assignment in one call; the DLL reads it once per load and restores the
; looks itself. None when the controller is missing (the DLL then falls back to RestoreAppearanceOnLoad).
; 0.3.55 (menu 0.7.92, S2): first adopts a pre-S2 save's old faces (once per save), so this load already restores them.
String[] Function GetLookAssignments() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return None
    EndIf
    controller.AdoptLegacyLooks()
    Return controller.GetMenuLookAssignments()
EndFunction

; Fallback / manual repair only since 0.3.53 (the DLL restores looks itself).
String Function RestoreAppearanceOnLoad(Int index) Global
    Return RestoreAppearanceWaiting(index, True)
EndFunction

String Function RestoreAppearance(Int index) Global
    Return RestoreAppearanceWaiting(index, False)
EndFunction

; 0.3.36 (user 2026-11-09, black face after Deploy): the NPC loads in while the deploy itself still holds the
; controller busy, so the face restore was declined and never retried. Wait and retry (up to ~20 s) instead.
String Function RestoreAppearanceWaiting(Int index, Bool loadPass) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    String result = controller.RestoreMenuSlotAppearance(index, loadPass)
    Int tries = 0
    While result == "Appearance restoration declined while busy." && tries < 80
        Utility.Wait(0.25)
        tries += 1
        result = controller.RestoreMenuSlotAppearance(index, loadPass)
    EndWhile
    Return result
EndFunction

String Function ChangeRace(Int index, String raceKey) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ChangeMenuSlotRace(index, raceKey))
EndFunction

String Function ResetSlot(Int index) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ResetMenuSlot(index))
EndFunction

; 0.3.63 (menu 0.7.120): Settings > Prepare to uninstall (docs/PLAN-UNINSTALL-SAFETY.md).
String Function PrepareUninstall() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.PrepareUninstall())
EndFunction

String Function ChangeVoice(Int index, String voiceKey) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ChangeMenuSlotVoice(index, voiceKey))
EndFunction

String Function SetSocial(Int index, Bool follower, Bool marriage, Int rank) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.SetMenuSlotSocial(index, follower, marriage, rank))
EndFunction

; 0.7.12: names[0..19], states[20..39], races[40..59], social summaries[60..79].
String[] Function GetRosterV3() Global
    String[] snapshot = New String[80]
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    Int i = 0
    While i < 20
        If controller == None
            snapshot[i] = "Unavailable"
            snapshot[i + 20] = "Unavailable"
            snapshot[i + 40] = "Unavailable"
            snapshot[i + 60] = ""
        Else
            snapshot[i] = controller.GetMenuSlotName(i)
            snapshot[i + 20] = controller.GetMenuSlotState(i)
            snapshot[i + 40] = controller.GetMenuSlotRace(i)
            snapshot[i + 60] = controller.GetMenuSlotSocial(i)
        EndIf
        i += 1
    EndWhile
    Return snapshot
EndFunction

; 0.7.22: + NPCB's own behaviour choice per slot [80..99] ("P0" never set, "P1".."P3", + "A1C3M0S2").
; 0.3.40 (menu 0.7.51): the fast roster: only the controller's own fields (one call); the DLL adds the rest in C++.
; One "Unavailable" entry when the controller is missing.
String[] Function GetRosterV5() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        String[] missing = New String[1]
        missing[0] = "Unavailable"
        Return missing
    EndIf
    Return controller.GetMenuRosterCore()
EndFunction

String[] Function GetRosterV4() Global
    String[] snapshot = New String[100]
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    Int i = 0
    While i < 20
        If controller == None
            snapshot[i] = "Unavailable"
            snapshot[i + 20] = "Unavailable"
            snapshot[i + 40] = "Unavailable"
            snapshot[i + 60] = ""
            snapshot[i + 80] = ""
        Else
            snapshot[i] = controller.GetMenuSlotName(i)
            snapshot[i + 20] = controller.GetMenuSlotState(i)
            snapshot[i + 40] = controller.GetMenuSlotRace(i)
            snapshot[i + 60] = controller.GetMenuSlotSocial(i)
            snapshot[i + 80] = controller.GetMenuSlotBehaviour(i)
        EndIf
        i += 1
    EndWhile
    Return snapshot
EndFunction

; 0.7.23: called by the DLL when the menu closes, once per NPC whose behaviour was edited.
String Function RecordBehaviour(Int index, Int protection, Int aggression, Int confidence, Int morality, Int assistance, Bool personalitySet) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return Notify("Actor Builder controller unavailable: behaviour changes were not recorded.")
    EndIf
    String result = controller.RecordMenuSlotBehaviour(index, protection, aggression, confidence, morality, assistance, personalitySet)
    If protection > 0
        Return Notify(result)
    EndIf
    Return result
EndFunction

String Function ReviveSlot(Int index) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ReviveMenuSlot(index))
EndFunction

; Called by the DLL on every save load: NPCB's essential/protected alias choices back in place.
String Function RestoreBehaviourOnLoad() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    Return controller.RestoreMenuSlotBehaviour()
EndFunction

String Function ChangeClass(Int index, String classKey) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ChangeMenuSlotClass(index, classKey))
EndFunction

; Called by the DLL on every save load, after it put the 20 original classes back.
String Function RestoreClassesOnLoad() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    Return controller.RestoreMenuSlotClasses()
EndFunction

; Called by the DLL when the player levels up (NPCB levels follow the player's).
String Function SyncClassStats() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    Return controller.SyncMenuSlotClassStats()
EndFunction

String Function ChangeCombatStyle(Int index, String styleKey) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ChangeMenuSlotCombatStyle(index, styleKey))
EndFunction

; Called by the DLL on every save load, after it put the 20 original combat styles back.
String Function RestoreCombatStylesOnLoad() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    Return controller.RestoreMenuSlotCombatStyles()
EndFunction

; Called by the DLL on every save load, after it put the 20 original voices back.
String Function RestoreVoicesOnLoad() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    Return controller.RestoreMenuSlotVoices()
EndFunction

String Function ChangeRaceKeepFace(Int index, String raceKey) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ChangeMenuSlotRace(index, raceKey, True))
EndFunction

; 0.7.10: results also appear top-left in game, so a refusal is never silent.
; 0.7.28: changes made with the PrismaUI menu open, called by the DLL one at a time after the menu closed.
; kind 1 rename (text = name), 2 follower & relationship (follower, marriage, rank), 3 voice, 4 combat style,
; 5 class (text = catalog key). Voice, combat style and class are already on the NPC (the DLL set them with the
; menu open): this records them and shows a message only if that failed. The controller refuses while it is busy
; (behaviour records run at the same moment) or a menu is open: wait and retry, at most about 10 seconds.
String Function AfterMenu(Int kind, Int index, String text, Bool follower, Bool marriage, Int rank) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return Notify("controller unavailable: a change made in the menu was not saved.")
    EndIf
    String result = AfterMenuOnce(controller, kind, index, text, follower, marriage, rank)
    Int tries = 0
    While StringUtil.Find(result, "busy or a menu is open") >= 0 && tries < 100
        Utility.Wait(0.1)
        tries += 1
        result = AfterMenuOnce(controller, kind, index, text, follower, marriage, rank)
    EndWhile
    If kind <= 2 || kind == 6
        Return Notify(result)
    EndIf
    String expected = "Class set to "
    If kind == 3
        expected = "Voice set to "
    ElseIf kind == 4
        expected = "Combat style set to "
    EndIf
    ; 0.3.73 (item 130): a child voice that took marriage or Lover away says so.
    If StringUtil.Find(result, expected) != 0 || StringUtil.Find(result, "could NOT") >= 0 || StringUtil.Find(result, "With a child voice:") >= 0
        Return Notify(result)
    EndIf
    Return result
EndFunction

String Function AfterMenuOnce(NPCBPoolController controller, Int kind, Int index, String text, Bool follower, Bool marriage, Int rank) Global
    If kind == 1
        Return controller.RenameMenuSlot(index, text)
    ElseIf kind == 2
        Return controller.SetMenuSlotSocial(index, follower, marriage, rank)
    ElseIf kind == 3
        Return controller.ChangeMenuSlotVoice(index, text)
    ElseIf kind == 4
        Return controller.ChangeMenuSlotCombatStyle(index, text)
    ElseIf kind == 5
        Return controller.ChangeMenuSlotClass(index, text)
    ElseIf kind == 6
        Return controller.SaveMenuSlotPreset(index, text)
    EndIf
    Return "Unknown menu change. Nothing changed."
EndFunction

; 0.7.41: Load NPC (queued like a race change; runs after the menu closes).
String Function LoadPreset(Int index, String presetId) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return Notify("controller unavailable: the preset was not loaded.")
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.LoadMenuSlotPreset(index, presetId))
EndFunction

; 0.3.38 (menu 0.7.47): the top-left message only. Every caller's answer goes back to the DLL, which logs it once in
; the notification log, naming the NPC (logging it here too was why the log had a 5-second duplicate filter).
String Function Notify(String result) Global
    ; 0.3.46: shown by the DLL, which puts the right spelling of names back (Papyrus strings take the game string
    ; table's casing: "delphine", "IMPERIAL"). Was Debug.Notification("Actor Builder: " + result).
    NPCBAppearance.ShowNotification("Actor Builder: " + result)
    Return result
EndFunction

; Versioned accessor keeps the original 40-string API for old menu packages.
String[] Function GetRosterV2() Global
    String[] snapshot = New String[60]
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    Int i = 0
    While i < 20
        If controller == None
            snapshot[i] = "Unavailable"
            snapshot[i + 20] = "Unavailable"
            snapshot[i + 40] = "Unavailable"
        Else
            snapshot[i] = controller.GetMenuSlotName(i)
            snapshot[i + 20] = controller.GetMenuSlotState(i)
            snapshot[i + 40] = controller.GetMenuSlotRace(i)
        EndIf
        i += 1
    EndWhile
    Return snapshot
EndFunction

String Function RenameSlot(Int index, String newName) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return controller.RenameMenuSlot(index, newName)
EndFunction

; On-demand entry points only. No quest, alias, registrations or update loop.
Int Function GetStatus() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return 6
    EndIf
    Return controller.GetInitializationStatus()
EndFunction

; Fixed-size native Papyrus array: names[0..19], lifecycle labels[20..39].
; No encoding/parser, external storage or per-slot native call required.
String[] Function GetRoster() Global
    String[] snapshot = New String[40]
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    Int i = 0
    While i < 20
        If controller == None
            snapshot[i] = "Unavailable"
            snapshot[i + 20] = "Unavailable"
        Else
            snapshot[i] = controller.GetMenuSlotName(i)
            snapshot[i + 20] = controller.GetMenuSlotState(i)
        EndIf
        i += 1
    EndWhile
    Return snapshot
EndFunction

; 0.3.54 (menu 0.7.91, follower front door step 2): the controller listens for SeverActions' follower event and hands
; each one to the DLL's router (FollowerChatEvent is native, registered by NPCBMenu.dll 0.7.91 or later).
Bool Function ListenToFollowerChat() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return False
    EndIf
    Return controller.ListenToFollowerChat()
EndFunction

Function FollowerChatEvent(Form akActor, String asVerb) Global Native

; 0.3.60 (menu 0.7.107): the DLL's follower check. adopt False: "" when the slot is in order, else the state Actor Builder
; wrongly counts for an NPC out in the world ("Backstage" / "Retired"). adopt True: count that NPC deployed (see
; NPCBPoolController.AdoptStraySlot); "" when there was nothing to do.
String Function StraySlot(Int index, Bool adopt) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return ""
    EndIf
    If adopt
        Return controller.AdoptStraySlot(index)
    EndIf
    Return controller.StrayState(index)
EndFunction

Int Function Initialize() Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return 6
    EndIf
    Return controller.InitializeFromMenu()
EndFunction

String Function RunSlotAction(Int index, Int actionCode) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.RunMenuSlotAction(index, actionCode))
EndFunction
; 1.0.1-test7 child Actors (route C): people = "Nord" / "Imperial" / "Redguard" / "Breton", or "" = back to its race.
String Function ChangeChildRace(Int index, String people) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ChangeMenuSlotChildRace(index, people))
EndFunction
; 1.2.1-test1 (roadmap 167): the Reset Clothes button (menu action 14, AI hook resetclothes): Actor Builder's child
; outfit again, once.
String Function ResetChildClothes(Int index) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    Return Notify(controller.ResetChildClothes(index))
EndFunction
; 1.2.1-test1 (roadmap 167): the DLL's clothes-token watch (TESContainerChangedEvent) found a token handed to a child
; Actor and its outfit. No message when nothing changed (a token the child no longer has, an adult, ...).
String Function WearClothesToken(Int index, Form token, Form chosen) Global
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None
        Return "Actor Builder controller unavailable."
    EndIf
    controller.WaitWhileBusy()
    String result = controller.WearClothesToken(index, token as MiscObject, chosen as Outfit)
    If result != ""
        Return Notify(result)
    EndIf
    Return result
EndFunction
