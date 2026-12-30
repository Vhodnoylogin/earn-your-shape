"""Exercise SkyUI slider input and persistence without calling balance setters."""
import json
import sys
from pathlib import Path

from skyui import LIST, OPTIONS, batch, call, get, page, select
from steps import Sequence


def scenario(vr):
    q = Sequence("vr" if vr else "se")
    cell = "RealmLorkhan" if vr else "QASmoke"
    q.step("Player ready", "inspect", {"kind": "scene"},
           {"playerLoaded": True, "cell.editorId": cell})
    if vr:
        q.step("Devices", "input", {"device": "vrTrackedSet", "action": "observe"},
               {f"frame.{d}.valid": True for d in ("hmd", "left", "right")})
    else:
        q.save_and_reload("initial")
    q.await_value("Tracked player", "Tracked", True)
    q.wait("Registration", 5.)
    defaults = [100] * 10
    custom = defaults.copy()

    def pause():
        q.wait("Render", 1.6 if vr else 1.2)

    def check(preset, values):
        get(q, "Check " + preset, OPTIONS + "entryList", {
            "value.0.strValue": {"contains": preset[1:]},
            **{f"value.{i+2}.numValue": v for i, v in enumerate(values)}})

    def enter():
        batch(q, "Balance", select(LIST + "subListFader.list.", 2),
              call("selectPage", dict(pageIndex=2, pageName="Balance", itemIndex=2,
                                      text="Balance", enabled=True)))
        pause()

    def choose(row):
        batch(q, f"Open row {row}", select(OPTIONS, row), call("selectOption", row))
        pause()

    def edit(i, steps, action="Accept"):
        choose(i + 2)
        slider = "dialog.sliderPanel.slider."
        for prop, val in (("minimum", 0), ("maximum", 200), ("snapInterval", 5),
                          ("value", custom[i])):
            get(q, "Slider " + prop, slider + prop, {"value": val})
        nav = "right" if steps > 0 else "left"
        batch(q, "Move thumb", *[call(slider + "handleInput", dict(value="keyDown", navEquivalent=nav))
                                 for _ in range(abs(steps))])
        val = custom[i] + 5 * steps
        get(q, "Changed dialog value", "dialog.sliderValue", {"value": val})
        if action == "Default":
            batch(q, "Use default", call("dialog.onDefaultPress"))
            val = 100
            get(q, "Default value", "dialog.sliderValue", {"value": val})
            action = "Accept"
        batch(q, action, call("dialog.on" + action + "Press"))
        pause()
        if action == "Accept":
            custom[i] = val
        check("Custom", custom)

    def exercise(seq):
        enter()
        check("Balanced", defaults)
        for i in range(10):
            edit(i, (i // 2 + 1) * (-1 if i % 2 else 1))
        edit(0, 1, "Cancel")
        edit(1, 1, "Default")
        choose(0)
        batch(q, "Balanced", call("dialog.setActiveMenuIndex", 1),
              select("dialog.menuList.", 1), call("dialog.onExitPress"))
        pause()
        check("Balanced", defaults)
        choose(0)
        batch(q, "Recall custom", call("dialog.setActiveMenuIndex", 3),
              select("dialog.menuList.", 3), call("dialog.onExitPress"))
        pause()
        check("Custom", custom)

    def restored(seq):
        enter()
        check("Custom", custom)
        choose(1)
        check("Balanced", defaults)

    page(q, 0, (), inspect_pages=exercise)
    q.save_and_reload("sliders", cell=cell)
    q.await_value("Restored player", "Tracked", True)
    page(q, 0, (), inspect_pages=restored)
    result = dict(schemaVersion=1, requireSaveCustody=True, cell=cell, steps=q.steps,
                  name="EYS SkyUI slider inputs " + q.label)
    if vr:
        result["startMode"] = "new-game"
        for row in q.steps:
            if row["args"].get("function") == "Settle":
                args = row["args"]["args"]
                args[0] = max(1.6, args[0])
    return result


if __name__ == "__main__":
    Path(sys.argv[1]).write_text(json.dumps(scenario("--vr" in sys.argv), indent=2), encoding="utf8")
