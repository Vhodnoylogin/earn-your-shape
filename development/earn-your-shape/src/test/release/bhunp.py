"""Disposable BHUNP NeverNude scenarios. No launch or installation code."""
from __future__ import annotations

from steps import APPLE, PLAYER, Sequence

NPC = "0x0001A69A"  # Ysolda
ACTOR = {"form": NPC}
CONTROL = ("Biceps", "ForearmSize", "BackWing", "RectusFemoris", "MuscleButt")
LP = "LivingPhysique"


class Trial(Sequence):
    def __init__(self, indices):
        super().__init__("BHUNP")
        self.indices = indices

    def sample(self, name):
        self.sample_shape(name, NPC, "BaseShape", self.indices)

    def read_morph(self, stage, key, expected=None):
        if expected:
            expected = {"min": expected - .00008, "max": expected + .00008}
        self.call(stage + " " + key, "NiOverride", "GetBodyMorph",
                  [ACTOR, key, "LivingPhysique.Morphs"], expected)

    def workout(self, expected):
        self.sample("baseline")
        for key in CONTROL:
            self.read_morph("baseline", key, 0.)
        self.call("NPC 600 seconds swim input", LP, "SubmitActivityFor", [ACTOR, "swim", 600.], True)
        self.call("Trained condition", "LPReleaseRead", "ArmCondition", [ACTOR],
                  {"min": .113, "max": .114}, poll=True)
        self.wait("RaceMenu mesh update", 2.5)
        for key in sorted(expected):
            self.read_morph("trained", key, expected[key])
        self.sample("trained")
        self.await_value("Player independent", "ArmCondition", 0.)
        self.call("Pause actor", LP, "SetActorScope", [0], True)
        self.wait("clear owned keys", 2.5)
        for key in CONTROL:
            self.read_morph("cleared", key, 0.)
        self.sample("cleared")
        self.call("Resume actor", LP, "SetActorScope", [2], True)
        self.wait("reapply after scope change", 3.)
        for key in CONTROL:
            self.read_morph("resumed", key, expected[key])
        self.sample("resumed")
        self.call("Player-only restored", LP, "SetActorScope", [0], True)
        self.wait("last clear", 1.5)
        self.call("Scope restored", LP, "GetActorScope", [], 0)

    def diet(self, names, settle_mode):
        def inventory(stage):
            self.call("Apple count " + stage, "ObjectReference", "GetItemCount", [apple], subject=NPC)

        def probe(stage):
            self.wait("RaceMenu " + stage, 6.)
            self.call("Nutrition " + stage, "LPReleaseRead", "Reserve", [ACTOR])
            self.call("Arm " + stage, "LPReleaseRead", "ArmCondition", [ACTOR])
            for key in sorted(names):
                self.read_morph(stage, key)
            self.sample(stage)

        self.sample("neutral")
        self.call("Enable standalone", LP, "SetNutritionMode", [1], True)
        self.call("NPC has nutrition", "LPReleaseRead", "Source", [ACTOR], "standalone", poll=True)
        if settle_mode:
            self.wait("0.3.1 NPC eligibility after mode change", 2.5)
        self.call("Neutral reserve", "LPReleaseRead", "Reserve", [ACTOR], {"max": .001, "min": -.003})
        apple = {"form": APPLE}
        inventory("before")
        self.call("Give six apples", "ObjectReference", "AddItem", [apple, 6, True], subject=NPC)
        inventory("supplied")
        for index in range(1, 7):
            self.call(f"Eat {index}", "Actor", "EquipItem", [apple, False, True], subject=NPC)
            # Inventory removal precedes deferred meal processing. Wait only on the getter.
            target = index / (3 * 14)
            self.call(f"Meal {index} credited", "LPReleaseRead", "Reserve", [ACTOR],
                      {"min": target - .003, "max": target + .001}, poll=True)
        inventory("eaten")
        probe("fed")
        for day in range(2, 17, 2):
            self.day(day)
        self.checkpoint(16)
        self.call("Timescale back to normal", "GlobalVariable", "GetValue", [], 20., subject="0x0000003A")
        self.call("Actor still loaded", "ObjectReference", "Is3DLoaded", [], True, subject=NPC)
        # A stationary non-follower is sampled every 15 real seconds even under fast game time.
        self.call("NPC caught up", "LPReleaseRead", "Reserve", [ACTOR],
                  {"min": -1., "max": -.99}, poll=True)
        probe("low")
        self.call("Mechanical effect off", LP, "SetActorScope", [0], True)
        self.wait("clear all effects", 3.)
        self.sample("cleared")
        self.call("Return to file mode", LP, "ResetNutritionMode", [], True)
        self.await_value("Reset confirmed", "Source", "off")


def scenario(indices, expected, *, diet, settle_mode=False):
    q = Trial(indices)
    q.step("Disposable world", "inspect", {"kind": "scene"}, {"playerLoaded": True, "cell.editorId": "QASmoke"})
    q.save_and_reload("begin")
    q.await_value("Tracked player", "Tracked", True)
    q.call("Ready", LP, "IsReady", [], True)
    q.call("Stock mode", LP, "GetNutritionMode", [], 0)
    q.call("File scope", LP, "GetActorScope", [], 0)
    q.call("Adult Nord base sex", "ActorBase", "GetSex", [], 1, subject="0x00013BAB")
    q.call("Bring Ysolda", "ObjectReference", "MoveTo", [dict(form=PLAYER), 117., 0., 0., True], subject=NPC)
    q.wait("actor to load", 2.)
    q.call("Model loaded", "ObjectReference", "Is3DLoaded", [], True, subject=NPC)
    q.call("Keep stationary", "Actor", "SetRestrained", [True], subject=NPC)
    q.call("Restrict outfit to base NeverNude", "Actor", "UnequipAll", [], subject=NPC)
    q.wait("body to load", 2.)
    q.call("Track nearby actors", LP, "SetActorScope", [2], True)
    q.call("Female tracked", "LPReleaseRead", "Tracked", [ACTOR], True, poll=True)
    q.wait("activation", 2.)
    q.call("Initial condition", "LPReleaseRead", "ArmCondition", [ACTOR], 0.)
    if diet:
        q.diet(expected, settle_mode)
    else:
        q.workout(expected)
    name = "Earn Your Shape SE BHUNP " + ("nutrition" if diet else "NPC")
    return dict(schemaVersion=1, requireSaveCustody=True, cell="QASmoke", name=name, steps=q.steps)
