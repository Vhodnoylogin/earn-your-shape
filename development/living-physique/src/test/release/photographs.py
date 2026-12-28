"""Build a disposable QASmoke scenario. This module never starts Skyrim or MO2."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

from steps import BASE, PLAYER, Sequence as BaseSequence

VIEWS = {
    "front": (6, 104.0, .75),
    "angle": (-22, 122.0, .713),
    "side": (64, 126.0, .703),
    "full": (8, 180.0, .527),
    "other": (-48, 117.0, .67),
    "torso": (0, 103.0, .715),
    "back": (155, 128.0, .655),
}


class Sequence(BaseSequence):
    def camera(self, label, action, checks=None, **kwargs):
        self.step(label, "camera", dict(action=action, **kwargs), checks)

    def setup(self):
        self.checkpoint(0)
        self.await_value("Tracked player", "Tracked", True)
        self.call("Active session", "LivingPhysique", "IsReady", [], True)
        self.await_value("Muscle only", "Source", "off")
        self.call("Male adult fixture", "ActorBase", "GetSex", [], 0, subject=BASE)
        self.call("Initial weight", "ActorBase", "GetWeight", [], 75, subject=BASE)
        self.call("One initialized SkinTone mask", "Game", "GetNumTintsByType", [6], 1)
        self.call("Initial skin tone", "Game", "GetTintMaskColor", [6, 0])
        self.camera("Initial camera", "get", {"freeCam": False, "showMenus": True})
        self.camera("Switch to third person", "setPov", pov="third")
        self.wait("third person", 1.0)
        # The caller pins both HIMBO Nevernude weights and the paired TRI
        # through MO2. No body or texture can be supplied by a test fixture.
        self.call("Reveal Nevernude boxers", "Actor", "UnequipAll", [], subject=PLAYER)
        self.wait("body rebuild", 2.5)
        self.await_value("Neutral key", "Forearm", 0)

    def plates(self, label, views):
        self.camera("Photo mode " + label, "freecam", on=True)
        camera = {"freeCam": True, "freeCamOwned": True}
        self.camera("Check HUD before " + label, "get", {**camera, "showMenus": True})
        self.step("Hide HUD for " + label, "console", {"action": "exec", "command": "tm"})
        clean = {**camera, "showMenus": False}
        self.camera("Confirm hidden HUD " + label, "get", clean)
        for view in views:
            angle, distance, height = VIEWS[view]
            key = label + "-" + view
            self.camera("Aim " + key, "frame", formId=PLAYER, distance=distance,
                        eyeHeight=height, pitchDeg=0., aroundDeg=angle)
            self.wait("stable frame " + key, .65)
            self.camera("Before " + key, "get", clean)
            self.wait("LP-photo-" + self.label + "-" + key, 3.1)
            self.camera("After " + key, "get", clean)
        # Every command executes once. An unexpected HUD state fails the
        # sequence before another toggle can be sent.
        self.step("Restore HUD " + label, "console", {"action": "exec", "command": "tm"})
        self.camera("Confirm HUD " + label, "get", {**camera, "showMenus": True})
        self.camera("Leave free camera " + label, "freecam", on=False)
        self.camera("Released " + label, "get", {"freeCam": False, "freeCamOwned": False, "showMenus": True})

    def train(self):
        for day in range(1, 31):
            self.day(day)
            self.call(f"Swim workout {day}", "LivingPhysique", "SubmitActivity", ["swim", 600.], True)
            if day in (1, 5, 10, 15, 20, 25, 30):
                value = 1 - math.exp(-.12 * day)
                self.await_value(f"Training day {day}", "ArmCondition", {"min": value - .015, "max": value + .01})
        self.await_value("Trained key", "Forearm", {"min": .99, "max": 1.001})
        self.wait("trained model", 2.)

    def rest(self):
        for day in range(32, 91, 2):
            self.day(day)
        self.await_value("Sixty inactive days", "ArmCondition", {"min": -.77, "max": -.73})
        self.await_value("Detrained key", "Forearm", {"min": -.49, "max": -.44})
        self.wait("rested model", 2.)

    def food(self, views):
        """Exercise the normal food event path on a trained character at a fixed weight."""
        belly = [{"form": PLAYER}, "TorsoBellyChub", "LivingPhysique.Morphs"]
        self.call("Use standalone nutrition", "LivingPhysique", "SetNutritionMode", [1], True)
        self.await_value("Meals count", "Source", "standalone")
        self.await_value("Initial reserve", "Reserve", {"min": -.004, "max": .001})
        self.call("Initial belly", "NiOverride", "GetBodyMorph", belly, 0.)
        self.plates("balanced", views)
        self.meals(42)
        self.await_value("Surplus reserve", "Reserve", {"min": .97, "max": 1.})
        self.wait("surplus morph application", 4.)
        self.call("Surplus belly", "NiOverride", "GetBodyMorph", belly,
                  {"min": .89, "max": .901})
        self.await_value("Trained under surplus", "Forearm", {"min": .99, "max": 1.001})
        self.wait("surplus model", 2.)
        self.plates("surplus", views)
        self.call("Return to muscle only", "LivingPhysique", "SetNutritionMode", [0], True)
        self.await_value("No nutrition", "Source", "off")
        self.wait("reserve morph removal", 4.)
        self.call("Surplus morph removed", "NiOverride", "GetBodyMorph", belly, 0.)
        self.await_value("Training remains", "Forearm", {"min": .99, "max": 1.001})


def scenario(name, fixture, views, kind="series"):
    if kind not in ("series", "calibrate", "food", "character"):
        raise ValueError("Unknown trial type")
    if (kind == "character") != (fixture is None):
        raise ValueError("Only the new character scenario starts without an owned save")
    if not views or len(set(views)) != len(views) or not all(view in VIEWS for view in views):
        raise ValueError("Expected unique named camera positions")
    series = Sequence(name)
    series.setup()
    if kind == "character":
        series.save_and_reload("begin")
        series.await_value("Actor after character load", "Tracked", True)
        series.call("Skin count after load", "Game", "GetNumTintsByType", [6], 1)
        series.call("Skin tone after load", "Game", "GetTintMaskColor", [6, 0])
        series.camera("Back in third person", "setPov", pov="third")
        series.wait("camera stabilization", 2.1)
        series.plates("created", views)
        return dict(schemaVersion=1, requireSaveCustody=True, startMode="new-game", cell="QASmoke",
                    name="Earn Your Shape SE " + name, steps=series.steps)
    if kind != "food":
        series.plates("neutral", views)
    if kind != "calibrate":
        series.train()
    if kind == "food":
        series.food(views)
    if kind == "series":
        series.plates("trained", views)
        series.rest()
        series.plates("rested", views)
    series.call("Final weight", "ActorBase", "GetWeight", [], 75, subject=BASE)
    series.call("Final skin tone", "Game", "GetTintMaskColor", [6, 0])
    return dict(schemaVersion=1, requireSaveCustody=True, fixture=fixture, cell="QASmoke",
                name="Earn Your Shape SE " + name, steps=series.steps)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trial", type=Path, help="Existing directory with a unique alphanumeric name")
    parser.add_argument("kind", choices=("character", "calibrate", "series", "food"))
    parser.add_argument("views", nargs="+", choices=sorted(VIEWS))
    parser.add_argument("--fixture", type=Path, help="Local JSON with saveStem, essSha256 and skseSha256")
    args = parser.parse_args()
    pair = json.loads(args.fixture.read_bytes()) if args.fixture else None
    doc = scenario(args.trial.name, pair, args.views, args.kind)
    with (args.trial / "scenario.json").open("x", encoding="utf-8") as output:
        json.dump(doc, output, indent=2)
