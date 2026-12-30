"""Exercise the real LP options with a single registered MCM in the private SE profile."""

JOURNAL = "Journal Menu"
PANEL = "_root.ConfigPanelFader.configPanel."
LIST = "contentHolder.modListPanel."
OPTIONS = "contentHolder.optionsPanel.optionsList."
LABELS = ("Muscle only", "Muscle and body fat", "Muscle and body fat (Survival)")


def get(q, name, field, expected):
    q.step(name, "gfx", dict(menu=JOURNAL, op="get", depth=3, limit=128, path=PANEL + field),
           {"ok": True, "truncated": False, **expected})


def call(field, *args):
    return dict(op="call", path=PANEL + field, args=list(args))


def select(field, index=0):
    return dict(op="set", path=PANEL + field + "selectedIndex", value=index)


def batch(q, name, *operations):
    q.step(name, "gfx", dict(menu=JOURNAL, op="batch", ops=list(operations)))


SCOPES = ("Player only", "Player and followers", "Player and all NPCs")
# SkyUI fills the left column first in TOP_TO_BOTTOM mode.
SCOPE_ROW = 2
TRAVEL_ROW = 4
TRAVEL_RATES = (0, 25, 50, 100)
TRAVEL_LABELS = tuple(f"{value}%" for value in TRAVEL_RATES)


def verify(q, label, index, scope):
    q.call(label + " native mode", "LivingPhysique", "GetNutritionMode", [], index)
    q.call(label + " native scope", "LivingPhysique", "GetActorScope", [], scope)
    get(q, label + " rendered label", OPTIONS + "entryList", {
        "value.0.text": "Mode", "value.0.optionType": 5, "value.0.strValue": LABELS[index],
        f"value.{SCOPE_ROW}.text": "Applies to", f"value.{SCOPE_ROW}.optionType": 5,
        f"value.{SCOPE_ROW}.strValue": SCOPES[scope],
    })


def page(q, initial, choices, *, scope=0, scopes=(), photos=False, travel=None, rates=(), inspect_pages=None):
    captured = set()

    def photograph(key):
        if photos and key not in captured:
            captured.add(key)
            q.wait(f"LP-photo-{q.label}-{key}", 3.5)

    q.step("Open journal", "menu", dict(action="open", name=JOURNAL))
    q.step("Journal active", "menu", dict(action="list"), {"openMenus": {"contains": JOURNAL}}, poll=True)
    q.wait("journal animation", .6)
    get(q, "Earn Your Shape registered", LIST + "modListFader.list.entryList",
        {"value.0.modIndex": 0, "value.0.modName": "Earn Your Shape", "value.0.enabled": True})
    # The journal moves the configuration panel to the front and gives it focus.
    # Calling the panel's startPage directly leaves the journal covering it.
    q.step("Open MCM", "gfx", dict(menu=JOURNAL, op="call",
                                  path="_root.QuestJournalFader.Menu_mc.ConfigPanelOpen", args=[]))
    q.wait("MCM", .75)
    batch(q, "Choose registered mod", select(LIST + "modListFader.list."),
          call("selectMod", dict(align="right", clipIndex=0, enabled=True, itemIndex=0,
                                 modIndex=0, modName="Earn Your Shape", text="Earn Your Shape")))
    q.wait("page registration", .75)
    get(q, "General available", LIST + "subListFader.list.entryList",
        {"value.0.pageName": "General", "value.0.pageIndex": 0})
    get(q, "Panel ready", "_state", {"value": 0})
    batch(q, "Choose General", select(LIST + "subListFader.list."),
          call("selectPage", dict(pageIndex=0, pageName="General", itemIndex=0, text="General", enabled=True)))
    q.wait("page contents", .75)
    verify(q, "Open menu", initial, scope)
    get(q, "Options visible", OPTIONS + "_visible", {"value": True})
    photograph("general")

    def change(row, labels, index):
        get(q, "Ready before choice", "_state", {"value": 0})
        control, check, prefix = {
            0: ("Mode", "Three displayed choices", "mode-"),
            SCOPE_ROW: ("Applies to", "Three displayed scopes", "scope-"),
            TRAVEL_ROW: ("Fast travel inactivity", "Four displayed travel rates", "travel-"),
        }[row]
        batch(q, "Select " + control,
              select(OPTIONS, row), call("selectOption", row))
        q.wait("menu choices", .6)
        get(q, check, "dialog.menuList.entryList", {
            **{f"value.{i}.text": text for i, text in enumerate(labels)},
            **{f"value.{i}.itemIndex": i for i in range(len(labels))},
        })
        highlight = (call("dialog.setActiveMenuIndex", index), select("dialog.menuList.", index))
        key = prefix + str(index + 1)
        if photos and key not in captured:
            batch(q, "Highlight " + labels[index], *highlight)
            q.wait("highlight animation", .45)
            get(q, "Highlighted " + labels[index], "dialog.menuList.selectedIndex", {"value": index})
            photograph(key)
            highlight = ()
        batch(q, "Accept " + labels[index], *highlight, call("dialog.onExitPress"))
        q.wait("setting application", 1.2)

    for index in choices:
        change(0, LABELS, index)
        initial = index
        verify(q, "After choice", initial, scope)
        if initial == 2:
            photograph("general-survival")
    for index in scopes:
        change(SCOPE_ROW, SCOPES, index)
        scope = index
        verify(q, "After scope", initial, scope)
        if scope == 2:
            photograph("general-all")
    def check_rate(value):
        q.call(f"Native travel rate {value}%", "LivingPhysique", "GetTravelInactivityPercent", [], value)
        get(q, f"Rendered travel rate {value}%", OPTIONS + "entryList", {
            f"value.{TRAVEL_ROW}.text": "Fast travel inactivity", f"value.{TRAVEL_ROW}.optionType": 5,
            f"value.{TRAVEL_ROW}.strValue": f"{value}%",
        })

    if travel is not None:
        check_rate(travel)
    for value in rates:
        change(TRAVEL_ROW, TRAVEL_LABELS, TRAVEL_RATES.index(value))
        check_rate(value)
    if choices or scopes or rates:
        photograph("general-applied")
    if inspect_pages:
        inspect_pages(q)
    q.step("Close configuration", "menu", dict(action="close", name=JOURNAL))
    q.wait("gameplay", .5)
    q.call("Journal closed", "UI", "IsMenuOpen", [JOURNAL], False)


def round_trip(q):
    q.wait("SkyUI registration", 4.)
    page(q, 0, (0, 1, 2, 1))
    q.await_value("Confirmed nutrition mode", "Source", "standalone")
    q.save_and_reload("mcm")
    q.await_value("Loaded mode test", "Tracked", True)
    page(q, 1, (0,))
    q.await_value("Muscle only restored through MCM", "Source", "off")
