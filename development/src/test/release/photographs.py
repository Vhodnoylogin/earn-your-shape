"""Build a disposable QASmoke scenario. This module never starts Skyrim or MO2."""
from __future__ import annotations

import math

PLAYER = "0x00000014"
BASE = "0x00000007"
VIEWS = {
    "front": (0, 162.0, .53),
    "angle": (35, 119.0, .67),
    "side": (90, 128.0, .65),
    "other": (-48, 117.0, .67),
    "torso": (0, 103.0, .715),
    "back": (155, 128.0, .655),
}


class Sequence:
    def __init__(self, label: str):
        if not label.isalnum():
            raise ValueError("Use a unique alphanumeric trial name")
        self.label = label
        self.steps = []

    def step(self, name, tool, args, checks=None, poll=False):
        row = dict(name=name, tool=tool, args=args, timeout=25)
        if checks:
            row["assert"] = [
                {"path": path, op: value}
                for path, expected in checks.items()
                for op, value in (expected if isinstance(expected, dict) else dict(equals=expected)).items()
            ]
        else:
            row["observe"] = True
        if poll:
            row["poll"] = True
        self.steps.append(row)

    def call(self, name, script, function, args, expected=None, *, subject=None, poll=False):
        params = dict(action="call", script=script, function=function, args=args, timeoutMs=10000)
        checks = {"called": True}
        if expected is not None:
            checks["returned"] = expected
        if subject is not None:
            params["self"] = dict(form=subject)
        self.step(name, "papyrus", params, checks, poll=poll)

    def await_value(self, name, read, expected):
        self.call(name, "LPReleaseRead", read, [dict(form=PLAYER)], expected, poll=True)

    def wait(self, reason, seconds):
        self.call("Wait for " + reason, "LPReleaseRead", "Settle", [seconds], True)

    def camera(self, label, action, checks=None, **kwargs):
        self.step(label, "camera", dict(action=action, **kwargs), checks)

    def checkpoint(self, day):
        self.step(f"Calendar day {day}", "inspect", {"kind": "scene"}, {
            "daysPassed": {"min": day + .3, "max": day + .66},
            "cell.editorId": "QASmoke", "playerLoaded": True,
        })

    def setup(self):
        self.checkpoint(0)
        self.await_value("Tracked player", "Tracked", True)
        self.call("Active session", "LivingPhysique", "IsReady", [], True)
        self.await_value("Muscle only", "Source", "off")
        self.call("Male adult fixture", "ActorBase", "GetSex", [], 0, subject=BASE)
        self.call("Initial weight", "ActorBase", "GetWeight", [], 100, subject=BASE)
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

    def day(self, number):
        self.call(f"Accelerated day {number}", "LPReleaseClock", "AdvanceTo", [number + .36], True)
        if number in (1, 30, 90):
            self.checkpoint(number)
            self.call(f"Restore timescale {number}", "GlobalVariable", "GetValue", [], 20., subject="0x0000003A")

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


def scenario(name, fixture, views, calibration=False):
    if not views or len(set(views)) != len(views) or not all(view in VIEWS for view in views):
        raise ValueError("Expected unique named camera positions")
    series = Sequence(name)
    series.setup()
    series.plates("neutral", views)
    if not calibration:
        series.train()
        series.plates("trained", views)
        series.rest()
        series.plates("rested", views)
    series.call("Final weight", "ActorBase", "GetWeight", [], 100, subject=BASE)
    return dict(schemaVersion=1, requireSaveCustody=True, fixture=fixture, cell="QASmoke",
                name="Living Physique SE " + name, steps=series.steps)
