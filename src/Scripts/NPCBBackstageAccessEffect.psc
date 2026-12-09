Scriptname NPCBBackstageAccessEffect extends ActiveMagicEffect

Event OnEffectStart(Actor target, Actor caster)
    If caster != Game.GetPlayer()
        Return
    EndIf
    NPCBPoolController controller = Game.GetFormFromFile(0xA00, "NPCBuilder.esp") as NPCBPoolController
    If controller == None || !controller.IsRunning()
        Debug.MessageBox("Actor Builder: start NPCBPoolQuest before using Backstage Access.")
        Return
    EndIf
    controller.ToggleBackstageAccess()
EndEvent