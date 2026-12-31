"""Disposable new worlds only. Pass the output to managed Skyrim Autotest."""
import argparse
import json
from pathlib import Path

from skyui import LIST, OPTIONS, batch, call, get, page, select
from steps import PLAYER, Sequence


def condition(q):
    batch(q, "Select Condition", select(LIST + "subListFader.list.", 1),
          call("selectPage", dict(pageIndex=1, pageName="Condition", itemIndex=1,
                                  text="Condition", enabled=True)))
    q.wait("Condition rendered", 1.8)
    checks = {"value.1.strValue": {"contains": " / +0.0"} if q.label == "vr" else "+0.0 / +0.0"}
    for i in range(6):
        row = 6 + i // 2 * 12 + i % 2
        gain = "+10.9" if i == 3 else "+11.3"
        checks[f"value.{row}.strValue"] = gain + " / " + gain
    get(q, "Real day baseline and exercise changes", OPTIONS + "entryList", checks)


def meals(q):
    q.meals(3, eat=1)
    q.await_value("Disabled food ignored", "Reserve", 0.)
    q.call("Enable nutrition", "LivingPhysique", "SetNutritionMode", [1], True)
    q.wait("mode", 1.)
    q.await_value("No retroactive credit", "Reserve", {"min": -.003, "max": .001})
    for index in (2, 3):
        q.consume_apple(index, 3, settle=1.6)
        credit = (.2 ** .5 / 42) * (index - 1)
        q.await_value(f"Single credit {index}", "Reserve", {"min": credit - .005, "max": credit + .001})
    q.wait("late duplicates", 3.)
    q.call("Still two credits", "LPReleaseRead", "Reserve", [dict(form=PLAYER)], {"min": .017, "max": .022})


def scenario(vr):
    q = Sequence("vr" if vr else "se")
    cell = "RealmLorkhan" if vr else "QASmoke"
    q.step("Initial world", "inspect", {"kind": "scene"},
           {"playerLoaded": True, "cell.editorId": cell})
    if vr:
        q.step("Virtual devices", "input", {"device": "vrTrackedSet", "action": "observe"},
               {f"frame.{device}.valid": True for device in ("hmd", "left", "right")})
    else:
        q.save_and_reload("start")
    q.await_value("Tracked player", "Tracked", True)
    q.wait("initial baseline", 5.)
    # Keep all regions neutral until training despite variable render speed.
    q.call("Two days grace", "LivingPhysique", "SetBalance", [2, 200], True)
    q.wait("grace applied", 1.6)
    clock = "0x0000003A"
    q.call("Default clock", "GlobalVariable", "GetValue", [], 20., subject=clock)
    if vr:
        meals(q)
        q.call("Disable nutrition", "LivingPhysique", "SetNutritionMode", [0], True)
        q.wait("mode reset", 2.)
        q.step("VR baseline", "inspect", {"kind": "scene"}, {"playerLoaded": True})
        # Sample the first ~3.5 hours densely. Accelerate only the middle,
        # leaving a matching point within 15 minutes of yesterday's time.
        q.step("Dense baseline", "console", dict(action="exec", command="set timescale to 1100"))
        for i in range(2):
            q.wait(f"baseline {i}", 5.5)
        q.step("Middle of day", "console", dict(action="exec", command="set timescale to 3600"))
        for i in range(4):
            q.wait(f"advance {i}", 5.25)
        q.step("Restore clock", "console", dict(action="exec", command="set timescale to 20"))
    else:
        # Keep the gaps below the 15-game-minute sampling window.
        q.step("Accelerate disposable world", "console", dict(action="exec", command="set timescale to 900"))
        for i in range(19):
            q.wait(f"calendar interval {i}", 5.5)
            q.step(f"Calendar {i}", "inspect", {"kind": "scene"}, {"playerLoaded": True})
        q.step("Restore clock", "console", dict(action="exec", command="set timescale to 20"))
    q.call("Clock restored", "GlobalVariable", "GetValue", [], 20., subject=clock)
    q.wait("worker drain", 2.)
    if vr:
        q.step("VR end", "inspect", {"kind": "scene"}, {"playerLoaded": True})
    q.call("API workout control", "LivingPhysique", "SubmitActivity", ["swim", 600.], True)
    q.await_value("Workout applied", "ArmCondition", {"min": .113, "max": .1132})
    page(q, 0, (), inspect_pages=condition)
    if not vr:
        meals(q)
    if vr:
        for step in q.steps:
            if step["args"].get("function") == "Settle":
                args = step["args"]["args"]
                args[0] = max(args[0], 1.6)
    result = dict(schemaVersion=1, requireSaveCustody=True, cell=cell, steps=q.steps,
                  name="EYS history and food " + q.label)
    if vr:
        result["startMode"] = "new-game"
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--vr", action="store_true")
    options = parser.parse_args()
    options.output.write_text(json.dumps(scenario(options.vr), indent=2), encoding="utf8")
