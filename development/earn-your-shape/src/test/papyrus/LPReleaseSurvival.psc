Scriptname LPReleaseSurvival Hidden

; Read-only observations of Bethesda's globals in a disposable SE scenario.
Float Function Enabled() Global
    GlobalVariable mode = Game.GetFormFromFile(0x826, "ccQDRSSE001-SurvivalMode.esl") as GlobalVariable
    If !mode
        Return -1.0
    EndIf
    Return mode.GetValue()
EndFunction

Float Function Hunger() Global
    GlobalVariable need = Game.GetFormFromFile(0x81A, "ccQDRSSE001-SurvivalMode.esl") as GlobalVariable
    If !need
        Return -1.0
    EndIf
    Return need.GetValue()
EndFunction

Bool Function Delegated() Global
    Return Enabled() == 1.0 && LivingPhysique.GetNutritionSource() == "survival"
EndFunction
