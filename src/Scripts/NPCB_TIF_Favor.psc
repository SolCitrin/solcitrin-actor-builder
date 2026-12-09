Scriptname NPCB_TIF_Favor Extends TopicInfo Hidden
{Actor Builder 0.3.30-voices: "I need you to do something." (command mode; vanilla TIF__000E1567: SetDoingFavor at the end).
 0.3.29 waited in OnUpdate for the dialogue window to close: that never fired on a topic-info script (0.3.29 test,
 2026-11-24, seven "do something" lines, no command mode). Now command mode is set at the START of the answer
 (Fragment_0, OnBegin) and again at its END (Fragment_1, OnEnd) if it isn't on yet. Each step is logged: "[NPCB dialogue] ...".}

Function Fragment_0(ObjectReference akSpeakerRef)
    Actor akSpeaker = akSpeakerRef as Actor
    Debug.Trace("[NPCB dialogue] do something: " + akSpeaker.GetDisplayName() + " (" + akSpeaker.GetFormID() + ")")
    akSpeaker.SetDoingFavor()
    Debug.Trace("[NPCB dialogue] do something (start of answer): command mode=" + akSpeaker.IsDoingFavor())
EndFunction

Function Fragment_1(ObjectReference akSpeakerRef)
    Actor akSpeaker = akSpeakerRef as Actor
    If !akSpeaker.IsDoingFavor()
        akSpeaker.SetDoingFavor()
    EndIf
    Debug.Trace("[NPCB dialogue] do something (end of answer): command mode=" + akSpeaker.IsDoingFavor())
EndFunction
