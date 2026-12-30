"""Build the two regional gameplay scenarios without launching Skyrim or MO2."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
from zipfile import ZipFile

from actor_scope import NPC
from skyui import page
from steps import PLAYER, Sequence
from vr_gameplay import scenario as vr_gameplay

LP = "LivingPhysique"
ARCHERY, BLOCKS = 144, 210  # Both give 1.008 arm load before the common daily cap.
ARM_KEYS = ("ArmsBiceps", "ArmsBicepsBack", "ArmsFore")


def band(value, tolerance=.000021):
    return {"min": value - tolerance, "max": value + tolerance}


def simulate(installer, native, edition):
    sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/regional"))
    from trajectories import kernel

    with ZipFile(installer) as package:
        settings = json.loads(package.read("10 Modes/off/SKSE/Plugins/LivingPhysique/settings.json"))
        profiles = [json.loads(package.read(p)) for p in package.namelist()
                    if p.startswith(("00 Runtime/", "30 Training/regional/")) and "/profiles/" in p
                    and p.endswith(".json")]
    if {p["id"] for p in profiles} != {"3ba", "himbo", "cbbe", "bhunp"} or len(profiles) != 4:
        raise ValueError("Expected four profiles in the regional install")
    if edition == "vr":
        settings["femaleProfile"] = "cbbe"
    with kernel([str(native.resolve(strict=True))]) as run:
        def apply(profile, activity, units):
            base = dict(schema=1, day=0, config=dict(settings=settings, profiles=profiles), profile=profile)
            state = run(dict(base, op="initial"))["state"]
            if len(state) != 336:
                raise ValueError("Expected a regional training state")
            return run(dict(base, op="activity", state=state, activity=activity, units=units))

        if edition == "se":
            return se(apply("himbo", "archery", ARCHERY), apply("himbo", "block", BLOCKS),
                      settings["morphEpsilon"])
        forearm = apply("himbo", "swim", 600)["morphs"]["ArmsFore"]
        upper_arm = apply("cbbe", "swim", 600)["morphs"]["MuscleArms"]
        doc = vr_gameplay(swim=(band(forearm, .0002), band(upper_arm, .0002)))
        doc["name"] = "Earn Your Shape VR regional gameplay"
        return doc


def se(archery, blocking, epsilon):
    # SKEE keeps the old value when the requested change is below epsilon.
    # Require every independently measured channel to clear that threshold.
    for case in (archery, blocking):
        for key in ARM_KEYS:
            if not abs(case["morphs"][key]) > epsilon:
                raise ValueError(f"{key} does not exceed morphEpsilon at the requested load")

    def compare(stage, trained):
        for subject, case in ((PLAYER, archery), (NPC, blocking)):
            actor = {"form": subject}
            label = stage + (" player" if subject == PLAYER else " NPC")
            condition = band(case["regions"]["arms"]["condition"]) if trained else 0.
            forearm = band(case["morphs"]["ArmsFore"]) if trained else 0.
            q.call(label + " arm condition", "LPReleaseRead", "ArmCondition", [actor], condition, poll=True)
            q.call(label + " RaceMenu active", "LPReleaseRead", "Forearm", [actor], forearm, poll=True)
            if trained:
                for key in ARM_KEYS:
                    q.call(label + " " + key, "NiOverride", "GetBodyMorph",
                           [actor, key, "LivingPhysique.Morphs"], band(case["morphs"][key]))

    if (abs(archery["regions"]["arms"]["condition"] - blocking["regions"]["arms"]["condition"]) > 1e-6
            or archery["morphs"]["ArmsBiceps"] <= blocking["morphs"]["ArmsBiceps"]
            or archery["morphs"]["ArmsBicepsBack"] >= blocking["morphs"]["ArmsBicepsBack"]):
        raise ValueError("Expected matched arm load with different biceps and triceps responses")
    q = Sequence("se")
    q.step("Disposable world", "inspect", {"kind": "scene"}, {"playerLoaded": True, "cell.editorId": "QASmoke"})
    q.save_and_reload("start")
    q.await_value("Tracked player", "Tracked", True)
    q.call("Player sex", "ActorBase", "GetSex", [], 0, subject="0x00000007")
    q.call("Ready", LP, "IsReady", [], True)
    q.wait("SkyUI registration", 4.)
    page(q, 0, (1, 2, 0), scopes=(1, 2))
    q.await_value("Muscle-only mode", "Source", "off")
    q.call("Include ordinary NPCs", LP, "GetActorScope", [], 2)
    q.call("Move Faendal", "ObjectReference", "MoveTo", [{"form": PLAYER}, 100., 0., 0., True], subject=NPC)
    q.wait("NPC loading", 2.)
    q.call("Loaded NPC", "ObjectReference", "Is3DLoaded", [], True, subject=NPC)
    q.call("Keep NPC still", "Actor", "SetRestrained", [True], subject=NPC)
    q.call("Tracked NPC", "LPReleaseRead", "Tracked", [{"form": NPC}], True, poll=True)
    q.wait("eligibility", 1.5)
    compare("neutral", False)
    q.call(f"{ARCHERY} archery events", LP, "SubmitActivity", ["archery", float(ARCHERY)], True)
    q.call(f"{BLOCKS} blocking events", LP, "SubmitActivityFor", [{"form": NPC}, "block", float(BLOCKS)], True)
    compare("trained", True)
    q.save_and_reload("training")
    q.await_value("Player restored", "Tracked", True)
    q.call("Restored NPC", "LPReleaseRead", "Tracked", [{"form": NPC}], True, poll=True)
    q.wait("RaceMenu load", 1.5)
    compare("loaded", True)
    q.call("Restore actor scope", LP, "SetActorScope", [0], True)
    q.call("Untracked NPC has no EYS morph", "LPReleaseRead", "Forearm", [{"form": NPC}], 0., poll=True)
    q.call("Enable nutrition", LP, "SetNutritionMode", [1], True)
    q.await_value("Standalone nutrition", "Source", "standalone")
    q.meals(3)
    q.await_value("Player meals", "Reserve", {"min": .067, "max": .072})
    q.call("Restore nutrition", LP, "ResetNutritionMode", [], True)
    q.await_value("Original nutrition", "Source", "off")
    return dict(schemaVersion=1, requireSaveCustody=True, cell="QASmoke",
                name="Earn Your Shape SE regional training", steps=q.steps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("edition", choices=("se", "vr"))
    parser.add_argument("output", type=Path)
    parser.add_argument("--installer", required=True, type=Path)
    parser.add_argument("--native", required=True, type=Path)
    args = parser.parse_args()
    generated = simulate(args.installer, args.native, args.edition)
    with args.output.open("x", encoding="utf-8") as stream:
        json.dump(generated, stream, indent=2)
