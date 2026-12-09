Scriptname NPCB_Router Hidden
{Actor Builder 0.3.32-voices (menu 0.7.88-front-door): Actor Builder's one router for Recruit / Wait / Follow / Dismiss.
 Command is native (NPCBMenu.dll 0.7.88 or later): the DLL decides who leads the NPC right now and calls Simple Follower
 Framework or the vanilla follower quest by name, checks that it took effect and logs "[NPCB FOLLOW]" lines in
 NPCBMenu.log. It returns False when the DLL can't take the command (an older DLL leaves it unbound: Papyrus logs an
 error and the caller falls back to its old code). See docs/RESEARCH-ONE-PLACE-TO-RECRUIT.md option E, step 1.}

Bool Function Command(Actor akNpc, String asCommand) Global Native

; The router's direct dismissal, for a follower no framework Actor Builder can call seats (vanilla's own clean-up steps).
Function DismissDirect(Actor akNpc) Global
    If akNpc == None
        Return
    EndIf
    Faction dismissed = Game.GetFormFromFile(0x0005C84C, "Skyrim.esm") as Faction ; DismissedFollowerFaction
    Faction hireling = Game.GetFormFromFile(0x000BD738, "Skyrim.esm") as Faction ; CurrentHireling
    Form bow = Game.GetFormFromFile(0x0010E2DD, "Skyrim.esm") ; FollowerHuntingBow
    Form arrows = Game.GetFormFromFile(0x0010E2DE, "Skyrim.esm") ; FollowerIronArrow
    akNpc.StopCombatAlarm()
    If dismissed != None
        akNpc.AddToFaction(dismissed)
    EndIf
    akNpc.SetPlayerTeammate(False)
    If hireling != None
        akNpc.RemoveFromFaction(hireling)
    EndIf
    akNpc.SetActorValue("WaitingForPlayer", 0.0)
    If bow != None && akNpc.GetItemCount(bow) > 0
        akNpc.RemoveItem(bow, akNpc.GetItemCount(bow), True)
    EndIf
    If arrows != None && akNpc.GetItemCount(arrows) > 0
        akNpc.RemoveItem(arrows, akNpc.GetItemCount(arrows), True)
    EndIf
    akNpc.EvaluatePackage()
    Debug.Trace("[NPCB dialogue] router: dismissed " + akNpc.GetDisplayName() + " directly; still a teammate=" + akNpc.IsPlayerTeammate())
EndFunction
