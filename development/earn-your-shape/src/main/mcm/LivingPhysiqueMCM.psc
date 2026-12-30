Scriptname LivingPhysiqueMCM extends SKI_ConfigBase

; The sentinel leaves JSON (including legacy auto) authoritative until selection.
Int _selectedMode = -1
Int _modeOption
Int _scopeOption
String[] _scopeChoices
String[] _choices
Int _requestSerial = 0
Bool _restorePending = False
Bool _menuOpen = False
Int _travelOption
Int[] _travelRates
String[] _travelChoices

Int Function GetVersion()
    Return 6
EndFunction

Function RefreshTitle()
    ModName = "Earn Your Shape"
EndFunction

Event OnConfigInit()
    RefreshTitle()
    SetupPages()
    InitializeChoices()
EndEvent

Function InitializeChoices()
    _choices = New String[3]
    _choices[0] = "Muscle only"
    _choices[1] = "Muscle and body fat"
    _choices[2] = "Muscle and body fat (Survival)"
    _scopeChoices = New String[3]
    _scopeChoices[0] = "Player only"
    _scopeChoices[1] = "Player and followers"
    _scopeChoices[2] = "Player and all NPCs"
    _travelRates = New Int[4]
    _travelRates[0] = 0
    _travelRates[1] = 25
    _travelRates[2] = 50
    _travelRates[3] = 100
    _travelChoices = New String[4]
    Int i = 0
    While i < _travelRates.Length
        _travelChoices[i] = _travelRates[i] + "%"
        i += 1
    EndWhile
EndFunction

Event OnGameReload()
    ; Invalidate any confirmation suspended across a load.
    _requestSerial += 1
    _restorePending = False
    _menuOpen = False
    ; ModName can be restored from a save created before the rename.
    RefreshTitle()
    SetupPages()
    Parent.OnGameReload()
    If _selectedMode >= 0 && _selectedMode <= 2
        ; Only a legacy save without native mode state can use this request.
        _restorePending = True
        RegisterForSingleUpdate(1.0)
    EndIf
EndEvent

Event OnUpdate()
    If _restorePending
        _restorePending = False
        LivingPhysique.RestoreLegacyNutritionMode(_selectedMode)
    EndIf
EndEvent

Event OnConfigOpen()
    _menuOpen = True
EndEvent

Event OnConfigClose()
    _menuOpen = False
EndEvent

String Function ModeLabel(Int current)
    If current >= 0 && current <= 2
        Return _choices[current]
    ElseIf current == 3
        Return "Automatic"
    EndIf
    Return "Unavailable"
EndFunction

String Function ScopeLabel(Int current)
    If current >= 0 && current <= 2
        Return _scopeChoices[current]
    ElseIf current == 3
        Return "Custom (settings.json)"
    EndIf
    Return "Unavailable"
EndFunction

Function RequestChoice(Int option, Int wanted, Bool reset = False)
    _requestSerial += 1
    Int serial = _requestSerial
    Bool accepted = False
    If option == _travelOption
        If reset
            accepted = LivingPhysique.ResetTravelInactivityPercent()
        Else
            accepted = LivingPhysique.SetTravelInactivityPercent(_travelRates[wanted])
        EndIf
    ElseIf option == _scopeOption
        If reset
            accepted = LivingPhysique.ResetActorScope()
        Else
            accepted = LivingPhysique.SetActorScope(wanted)
        EndIf
    ElseIf option == _modeOption
        _restorePending = False
        If reset
            accepted = LivingPhysique.ResetNutritionMode()
        Else
            accepted = LivingPhysique.SetNutritionMode(wanted)
        EndIf
    EndIf
    If accepted
        ; A queued request is not confirmation. Always display applied values.
        Utility.WaitMenuMode(0.1)
        If serial != _requestSerial
            Return
        EndIf
        If option == _travelOption
            Int rate = LivingPhysique.GetTravelInactivityPercent()
            If !reset && rate != _travelRates[wanted]
                Debug.Notification(ModName + ": fast travel inactivity: " + rate + "%")
            EndIf
        ElseIf option == _scopeOption
            Int scope = LivingPhysique.GetActorScope()
            If !reset && scope != wanted
                Debug.Notification(ModName + ": current scope: " + ScopeLabel(scope))
            EndIf
        Else
            Int actual = LivingPhysique.GetNutritionMode()
            If reset
                _selectedMode = -1
            ElseIf actual == wanted
                _selectedMode = wanted
            Else
                Debug.Notification(ModName + ": current mode: " + ModeLabel(actual))
            EndIf
        EndIf
    Else
        Debug.Notification(ModName + ": setting could not be queued.")
    EndIf
    If _menuOpen
        ForcePageReset()
    EndIf
