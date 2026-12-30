"""Build a disposable SE SkyUI test. Run only through managed Autotest."""
import json
import argparse
from pathlib import Path
from skyui import LIST, OPTIONS, batch, call, get, page, select
from steps import Sequence


def inspect(q, preset, trained):
    def switch(index, title):
        batch(q, "Select " + title, select(LIST + "subListFader.list.", index),
              call("selectPage", dict(pageIndex=index, pageName=title, itemIndex=index,
                                      text=title, enabled=True)))
        q.wait(title + " rendered", 1.2)

    switch(1, "Condition")
    checks = {"value.0.text": "Nutrition", "value.1.text": "Reserve / 24h",
              "value.2.text": "Fed gain factor"}
    for i, name in enumerate(("Arms", "Shoulders", "Chest", "Core", "Back", "Legs")):
        row = 4 + i // 2 * 12 + i % 2
        # Papyrus interns strings case-insensitively. Skyrim can supply "chest".
        checks[f"value.{row}.text"] = {"contains": name[1:]}
        # Core receives 600 * .004 * .4 = .96 units. The other rows hit the cap.
        gain = "+5.6" if name == "Core" else "+5.8"
        checks[f"value.{row + 2}.strValue"] = (gain if trained else "+0.0") + " / --"
    get(q, "Six signed conditions", OPTIONS + "entryList", checks)
    q.wait("LP-photo-" + q.label + "-condition-" + str(len(q.steps)), 4.0)
    if trained:
        batch(q, "Show final group", select(OPTIONS, 39))
        q.wait("LP-photo-" + q.label + "-legs-" + str(len(q.steps)), 4.0)
    switch(2, "Balance")
    get(q, "Balance settings", OPTIONS + "entryList", {
        "value.0.strValue": {"contains": preset[1:]}, "value.1.text": "Reset all",
        **{f"value.{i}.numValue": 50 if trained and i == 2 else 100 for i in range(2, 12)},
        "value.2.text": "Muscle gain", "value.11.text": "NPC muscle rates"})
    q.wait("LP-photo-" + q.label + "-balance-" + str(len(q.steps)), 4.0)


def scenario(vr=False):
    q = Sequence("vr" if vr else "se")
    cell = "RealmLorkhan" if vr else "QASmoke"
    q.step("Initial world", "inspect", {"kind": "scene"},
           {"playerLoaded": True, "cell.editorId": cell})
    if vr:
        q.step("Virtual devices", "input", {"device": "vrTrackedSet", "action": "observe"},
               {f"frame.{device}.valid": True for device in ("hmd", "left", "right")})
    else:
        q.save_and_reload("initial")
    q.await_value("Tracked player", "Tracked", True)
    q.wait("MCM registration", 5.0)
    page(q, 0, (), inspect_pages=lambda seq: inspect(seq, "Balanced", False))

    def set_value(field, value):
        q.call(f"Set {field} to {value}", "LivingPhysique", "SetBalance", [field, value], True)
        q.wait("balance application", 0.8)

    q.call("Reject invalid slider", "LivingPhysique", "SetBalance", [0, 201], False)
    set_value(0, 50)
    q.save_and_reload("custom", cell=cell)
    load = q.steps.pop()
    set_value(-2, 0)
    page(q, 0, (), inspect_pages=lambda seq: inspect(seq, "Balanced", False))
    q.steps.append(load)
    q.await_value("Restored player", "Tracked", True)
    q.call("One capped workout", "LivingPhysique", "SubmitActivity", ["swim", 600.], True)
    q.await_value("Restored half gain", "ArmCondition", {"min": .0581, "max": .0584})
    page(q, 0, (), inspect_pages=lambda seq: inspect(seq, "Custom", True))
    if vr:
        for row in q.steps:
            if row["args"].get("function") == "Settle":
                args = row["args"]["args"]
                args[0] = max(1.6, args[0])
    result = dict(schemaVersion=1, requireSaveCustody=True, cell=cell, steps=q.steps,
                  name="Earn Your Shape condition and balance " + ("VR" if vr else "SE"))
    if vr:
        result["startMode"] = "new-game"
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--vr", action="store_true")
    options = parser.parse_args()
    with options.output.open("x", encoding="utf8") as out:
        json.dump(scenario(options.vr), out, indent=2)
