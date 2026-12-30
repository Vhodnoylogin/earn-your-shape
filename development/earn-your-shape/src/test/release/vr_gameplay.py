"""Generate the queued Skyrim VR gameplay check. Does not launch or install anything."""
from __future__ import annotations

import json
from pathlib import Path
import argparse
from fast_travel import travel
from skyui import page
from steps import PLAYER, Sequence

CELL = "RealmLorkhan"
YSOLDA = "0x0001A69A"  # Skyrim.esm YsoldaREF, NordRace. Disposable world only.
PLUGIN = "LivingPhysique"
TRAINED = {"min": .112, "max": .115}


def menu_checks(q, mode, checkpoint):
    # Use the same journal entry point and the same readbacks as SE.
    if mode == "reload":
        checkpoint(False)
        checkpoint(True)
        q.await_value("Restored world", "Tracked", True)
    if mode == "travel":
        q.call("Reject unsupported rate", PLUGIN, "SetTravelInactivityPercent", [70], False)
        q.call("Default unchanged", PLUGIN, "GetTravelInactivityPercent", [], 25)
    q.wait("SkyUI registration", 5.)
    if mode == "travel":
        page(q, 0, (), travel=25, rates=(0, 25, 100, 50))
    else:
        page(q, 0, (1, 2, 0), scopes=(1, 2, 0))
    for row in q.steps:
        if row["args"].get("function") == "Settle":
            args = row["args"]["args"]
            args[0] = max(args[0], 1.6)

    def inspect(before, stage):
        fields = ("_visible", "_alpha", "configPanel._state", "configPanel._visible",
                  "configPanel.contentHolder.modListPanel.modListFader.list.selectedIndex",
                  "configPanel.contentHolder.modListPanel.subListFader.list.entryList.length")
        ops = [dict(op="get", path="_root.ConfigPanelFader." + field) for field in fields]
        pos = next(i for i, row in enumerate(q.steps) if row["name"] == before)
        q.steps.insert(pos, dict(name="Inspect VR panel " + stage, tool="gfx", timeout=15,
                                 args=dict(menu="Journal Menu", op="batch", ops=ops), observe=True))

    inspect("Choose registered mod", "before")
    inspect("General available", "after")
    q.await_value("Player remained active", "Tracked", True)
    if mode == "travel":
        checkpoint(False)
        q.call("Reset after save", PLUGIN, "ResetTravelInactivityPercent", [], True)
        q.call("Rate changed before load", PLUGIN, "GetTravelInactivityPercent", [], 25)
        checkpoint(True)
        q.await_value("Player active after reload", "Tracked", True)
        q.call("Travel preference restored", PLUGIN, "GetTravelInactivityPercent", [], 50)
        q.call("Restore default", PLUGIN, "ResetTravelInactivityPercent", [], True)
        q.call("Default restored", PLUGIN, "GetTravelInactivityPercent", [], 25)


def scenario(menu=None, *, swim=None, journey=False):
    if menu not in (None, "new", "reload", "travel") or (menu and journey):
        raise ValueError("Choose one VR scenario")
    q = Sequence("vr")
    q.step("Realm loaded", "inspect", {"kind": "scene"},
           {"playerLoaded": True, "cell.editorId": CELL})
    q.step("Virtual headset and hands", "input", {"device": "vrTrackedSet", "action": "observe"},
           {f"frame.{part}.valid": True for part in ("hmd", "left", "right")})

    def checkpoint(load):
        action = "load_game" if load else "save_game"
        request = dict(action=action, scope="owned-disposable-profile", saveTag="eys-vr")
        checks = ({"lifecycle.worldReady": True, "lifecycle.pidChanged": False,
                   "lifecycle.generationChanged": True, "lifecycle.oldReferenceTagsInvalidated": True,
                   "lifecycle.destinationCell.editorId": CELL} if load else
                  {"save.completed": True, "save.ownedByAttempt": True, "save.cell.editorId": CELL,
                   "save.essSha256": {"type": "string"}, "save.skseSha256": {"type": "string"}})
        q.step(action, "platform", dict(operation="input.perform", request=request), checks)
        q.steps[-1]["timeout"] = 120 if load else 60

    q.step("Initial menus", "menu", {"action": "list"}, {"messageBoxOpen": False}, poll=True)
    q.call("Player 3D at start", "ObjectReference", "Is3DLoaded", [], True, subject=PLAYER)
    q.call("Male player at start", "ActorBase", "GetSex", [], 0, subject="0x00000007")
    q.await_value("Tracked before any save or load", "Tracked", True)
    q.call("Native ready", PLUGIN, "IsReady", [], True)
    q.call("Default scope", PLUGIN, "GetActorScope", [], 0)
    q.await_value("Default mode", "Source", "off")
    # Only poll world readiness during gameplay. An open journal pauses the world.
    if journey:
        q.call("Default rate", PLUGIN, "GetTravelInactivityPercent", [], 25)
        travel(q, vr=True)
    elif not menu:
        gameplay(q, checkpoint, swim)
    for step in q.steps:
        if step.get("poll"):
            step["guardWorld"] = True
    if menu:
        menu_checks(q, menu, checkpoint)
        label = "Earn Your Shape SkyUI VR selectors"
    elif journey:
        label = "Earn Your Shape VR fast travel"
    else:
        label = "Earn Your Shape VR training and saves"
    return dict(schemaVersion=1, name=label, cell=CELL,
                startMode="new-game", requireSaveCustody=True, steps=q.steps)


