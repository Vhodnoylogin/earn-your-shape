"""Check SE startup or real movement without submitting an exercise amount."""
import argparse
import json
from pathlib import Path

from steps import Sequence


def scenario(*, new_game=False):
    q = Sequence("movement")
    if new_game:
        # Stay in the world the game created. No early cell transfer, save
        # or gameplay input before the player and UI have settled.
        q.step("Initial world", "inspect", {"kind": "scene"}, {"playerLoaded": True})
        q.step("No startup prompt", "menu", {"action": "list"}, {"messageBoxOpen": False}, poll=True)
        q.call("One initialized SkinTone mask", "Game", "GetNumTintsByType", [6], 1)
        q.call("Initial skin tone", "Game", "GetTintMaskColor", [6, 0])
    else:
        q.step("Disposable world", "inspect", {"kind": "scene"}, {"playerLoaded": True, "cell.editorId": "QASmoke"})
        # Direct cell starts can omit SKSE's new-game notification.
        # Loading our own save supplies an actual session boundary.
        q.save_and_reload("begin")
    q.await_value("Tracked", "Tracked", True)
    q.call("Ready", "LivingPhysique", "IsReady", [], True)
    q.call("Muscle-only installer", "LivingPhysique", "GetNutritionMode", [], 0)
    q.await_value("Initial legs", "LegCondition", 0.)
    q.await_value("Initial arms", "ArmCondition", 0.)
    if new_game:
        q.wait("first update", 5.)
        q.wait("second update", 5.)
        q.step("Settled world", "inspect", {"kind": "scene"}, {"playerLoaded": True})
        q.step("No modal prompt", "menu", {"action": "list"}, {"messageBoxOpen": False})
        q.call("Retained skin tone", "Game", "GetTintMaskColor", [6, 0])
        q.await_value("Still tracked", "Tracked", True)
        q.call("Still ready", "LivingPhysique", "IsReady", [], True)
        return dict(schemaVersion=1, requireSaveCustody=True, startMode="new-game",
                    name="Earn Your Shape SE in the initial new game world", steps=q.steps)
    q.wait("baseline movement sample", 1.5)
    for i in range(4):
        request = dict(domain="se-gameplay", action="move", direction="forward", durationSeconds=.8)
        q.step(f"Forward {i + 1}", "platform", dict(operation="input.perform", request=request), {
            "gameplay.completed": True, "gameplay.action": "move",
            "inputReceipt.up.released": True, "movement.distanceGameUnits": {"min": 1.},
        })
    q.wait("settled movement", 4.)
    observed = {"min": .00001, "max": .01}
    q.await_value("Trained legs", "LegCondition", observed)
    q.await_value("Unchanged arms", "ArmCondition", 0.)
    q.await_value("No nutrition", "Reserve", 0.)
    q.save_and_reload("walk")
    q.await_value("Tracked after movement", "Tracked", True)
    q.await_value("Restored legs", "LegCondition", observed)
    q.await_value("Restored arms", "ArmCondition", 0.)
    return dict(schemaVersion=1, requireSaveCustody=True, cell="QASmoke",
                name="Earn Your Shape SE movement without exercise calls", steps=q.steps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--new-game", action="store_true", help="Only check readiness in the initial new game world")
    args = parser.parse_args()
    with args.output.open("x", encoding="utf-8") as stream:
        json.dump(scenario(new_game=args.new_game), stream, indent=2)
