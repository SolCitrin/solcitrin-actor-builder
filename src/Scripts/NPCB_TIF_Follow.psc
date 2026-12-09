Scriptname NPCB_TIF_Follow Extends TopicInfo Hidden
{Actor Builder 0.3.29-voices: "Follow me." after waiting (vanilla TIF__000E26F2 body, through a property).
 0.3.29 (0.3.28 test, 2026-11-23: the lines showed but did nothing): the action runs at the START
 of the answer (OnBegin), not at its end. An answer with no sound file may end without the game's end-of-line call
 (the test game had no silent-voice helper), and at the start the NPC is still the one in the dialogue window,
 which Simple Follower Framework uses to find the follower. Each run is logged: "[NPCB dialogue] ...".
 0.3.32 (menu 0.7.88-front-door): the line goes to Actor Builder's router (NPCB_Router.Command, in NPCBMenu.dll), which
 decides who leads this NPC right now and calls Simple Follower Framework or the vanilla follower quest only when that
 one seats this NPC (the wrong-follower fix), checks it took effect and logs "[NPCB FOLLOW]" in NPCBMenu.log. With an
 older DLL the call returns False and the old code below runs.}

Quest Property pDialogueFollower Auto

Function Fragment_0(ObjectReference akSpeakerRef)
    Actor akSpeaker = akSpeakerRef as Actor
    Debug.Trace("[NPCB dialogue] follow: " + akSpeaker.GetDisplayName() + " (" + akSpeaker.GetFormID() + ")")
    If NPCB_Router.Command(akSpeaker, "follow")
        Return ; the router logs the rest
    EndIf
    Debug.Trace("[NPCB dialogue] router unavailable (NPCBMenu.dll older than 0.7.88?): old code")
    (pDialogueFollower as DialogueFollowerScript).FollowerFollow()
    If akSpeaker.GetActorValue("WaitingForPlayer") != 0.0
        akSpeaker.SetActorValue("WaitingForPlayer", 0.0)
        akSpeaker.EvaluatePackage()
        Debug.Trace("[NPCB dialogue] follow set directly (not a Simple Follower Framework follower)")
    EndIf
EndFunction