def gameplay(q, checkpoint, swim=None):
    player = q.await_value
    forearm, upper_arm = swim or ({"min": .034, "max": .037}, {"min": .02, "max": .05})

    def npc(name, getter, expected):
        q.call(name, "LPReleaseRead", getter, [{"form": YSOLDA}], expected, poll=True)

    player("No initial arm training", "ArmCondition", 0.)
    player("Empty own player key", "Forearm", 0.)
    q.call("Submit a swimming session", PLUGIN, "SubmitActivity", ["swim", 600.], True)
    player("Player arms", "ArmCondition", TRAINED)
    player("Player legs", "LegCondition", TRAINED)
    player("Own player RaceMenu key", "Forearm", forearm)
    q.call("Enable nutrition", PLUGIN, "SetNutritionMode", [1], True)
    player("Standalone nutrition", "Source", "standalone")
    q.meals(3)
    # One portion contributes 1 / (3 * 14). Two portions cannot pass.
    player("Actual meals credited", "Reserve", {"min": .067, "max": .072})
    checkpoint(False)
    q.call("Change mode after saving", PLUGIN, "SetNutritionMode", [0], True)
    player("Mode changed before reload", "Source", "off")
    checkpoint(True)
    player("Tracked after load", "Tracked", True)
    player("Saved mode restored", "Source", "standalone")
    player("Saved meals restored", "Reserve", {"min": .067, "max": .072})
    player("Saved training restored", "ArmCondition", TRAINED)
    player("Saved RaceMenu key restored", "Forearm", forearm)
    q.call("Bring Ysolda to the test world", "ObjectReference", "MoveTo",
           [{"form": PLAYER}, 100., 0., 0., True], subject=YSOLDA)
    q.wait("NPC arrival", 2.)
    q.call("NPC loaded", "ObjectReference", "Is3DLoaded", [], True, subject=YSOLDA)
    q.call("Keep NPC stationary", "Actor", "SetRestrained", [True], subject=YSOLDA)
    q.call("Player only rejects NPC exercise", PLUGIN, "SubmitActivityFor",
           [{"form": YSOLDA}, "swim", 600.], False)
    q.call("Include other NPCs", PLUGIN, "SetActorScope", [2], True)
    npc("NPC tracked", "Tracked", True)
    npc("CBBE neutral key", "CbbeArm", 0.)
    q.call("Exercise for female NPC", PLUGIN, "SubmitActivityFor", [{"form": YSOLDA}, "swim", 600.], True)
    npc("NPC arm progress", "ArmCondition", TRAINED)
    npc("CBBE MuscleArms value", "CbbeArm", upper_arm)
    q.call("Restore player only", PLUGIN, "SetActorScope", [0], True)
    npc("NPC contribution removed", "CbbeArm", 0.)
    npc("NPC progress retained", "ArmCondition", TRAINED)
    player("Player progress independent", "ArmCondition", TRAINED)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument("--menu", choices=("new", "reload", "travel"), help="Check SkyUI selectors instead")
    checks.add_argument("--journey", action="store_true", help="Walk and ride between stable markers")
    args = parser.parse_args()
    with args.output.open("x", encoding="utf-8") as stream:
        json.dump(scenario(args.menu, journey=args.journey), stream, indent=2)
