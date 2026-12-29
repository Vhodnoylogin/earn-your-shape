"""Prepare a managed SE check for each installer option. This module never launches the game."""
from __future__ import annotations

import argparse
import json
from pathlib import Path

from steps import PLAYER, Sequence
from skyui import page, round_trip


def swim(q):
    q.call("Exercise", "LivingPhysique", "SubmitActivity", ["swim", 600.], True)
    q.await_value("Exercise reached arms", "ArmCondition", {"min": .113, "max": .1132})


def muscle(q):
    q.await_value("Nutrition off", "Source", "off")
    q.await_value("No initial exercise", "Forearm", 0.)
    swim(q)
    q.await_value("Exercise reached legs", "LegCondition", {"min": .113, "max": .1132})
    q.await_value("SKEE applied the LP key", "Forearm", {"min": .035, "max": .036})
    q.call("Select nutrition", "LivingPhysique", "SetNutritionMode", [1], True)
    q.await_value("New mode active", "Source", "standalone")
    q.save_and_reload("trained")
    q.await_value("Restored exercise", "Forearm", {"min": .035, "max": .036})
    q.await_value("Restored mode", "Source", "standalone")
    q.call("Reject invalid mode", "LivingPhysique", "SetNutritionMode", [21], False)
    q.call("Disable nutrition", "LivingPhysique", "SetNutritionMode", [0], True)
    q.await_value("Back to muscle only", "Source", "off")
    round_trip(q)


def standalone(q):
    q.await_value("Standalone is active", "Source", "standalone")
    q.await_value("Initial reserve", "Reserve", {"min": -.002, "max": .001})
    q.meals(6)
    full = {"min": .135, "max": .144}
    q.await_value("Six ordinary meals credited", "Reserve", full)
    q.wait("reserve morph calculation", 5.)
    q.call("Positive reserve in RaceMenu", "NiOverride", "GetBodyMorph",
           [{"form": PLAYER}, "Chubby", "LivingPhysique.Morphs"], {"min": .004, "max": .006})
    q.save_and_reload("food")
    q.await_value("Tracked after load", "Tracked", True)
    q.await_value("Saved meal balance", "Reserve", full)
    q.call("Exercise beyond daily cap", "LivingPhysique", "SubmitActivity", ["swim", 8000.], True)
    q.await_value("Exercise cost exceeds the meal credit", "Reserve", {"min": -.021, "max": -.008})
    q.await_value("Bounded growth", "ArmCondition", {"min": .113, "max": .1132})
    q.call("Mode retained after load", "LivingPhysique", "GetNutritionMode", [], 1)
    for day in range(2, 17, 2):
        q.day(day)
    q.await_value("Natural deficit reaches lower limit", "Reserve", {"max": -.999})
    q.await_value("Condition below baseline", "ArmCondition", {"max": -.4})
    q.call("Swim while underfed", "LivingPhysique", "SubmitActivity", ["swim", 600.], True)
    q.wait("underfed exercise", 3.5)
    q.await_value("No training gain at the lower limit", "ArmCondition", {"max": -.4})


def survival(q):
    q.await_value("Official mode is off", "Source", "Unavailable")
    q.await_value("No basal reserve drift", "Reserve", 0.)
    q.meals(6, eat=1)
    q.await_value("Food paused", "Reserve", 0.)
    swim(q)
    q.await_value("Activity cost paused", "Reserve", 0.)
    q.call("No automatic fallback", "LivingPhysique", "GetNutritionMode", [], 2)


