Scriptname LivingPhysiqueMCM extends SKI_ConfigBase

; The sentinel leaves JSON (including legacy auto) authoritative until selection.
Int _selectedMode = -1
Int _modeOption
String[] _choices
Int _requestSerial = 0
Bool _restorePending = False
Bool _menuOpen = False

Int Function GetVersion()
    Return 3
EndFunction

Function RefreshTitle()
    ModName = "Earn Your Shape"
EndFunction

Event OnConfigInit()
    RefreshTitle()
    Pages = New String[1]
    Pages[0] = "General"
    InitializeChoices()
EndEvent

Function InitializeChoices()
    _choices = New String[3]
    _choices[0] = "Muscle only"
    _choices[1] = "Muscle and body fat"
    _choices[2] = "Muscle and body fat (Survival)"
EndFunction

Event OnGameReload()
    ; Invalidate any confirmation suspended across a load.
    _requestSerial += 1
    _restorePending = False
    _menuOpen = False
    ; ModName can be restored from a save created before the rename.
    RefreshTitle()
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

String Function CurrentModeLabel()
    Return ModeLabel(LivingPhysique.GetNutritionMode())
EndFunction

Function RequestMode(Int wanted)
    _requestSerial += 1
    Int serial = _requestSerial
    If LivingPhysique.SetNutritionMode(wanted)
        ; This is one menu-time readback, not a retry or a task-completion fence.
        Utility.WaitMenuMode(0.1)
        If serial != _requestSerial
            Return
        EndIf
        Int actual = LivingPhysique.GetNutritionMode()
        If actual == wanted
            _selectedMode = wanted
        Else
            Debug.Notification(ModName + ": mode change unconfirmed. Current mode: " + ModeLabel(actual))
        EndIf
    Else
        Debug.Notification(ModName + ": mode request could not be queued.")
    EndIf
    If _menuOpen
        ForcePageReset()
    EndIf
EndFunction

Event OnPageReset(String page)
    InitializeChoices()
    SetCursorFillMode(TOP_TO_BOTTOM)
    _modeOption = AddMenuOption("Mode", CurrentModeLabel())
EndEvent

Event OnOptionMenuOpen(Int option)
    If option == _modeOption
        Int current = LivingPhysique.GetNutritionMode()
        If current < 0 || current > 2
            ; Highlight resolves legacy auto without selecting or rewriting it.
            current = 1
            If LivingPhysique.GetNutritionSource() == "survival"
                current = 2
            EndIf
        EndIf
        SetMenuDialogOptions(_choices)
        SetMenuDialogStartIndex(current)
        SetMenuDialogDefaultIndex(0)
    EndIf
EndEvent

Event OnOptionMenuAccept(Int option, Int index)
    If option == _modeOption && index >= 0 && index <= 2
        _restorePending = False
        RequestMode(index)
    EndIf
EndEvent

Event OnOptionDefault(Int option)
    If option == _modeOption
        _requestSerial += 1
        _restorePending = False
        _selectedMode = -1
        LivingPhysique.ReloadConfiguration()
        Utility.WaitMenuMode(0.1)
        If _menuOpen
            ForcePageReset()
        EndIf
    EndIf
EndEvent

Event OnOptionHighlight(Int option)
    If option == _modeOption
        SetInfoText("Food helps maintain muscle in both body fat modes. Enable Bethesda Survival Mode to use its hunger. Default reloads your installed settings.")
    EndIf
EndEvent
