"""Build disposable travel checks. Launch via the managed test runner only."""
import argparse
import json
from pathlib import Path

from skyui import page
from steps import BASE, PLAYER, Sequence

STABLES = {"Whiterun": "0x00072879", "Riften": "0x00096A46"}
HORSE = "0x000984AB"  # Skyrim.esm RiftenPlayersHorseRef
RATES = (0, 25, 50, 100)


def menu(q):
    getter = "GetTravelInactivityPercent"
    q.call("Reject unsupported rate", "LivingPhysique", "SetTravelInactivityPercent", [70], False)
    q.call("Default unchanged", "LivingPhysique", getter, [], 25)
    q.wait("SkyUI registration", 4.)
    page(q, 0, (), travel=25, rates=(0, 25, 100, 50))
    q.save_and_reload("travel")
    q.await_value("Player active after reload", "Tracked", True)
    q.call("Travel preference restored", "LivingPhysique", getter, [], 50)
    q.call("Restore default", "LivingPhysique", "ResetTravelInactivityPercent", [], True)
    q.call("Default restored", "LivingPhysique", getter, [], 25)


def sample(q, title, city, mounted):
    q.step(title + " unobstructed", "menu", {"action": "list"}, {"messageBoxOpen": False})
    q.await_value(title + " distance", city + "Distance", {"min": 0., "max": 1600.})
    q.await_value(title + " mounted", "Mounted", mounted)
    q.call(title + " combat", "Actor", "IsInCombat", [], False, subject=PLAYER)
    q.step(title + " world", "inspect", {"kind": "scene"}, {"playerLoaded": True})
    q.call(title + " calendar", "Utility", "GetCurrentGameTime", [])
    for label, region in (("legs", 5), ("core", 3), ("arms", 0)):
        q.call(title + " " + label, "LivingPhysique", "GetCondition", [region])


def settle_exterior(q, name, vr):
    controls = {"messageBoxOpen": False}
    if not vr:
        controls["openMenus"] = ["HUD Menu"]
    q.step(name + " controls", "menu", dict(action="list"),
           controls, poll=True)
    q.steps[-1]["timeout"] = 60
    q.wait(name, 5.)


def travel(q, *, vr=False):
    # A first exterior visit normally offers Survival. Mark just that prompt
    # as seen in the disposable world. Do not dismiss arbitrary dialogs.
    if not vr:
        q.step("Skip initial Survival offer", "console",
               dict(action="exec", command="set Survival_PlayerHasBeenPrompted to 1"))
    for city, marker in STABLES.items():
        q.call("Reveal " + city, "ObjectReference", "AddToMap", [True], subject=marker)
        q.call("Accessible " + city, "ObjectReference", "CanFastTravelToMarker", [], True, subject=marker)
    # Avoid a latent cross-world Papyrus call during the initial loading screen.
    q.step("Position without travel", "console",
           dict(action="exec", command="player.moveto " + STABLES["Whiterun"][2:]))
    settle_exterior(q, "initial exterior", vr)
    q.call("Travel enabled", "Game", "IsFastTravelEnabled", [], True)
    sample(q, "Before walk", "Whiterun", False)
    q.call("Travel on foot", "Game", "FastTravel", [{"form": STABLES["Riften"]}])
    settle_exterior(q, "walk arrival", vr)
    sample(q, "After walk", "Riften", False)

    # Keep the horse at its own stable, where its AI package expects it.
    q.call("Assign player ownership", "ObjectReference", "SetActorOwner", [{"form": BASE}], subject=HORSE)
    q.call("Horse loaded", "ObjectReference", "Is3DLoaded", [], True, subject=HORSE)
    q.call("Horse alive", "Actor", "IsDead", [], False, subject=HORSE)
    q.call("Stand beside horse", "ObjectReference", "MoveTo",
           [{"form": HORSE}, -90., 0., 0., False], subject=PLAYER)
    q.wait("horse", 1.)
    q.call("Horse nearby", "ObjectReference", "GetDistance", [{"form": PLAYER}],
           {"min": 0., "max": 300.}, subject=HORSE)
    q.call("Can activate", "Game", "IsActivateControlsEnabled", [], True)
    q.call("Use horse", "ObjectReference", "Activate", [{"form": PLAYER}, False], True, subject=HORSE)
    q.wait("saddle", 5.)
    sample(q, "Before ride", "Riften", True)
    q.call("Horse has rider", "Actor", "IsBeingRidden", [], True, subject=HORSE)
    q.call("Travel on horseback", "Game", "FastTravel", [{"form": STABLES["Whiterun"]}])
    settle_exterior(q, "ride arrival", vr)
    sample(q, "After ride", "Whiterun", True)
    q.call("Same horse has rider", "Actor", "IsBeingRidden", [], True, subject=HORSE)


