Scriptname LPOBodyRead Hidden

; Disposable test helper, never included in the FOMOD. All reads are of the
; same actor. No preset, morph, inventory or simulation writes happen here.
Int Function Torso(Actor subject) Global
    Form item = subject.GetWornForm(0x00000004)
    If item
        Return item.GetFormID()
    EndIf
    Return 0
EndFunction

String Function Regions(Actor subject) Global
    String result = "LP"
    Int index = 0
    While index < 6
        result += "|" + LivingPhysique.GetConditionFor(subject, index)
        index += 1
    EndWhile
    Return result
EndFunction

String Function Contributions(Actor subject, String channel) Global
    Float training = NiOverride.GetBodyMorph(subject, channel, "LivingPhysique.Morphs")
    Float preset = NiOverride.GetBodyMorph(subject, channel, "OBody")
    Float refit = NiOverride.GetBodyMorph(subject, channel, "OClothe")
    Return channel + "|" + training + "|" + preset + "|" + refit
EndFunction