EndFunction

Function SetupPages()
    Pages = New String[2]
    Pages[0] = "General"
    Pages[1] = "Condition"
EndFunction

Function ShowCondition()
    String[] data = LivingPhysique.GetConditionPage()
    If !data || data.Length < 33
        If data && data.Length == 1
            AddHeaderOption(data[0])
        Else
            AddHeaderOption("Waiting for player data")
        EndIf
        Return
    EndIf
    String[] zones = New String[6]
    zones[0] = "Arms"
    zones[1] = "Shoulders"
    zones[2] = "Chest"
    zones[3] = "Core"
    zones[4] = "Back"
    zones[5] = "Legs"
    SetCursorFillMode(LEFT_TO_RIGHT)
    AddTextOption("Nutrition", data[0])
    AddTextOption("Reserve / 24h", data[1])
    AddTextOption("Fed gain factor", data[2])
    AddTextOption("--", "No history")
    Int i = 0
    While i < 6
        SetCursorPosition(4 + (i / 2) * 12 + (i % 2))
        SetCursorFillMode(TOP_TO_BOTTOM)
        Int k = 3 + i * 5
        AddHeaderOption(zones[i])
        AddTextOption("Form / 24h", data[k])
        AddTextOption("Load / cap", data[k + 1])
        AddTextOption("Trained", data[k + 2])
        AddTextOption("Grace left", data[k + 3])
        AddTextOption("Growth", data[k + 4])
        i += 1
    EndWhile
EndFunction

Event OnPageReset(String page)
    _modeOption = -1
    _scopeOption = -1
    _travelOption = -1
    If page == "Condition"
        ShowCondition()
        Return
    EndIf
    InitializeChoices()
    SetCursorFillMode(TOP_TO_BOTTOM)
    _modeOption = AddMenuOption("Mode", ModeLabel(LivingPhysique.GetNutritionMode()))
    _scopeOption = AddMenuOption("Applies to", ScopeLabel(LivingPhysique.GetActorScope()))
    _travelOption = AddMenuOption("Fast travel inactivity", LivingPhysique.GetTravelInactivityPercent() + "%")
EndEvent

Event OnOptionMenuOpen(Int option)
    Int current
    Int fallback = 0
    If option == _modeOption
        current = LivingPhysique.GetNutritionMode()
        If current < 0 || current > 2
            ; Highlight resolves legacy auto without selecting or rewriting it.
            current = 1
            If LivingPhysique.GetNutritionSource() == "survival"
                current = 2
            EndIf
        EndIf
        SetMenuDialogOptions(_choices)
    ElseIf option == _scopeOption
        current = LivingPhysique.GetActorScope()
        If current < 0 || current > 2
            current = 0
        EndIf
        SetMenuDialogOptions(_scopeChoices)
    ElseIf option == _travelOption
        current = _travelRates.Find(LivingPhysique.GetTravelInactivityPercent())
        fallback = 1
        If current < 0
            current = fallback
        EndIf
        SetMenuDialogOptions(_travelChoices)
    Else
        Return
    EndIf
    SetMenuDialogStartIndex(current)
    SetMenuDialogDefaultIndex(fallback)
EndEvent

Event OnOptionMenuAccept(Int option, Int index)
    If option == _travelOption && index >= 0 && index < _travelRates.Length
        RequestChoice(option, index)
    ElseIf (option == _modeOption || option == _scopeOption) && index >= 0 && index <= 2
        RequestChoice(option, index)
    EndIf
EndEvent

Event OnOptionDefault(Int option)
    If option == _modeOption || option == _scopeOption || option == _travelOption
        RequestChoice(option, 0, True)
    EndIf
EndEvent

Event OnOptionHighlight(Int option)
    If option == _modeOption
        SetInfoText("Food helps maintain muscle in both body fat modes. Enable Bethesda Survival Mode to use its hunger. Default restores the installed mode.")
    ElseIf option == _scopeOption
        SetInfoText("The player, current followers or all eligible NPCs train independently. Excluding an actor pauses progress and removes this mod's morphs. Default restores your installed scope.")
    ElseIf option == _travelOption
        SetInfoText("How much fast travel time counts as inactivity. On foot you also get light walking exercise. Riding gives no exercise. Hunger follows the full game clock.")
    EndIf
EndEvent
