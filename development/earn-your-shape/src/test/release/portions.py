"""Disposable SE/VR nutrition checks and virtual Vive locomotion observations."""
import argparse
import json
from pathlib import Path

from steps import PLAYER, Sequence


def movement(q):
    for setting in ("bDirectMovementWithWands", "bEnableTouchpadQuickTeleport"):
        q.call(setting, "Utility", "GetINIBool", [setting + ":VRInput"])
    frame = dict(seq=1, tMs=0, originCode=1)
    for role, (x, y, z) in dict(hmd=(0, 1.65, 0), left=(-.3, 1.2, -.35), right=(.3, 1.2, -.35)).items():
        button = 1 << 32 if role == "left" else 0
        frame[role] = dict(matrix=[1, 0, 0, x, 0, 1, 0, y, 0, 0, 1, z],
                           controller=dict(pressed=button, touched=button,
                                           axes=[[0, int(bool(button))]] + [[0, 0]] * 4))
    for stage in ("before", "during", "after"):
        if stage == "during":
            q.step("Left Vive north", "driver", dict(action="publish", holdSeconds=2, frame=frame))
            q.wait("locomotion", 1.)
        if stage == "after":
            q.step("Neutral controller", "driver", dict(action="release"))
            q.wait("movement accounting", 3.)
        for axis in "XYZ":
            q.call(stage + axis, "ObjectReference", "GetPosition" + axis, [], subject=PLAYER)
        for read in ("LegCondition", "ArmCondition"):
            q.call(stage + read, "LPReleaseRead", read, [dict(form=PLAYER)])


def scenario(vr):
    q = Sequence("vr" if vr else "se")
    cell = "RealmLorkhan" if vr else "QASmoke"
    q.step("World", "inspect", {"kind": "scene"}, {"playerLoaded": True, "cell.editorId": cell})
    if vr:
        q.step("Controllers", "input", dict(device="vrTrackedSet", action="observe"),
               {f"frame.{device}.valid": True for device in ("hmd", "left", "right")})
    else:
        q.save_and_reload("start")
    q.await_value("Player ready", "Tracked", True)
    q.wait("baseline", 4.)
    q.call("Standalone nutrition", "LivingPhysique", "SetNutritionMode", [1], True)
    q.wait("nutrition", 2.)
    total = 0.
    for name, form, size in (("apple", "0x00064B2F", .2 ** .5), ("soup", "0x000F431E", 1.),
                             ("wine", "0x000F257E", .3), ("cheese", "0x00064B34", 2.)):
        item = dict(form=form)
        q.call("Stock " + name, "ObjectReference", "AddItem", [item, 1, True], subject=PLAYER)
        q.call("Have " + name, "ObjectReference", "GetItemCount", [item], 1, subject=PLAYER)
        q.call("Consume " + name, "Actor", "EquipItem", [item, False, True], subject=PLAYER)
        q.wait(name, 2.)
        q.call("Gone " + name, "ObjectReference", "GetItemCount", [item], 0, subject=PLAYER)
        total += size / 42
        q.call("Reserve " + name, "LPReleaseRead", "Reserve", [dict(form=PLAYER)],
               {"min": total - .003, "max": total + .0001})
    result = dict(schemaVersion=1, requireSaveCustody=True, cell=cell, steps=q.steps,
                  name="EYS portions " + q.label)
    if vr:
        result["startMode"] = "new-game"
        movement(q)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("output", type=Path)
    parser.add_argument("--vr", action="store_true")
    options = parser.parse_args()
    options.output.write_text(json.dumps(scenario(options.vr), indent=2), encoding="utf8")