def activate(q, message):
    """Require an independently verified localized Survival_StartPrompt and ordered yes/no pair."""
    text, choices = message["text"], message["choices"]
    if (not isinstance(text, str) or not text.strip() or not isinstance(choices, list)
            or len(choices) != 2 or not all(isinstance(s, str) and s.strip() for s in choices)
            or choices[0] == choices[1]):
        raise ValueError("Missing exact Survival prompt or distinct yes/no labels")
    probe = "LPReleaseSurvival"
    q.call("Official provider installed and off", probe, "Enabled", [], 0.)
    q.call("Can use combat controls", "Game", "IsFightingControlsEnabled", [], True)
    q.step("Move disposable player outdoors", "console", dict(action="exec", command="coc Riverwood"))
    q.step("Wait for exterior dialogue", "menu", dict(action="list"), {"messageBoxOpen": True}, poll=True)
    q.steps[-1]["timeout"] = 60
    # The localized SE record uses CRLF. The message box exposes space+LF.
    # Keep all other characters and both button positions exact.
    expected = {"messageBoxOpen": True, "bodyText": text.replace("\r\n", " \n"),
                "buttons": choices, "cancelIndex": -1}
    q.step("Identify Survival prompt", "menu", dict(action="describe"), expected)
    q.step("Check Survival prompt again", "menu", dict(action="describe"), expected)
    # Use the same indexed response as the managed character creation flow.
    # Its "queued" flag alone is not proof the creation enabled Survival.
    q.step("Enable Survival via official prompt", "menu", dict(action="accept", index=0),
           {"queued": True, "index": 0})
    q.step("Prompt dismissed", "menu", dict(action="list"), {"messageBoxOpen": False}, poll=True)
    q.wait("official quest", 5.8)
    q.wait("scheduled player sample", 4.2)
    q.call("Bethesda Survival is active", probe, "Enabled", [], 1.)
    q.call("LP now reads active Survival", probe, "Delegated", [], True)
    # This test uses the shipped SE creation and a fresh save. Initial
    # hunger is 145, stage 1 starts at 80, an apple relieves 18 points.
    q.call("Hunger before apple", probe, "Hunger", [], {"min": 145., "max": 150.})
    q.await_value("No duplicated maintenance after switch", "Reserve", {"min": -.002, "max": 0.})
    q.consume_apple(2, 6, 3.5)
    q.call("Hunger after apple", probe, "Hunger", [], {"min": 127., "max": 132.})
    q.await_value("No surplus above hunger threshold", "Reserve", {"min": -.003, "max": 0.})
    seconds = 600.
    cost = seconds * .0008 / (3 * 14)
    q.call("Submit swim under Survival", "LivingPhysique", "SubmitActivity", ["swim", seconds], True)
    q.await_value("Activity draws reserve", "Reserve", {"min": -cost - .0005, "max": -cost + .00001})
    q.call("Hunger after swim", probe, "Hunger", [], {"min": 127., "max": 132.})
    for index in (3, 4, 5, 6):
        q.consume_apple(index, 6, 3.5)
        hunger = 145. - 18. * (index - 1)
        q.call(f"Hunger after apple {index}", probe, "Hunger", [], {"min": hunger, "max": hunger + 6.})
        if index == 4:
            q.await_value("Still hungry", "Reserve", {"min": -cost - .001, "max": -cost + .00001})
    # The threshold-crossing meal can be observed either side of Bethesda's
    # update. The final apple is entirely below 80 and must add one portion.
    q.await_value("Surplus only once fed", "Reserve", {"min": 1. / 42 - cost - .001,
                                                        "max": 2. / 42 - cost + .00001})
    q.call("Official mode stays on", probe, "Delegated", [], True)


def scenario(mode, prompt=None, *, via_menu=False):
    if mode not in (0, 1, 2) or (prompt is not None and mode != 2):
        raise ValueError("The Survival prompt only belongs to mode 2")
    q = Sequence("mode" + str(mode))
    q.step("Disposable world", "inspect", {"kind": "scene"}, {"playerLoaded": True, "cell.editorId": "QASmoke"})
    q.save_and_reload("begin")
    q.await_value("Tracked player", "Tracked", True)
    q.call("Ready", "LivingPhysique", "IsReady", [], True)
    q.call("Installed FOMOD mode", "LivingPhysique", "GetNutritionMode", [], 0 if via_menu else mode)
    q.call("Installer menu selection", "Game", "GetModByName", ["LivingPhysiqueMCM.esp"],
           255 if mode == 1 and not via_menu else {"max": 253})
    if via_menu:
        q.wait("SkyUI registration", 4.)
        page(q, 0, (mode,))
    (muscle, standalone, survival)[mode](q)
    if prompt is not None:
        activate(q, prompt)
    return dict(schemaVersion=1, requireSaveCustody=True, cell="QASmoke",
                name="Earn Your Shape SE mode " + str(mode), steps=q.steps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", type=int, choices=(0, 1, 2))
    parser.add_argument("output", type=Path)
    parser.add_argument("--survival-prompt", type=Path)
    parser.add_argument("--via-menu", action="store_true",
                        help="Start from the default muscle-only profile and select this mode via the SkyUI menu.")
    args = parser.parse_args()
    prompt = json.loads(args.survival_prompt.read_bytes()) if args.survival_prompt else None
    doc = scenario(args.mode, prompt, via_menu=args.via_menu)
    with args.output.open("x", encoding="utf-8") as stream:
        json.dump(doc, stream, indent=2, ensure_ascii=False)
