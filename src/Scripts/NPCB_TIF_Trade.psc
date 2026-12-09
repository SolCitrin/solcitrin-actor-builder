Scriptname NPCB_TIF_Trade Extends TopicInfo Hidden
{Actor Builder 0.3.29-voices: "I need to trade some things with you." (vanilla TIF__000E26F6: OpenInventory).
 0.3.29 (0.3.28 test, 2026-11-23: the lines showed but did nothing): the action runs at the START
 of the answer (OnBegin), not at its end. An answer with no sound file may end without the game's end-of-line call
 (the test game had no silent-voice helper), and at the start the NPC is still the one in the dialogue window,
 which Simple Follower Framework uses to find the follower. Each run is logged: "[NPCB dialogue] ...".}

Function Fragment_0(ObjectReference akSpeakerRef)
    Actor akSpeaker = akSpeakerRef as Actor
    Debug.Trace("[NPCB dialogue] trade: " + akSpeaker.GetDisplayName() + " (" + akSpeaker.GetFormID() + ")")
    akSpeaker.OpenInventory() ; like vanilla, with the dialogue window still open (this line doesn't end the conversation)
EndFunction