def rate_sweep(q):
    """Compare mounted travel after the normal arm grace period, without changing game time."""
    travel(q)

    def ride(tag, city):
        q.call(tag + " depart mounted", "LPReleaseRead", "Mounted", [{"form": PLAYER}], True)
        q.call(tag + " travel", "Game", "FastTravel", [{"form": STABLES[city]}])
        settle_exterior(q, tag, False)
        q.await_value(tag + " location", city + "Distance", {"min": 0., "max": 1600.})
        q.await_value(tag + " arrive mounted", "Mounted", True)
        q.call(tag + " horse", "Actor", "IsBeingRidden", [], True, subject=HORSE)
        q.call(tag + " combat", "Actor", "IsInCombat", [], False, subject=PLAYER)

    def snapshot(tag):
        q.call(tag + " day", "Utility", "GetCurrentGameTime", [])
        q.call(tag + " condition", "LivingPhysique", "GetCondition", [0])
        q.call(tag + " reserve", "LPReleaseRead", "Reserve", [{"form": PLAYER}])

    # Two more trips at full cost put the arms beyond one day of inactivity.
    # Turn nutrition on only then so the four measured rides stay above the
    # food deficit threshold. A muscle loss from hunger would confound the test.
    q.call("Age at full rate", "LivingPhysique", "SetTravelInactivityPercent", [100], True)
    ride("Warmup out", "Riften")
    ride("Warmup back", "Whiterun")
    q.await_value("Past grace", "ArmCondition", {"min": -.02, "max": -.003})
    q.call("Enable nutrition for clock comparison", "LivingPhysique", "SetNutritionMode", [1], True)
    q.await_value("Standalone for timed rides", "Source", "standalone")
    q.await_value("Start near neutral", "Reserve", {"min": -.002, "max": 0.})
    for rate, city in zip(RATES, ("Riften", "Whiterun") * 2):
        tag = f"Ride {rate}%"
        q.call(tag + " set", "LivingPhysique", "SetTravelInactivityPercent", [rate], True)
        q.call(tag + " read", "LivingPhysique", "GetTravelInactivityPercent", [], rate)
        snapshot(tag + " before")
        ride(tag, city)
        snapshot(tag + " after")


def scenario(case="journey"):
    q = Sequence("travel")
    q.step("Disposable world", "inspect", {"kind": "scene"},
           {"playerLoaded": True, "cell.editorId": "QASmoke"})
    q.save_and_reload("begin")
    q.await_value("Tracked player", "Tracked", True)
    q.call("Ready", "LivingPhysique", "IsReady", [], True)
    q.call("Default rate", "LivingPhysique", "GetTravelInactivityPercent", [], 25)
    {"menu": menu, "journey": travel, "rates": rate_sweep}[case](q)
    return dict(schemaVersion=1, requireSaveCustody=True, cell="QASmoke",
                name="Earn Your Shape SE fast travel " + case, steps=q.steps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("case", choices=("menu", "journey", "rates"))
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with args.output.open("x", encoding="utf-8") as out:
        json.dump(scenario(args.case), out, indent=2)
