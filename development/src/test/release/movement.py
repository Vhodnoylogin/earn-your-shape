"""Generate a short SE movement regression without injecting any exercise amount."""
import argparse
import json
from pathlib import Path

from steps import Sequence


def scenario():
    q = Sequence("movement")
    q.step("Disposable world", "inspect", {"kind": "scene"}, {"playerLoaded": True, "cell.editorId": "QASmoke"})
    q.await_value("Tracked", "Tracked", True)
    q.call("Ready", "LivingPhysique", "IsReady", [], True)
    q.call("Muscle-only installer", "LivingPhysique", "GetNutritionMode", [], 0)
    q.await_value("Initial legs", "LegCondition", 0.)
    q.await_value("Initial arms", "ArmCondition", 0.)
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
    # Starting directly in the cell from the title screen can bypass the SKSE
    # new-game notification. Exercise a real session before the first save.
    return dict(schemaVersion=1, requireSaveCustody=True, startMode="new-game", cell="QASmoke",
                name="Living Physique SE movement without exercise calls", steps=q.steps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    with parser.parse_args().output.open("x", encoding="utf-8") as stream:
        json.dump(scenario(), stream, indent=2)
