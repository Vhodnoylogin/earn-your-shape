"""Build the private, queue-managed SE actor-scope test. Never starts Skyrim."""
import json
from pathlib import Path
import argparse
from skyui import page
from steps import PLAYER, Sequence

# Skyrim.esm ACHR Faendal (base 00013480). Only in a fresh disposable world.
NPC = "0x0001348C"


def scenario(photos=None):
    q = Sequence(photos if photos is not None else "scope")
    q.step("Disposable world", "inspect", {"kind": "scene"},
           {"playerLoaded": True, "cell.editorId": "QASmoke"})
    q.save_and_reload("begin")
    q.await_value("Tracked player", "Tracked", True)
    q.call("Ready", "LivingPhysique", "IsReady", [], True)
    q.call("Reject custom choice", "LivingPhysique", "SetActorScope", [3], False)
    q.call("Reject negative choice", "LivingPhysique", "SetActorScope", [-1], False)
    q.call("Default scope", "LivingPhysique", "GetActorScope", [], 0)
    q.wait("SkyUI registration", 4.)
    page(q, 0, (0, 1, 2, 1), scopes=(0, 1, 2, 1), photos=photos is not None)
    q.save_and_reload("both")
    q.await_value("Player restored", "Tracked", True)
    page(q, 1, (), scope=1, scopes=(2,))

    def setting(name, function, expected, *args):
        q.call(name, "LivingPhysique", function, list(args), expected)

    def read(name, getter, expected):
        q.call(name, "LPReleaseRead", getter, [dict(form=NPC)], expected, poll=True)

    def apply_scope(scope):
        setting("Set scope", "SetActorScope", True, scope)
        q.wait("scope application", 1.)
        setting("Check applied scope", "GetActorScope", scope)

    setting("Reset mode only", "ResetNutritionMode", True)
    q.await_value("File nutrition", "Source", "off")
    setting("Scope survived mode reset", "GetActorScope", 2)
    setting("Set mode independently", "SetNutritionMode", True, 1)
    q.await_value("Standalone", "Source", "standalone")
    setting("Reset scope only", "ResetActorScope", True)
    q.wait("scope reset", 1.)
    setting("File scope", "GetActorScope", 0)
    setting("Mode survived scope reset", "GetNutritionMode", 1)
    setting("Reset mode", "ResetNutritionMode", True)
    q.await_value("Back to muscle only", "Source", "off")
    q.call("Bring volunteer to QASmoke", "ObjectReference", "MoveTo",
           [dict(form=PLAYER), 100., 0., 0., True], subject=NPC)
    q.wait("volunteer arrival", 2.)
    q.call("Volunteer visible", "ObjectReference", "Is3DLoaded", [], True, subject=NPC)
    q.call("Keep stationary", "Actor", "SetRestrained", [True], subject=NPC)
    q.call("Not a teammate", "Actor", "IsPlayerTeammate", [], False, subject=NPC)
    setting("Player-only rejects NPC exercise", "SubmitActivityFor", False, dict(form=NPC), "swim", 600.)
    apply_scope(1)
    q.wait("non-teammate exclusion", 2.)
    read("Other NPC not tracked", "Tracked", False)
    q.call("Recruit", "Actor", "SetPlayerTeammate", [True, True], subject=NPC)
    q.call("Actual teammate", "Actor", "IsPlayerTeammate", [], True, subject=NPC)
    read("Follower tracked", "Tracked", True)
    q.wait("eligibility observation", 1.5)
    setting("Follower exercise", "SubmitActivityFor", True, dict(form=NPC), "swim", 600.)
    read("Follower earned progress", "ArmCondition", {"min": .113, "max": .114})
    read("Follower changed", "Forearm", {"min": .035, "max": .036})
    q.await_value("Player did not inherit exercise", "ArmCondition", 0.)
    q.call("Dismiss", "Actor", "SetPlayerTeammate", [False, False], subject=NPC)
    read("Former follower cleared", "Forearm", 0.)
    apply_scope(2)
    read("Ordinary NPC resumed", "Forearm", {"min": .035, "max": .036})
    apply_scope(0)
    read("Player only clears NPC", "Forearm", 0.)
    read("Paused progress retained", "ArmCondition", {"min": .113, "max": .114})
    q.await_value("Player still active", "Tracked", True)
    return dict(schemaVersion=1, requireSaveCustody=True, cell="QASmoke",
                name="Earn Your Shape SE actor scope", steps=q.steps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    parser.add_argument("--photos", action="store_true", help="Mark the menu and choices for capture.py")
    args = parser.parse_args()
    data = scenario(args.output.resolve().parent.name if args.photos else None)
    with args.output.open("x", encoding="utf-8") as stream:
        json.dump(data, stream, indent=2)
