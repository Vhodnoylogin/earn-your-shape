"""Disposable virtual Vive diagnostics. Observe input and outcome separately."""
from copy import deepcopy
import json
from pathlib import Path
import sys

from fast_travel import settle_exterior
from portions import movement
from steps import PLAYER, Sequence


def sample(q, label):
    for axis in "XYZ":
        q.call(label + axis, "ObjectReference", "GetPosition" + axis, [], subject=PLAYER)
    for read in ("LegCondition", "ArmCondition"):
        q.call(label + read, "LPReleaseRead", read, [dict(form=PLAYER)])


def hands(q, water, close=False, deep=False):
    scratch = Sequence("frames")
    movement(scratch)
    base = next(row["args"]["frame"] for row in scratch.steps if row["name"] == "Left Vive north")
    base["left"]["controller"] = deepcopy(base["right"]["controller"])
    if water:
        q.step("Lake marker", "console", dict(action="exec", command="player.moveto 000F4A1C"))
        settle_exterior(q, "lake", True)
        q.call("Lake position", "ObjectReference", "GetPositionX", [],
               {"min": -29625., "max": -27625.}, subject=PLAYER)
    else:
        sword = dict(form="0x00012EB7")
        target = "0x0001A69A"
        q.call("Give sword", "ObjectReference", "AddItem", [sword, 1, True], subject=PLAYER)
        q.call("Equip sword", "Actor", "EquipItem", [sword, False, True], subject=PLAYER)
        q.call("Draw sword", "Actor", "DrawWeapon", [], subject=PLAYER)
        q.wait("blade", 2.)
        q.call("Weapon ready", "Actor", "IsWeaponDrawn", [], True, subject=PLAYER)
        q.call("Target", "ObjectReference", "MoveTo", [dict(form=PLAYER), 16. if close else 23., -46. if close else -63., 0., True], subject=target)
        q.wait("target", 2.)
        q.call("NPC loaded", "ObjectReference", "Is3DLoaded", [], True, subject=target)
        q.call("Hold target", "Actor", "SetRestrained", [True], subject=target)
        q.call("HP start", "Actor", "GetActorValue", ["Health"], subject=target)
    if deep:
        q.call("Lake centre", "ObjectReference", "SetPosition", [-30720., -51200., 150.], subject=PLAYER)
        q.wait("Float", 6.)
        q.call("Controls", "Game", "IsMovementControlsEnabled", [])
        q.call("Tutorial setting", "Utility", "GetINIBool", ["bShowTutorials:Interface"])
        q.step("Lake menus", "menu", dict(action="list"))
    sample(q, "start")
    for i in range(6):
        pose = deepcopy(base)
        for hand, sign in (("right", 1), ("left", -1)):
            if water:
                fore = (i + sign // 2) % 2
                pose[hand]["matrix"][3::4] = [.35 * sign, 1.38, -.68 if fore else .05]
            elif sign == 1:
                pose[hand]["matrix"][3::4] = [.55 if i % 2 == 0 else -.28, 1.25, -.48]
                if close:
                    controller = pose[hand]
                    if i < 2:
                        controller["matrix"] = [1, 0, 0, .06, 0, 0, 1, 1.28, 0, -1, 0, -.15 if i == 0 else -.75]
                    elif i < 4:
                        controller["matrix"][3::4] = [.02, 1.8 if i == 2 else .82, -.55]
                    else:
                        controller["matrix"][3::4] = [.02, 1.26, -.10 if i == 4 else -.85]
                    controller["controller"].update(pressed=1 << 33, touched=1 << 33,
                                              axes=[[0, 0], [1, 0]] + [[0, 0]] * 3)
        q.step("Hand pose " + str(i), "driver", dict(action="publish", holdSeconds=2, frame=pose))
        q.step("Tracked pose " + str(i), "input", dict(device="vrTrackedSet", action="observe"),
               {"frame.right.valid": True, "frame.left.valid": True})
    q.step("Neutral hands", "driver", dict(action="publish", holdSeconds=1, frame=base))
    q.step("Release", "driver", dict(action="release"))
    q.wait("settled", 3.)
    sample(q, "end")
    if water:
        movement(q)
    else:
        q.call("HP end", "Actor", "GetActorValue", ["Health"], subject=target)


def scenario(mode):
    q = Sequence(mode)
    q.step("Realm ready", "inspect", dict(kind="scene"), {"playerLoaded": True, "cell.editorId": "RealmLorkhan"})
    q.await_value("Tracked", "Tracked", True)
    q.wait("baseline", 4.)
    if mode == "teleport":
        movement(q)
    elif mode in ("sword", "close", "water", "deep"):
        hands(q, mode in ("water", "deep"), mode == "close", mode == "deep")
    else:
        raise ValueError(mode)
    return dict(schemaVersion=1, requireSaveCustody=True, cell="RealmLorkhan",
                startMode="new-game", steps=q.steps, name="EYS " + mode)


if __name__ == "__main__":
    Path(sys.argv[1]).write_text(json.dumps(scenario(sys.argv[2]), indent=2), encoding="utf8")
