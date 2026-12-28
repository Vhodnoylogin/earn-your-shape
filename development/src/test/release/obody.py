"""Generate disposable SE scenarios. No game launch or installation code."""

from __future__ import annotations

import hashlib
import json
import math

from photographs import Sequence
from steps import BASE, PLAYER

ACTOR = {"form": PLAYER}
ITEMS = {"base": None, "smith": "0x0005B69F", "iron": "0x00012E49"}
MINER = "0x00080697"
CONTROL_POINTS = list(range(0, 384, 8))
PRESETS = {
    "HIMBO": ("HIMBO Default", "HIMBO Five"),
    "CBBE": ("CBBE Slim", "CBBE Strong"),
    "3BA": ("CBBE Slim", "CBBE Strong"),
}
GARMENTS = {
    "HIMBO": {"base": "HIMBO - Body HP", "smith": "TorsoRig", "iron": "_Cuirass_1"},
    "CBBE": {"base": "CBBE", "smith": "BlackSmithTorso", "iron": "IronArmor"},
    "3BA": {"base": "3BA", "smith": "BlackSmithTorso", "iron": "IronArmor"},
}


def polling():
    doc = dict(schemaVersion=1, editions=["se"], script="LPReleaseRead",
               reads=dict(Tracked="bool", Source="string", ArmCondition="float"))
    payload = json.dumps(doc, sort_keys=True, separators=(",", ":")).encode()
    return dict(document=doc, sha256=hashlib.sha256(payload).hexdigest(), actors=[PLAYER])


class Trial(Sequence):
    def __init__(self, name, family, shapes, smoke=False, *, channels=(), control=False):
        super().__init__(name)
        self.family = family
        self.male = family == "HIMBO"
        self.shapes = shapes[family]
        self.smoke = smoke
        self.channels = tuple(channels)
        self.control = control and not smoke

    def setup_player(self):
        self.checkpoint(0)
        # Direct COC from the main menu can reach QASmoke without sending
        # kNewGame. Use a known save/load boundary to initialize SKSE plugins.
        if self.smoke:
            self.save_and_reload("begin")
        self.await_value("Player initialized", "Tracked", True)
        self.call("Ready", "LivingPhysique", "IsReady", [], True)
        self.await_value("Nutrition off", "Source", "off")
        # OBody NG 5.2.2 ships an ESL-flagged ESP. Its combined SKSE
        # index can exceed 255, which is the sentinel for a missing plugin.
        self.call("OBody plugin", "Game", "GetModByName", ["OBody.esp"], {"min": 256, "max": 4351})
        db = "GetMaleDatabaseSize" if self.male else "GetFemaleDatabaseSize"
        self.call("OBody presets", "OBodyNative", db, [], {"min": 2})
        # The female profiles start with the game's female Nord preset. A
        # runtime sex change can leave the previous face and beard attached.
        self.call("Initial player sex", "ActorBase", "GetSex", [], int(not self.male), subject=BASE)
        self.camera("Initial POV", "get", {"freeCam": False, "showMenus": True})
        self.camera("Third person", "setPov", pov="third")
        self.wait("third person", 1.)
        self.call("Verify player sex", "ActorBase", "GetSex", [], int(not self.male), subject=BASE)
        self.call("Actor weight", "ActorBase", "GetWeight", [], subject=BASE)
        self.call("Skin tone count", "Game", "GetNumTintsByType", [6])
        self.call("Remove starting outfit", "Actor", "UnequipAll", [], subject=PLAYER)
        self.wait("NeverNude model", 3.)
        for key, item in ITEMS.items():
            if item:
                self.call("Provide " + key, "ObjectReference", "AddItem", [{"form": item}, 1, True], subject=PLAYER)
        if self.control:
            self.call("Provide vanilla control", "ObjectReference", "AddItem",
                      [{"form": MINER}, 1, True], subject=PLAYER)
        self.await_value("Untrained", "ArmCondition", 0.)

    def assign(self, label, name):
        self.call("Assign " + label, "OBodyNative", "AssignPresetToActor",
                  [ACTOR, name, True, False], True)
        self.call("First LP read " + label, "NiOverride", "GetBodyMorph",
                  [ACTOR, "ArmsFore" if self.male else "Arms", "LivingPhysique.Morphs"])
        self.wait("OBody " + label, 2.5)
        self.call("Assigned " + label, "OBodyNative", "GetPresetAssignedToActor", [ACTOR], name)

    def change(self, key):
        if key == "base":
            self.call("Remove clothing", "Actor", "UnequipAll", [], subject=PLAYER)
        else:
            self.call("Wear " + key, "Actor", "EquipItem", [{"form": ITEMS[key]}, False, True], subject=PLAYER)
        self.wait("outfit " + key, 2.5)

    def geometry(self, label, key):
        args = dict(extension="autotest.geometry", version="1.0.2", operation="sample",
                    request=dict(targetFormId=int(PLAYER, 16)))
        checks = {"result.actor.form": int(PLAYER, 16), "result.geometry.status": "inventory",
                  "result.truncated": False}
        self.step("Inventory " + label, "test-extension", args, checks)
        if key == "miner":
            shape = "MinerClothes" if self.male else "FemaleMinerClothes"
            indices = CONTROL_POINTS
        else:
            shape = GARMENTS[self.family][key]
            indices = self.shapes[key]["shapes"][shape]["indices"]
        selection = dict(name=shape, indices=indices, topology=True)
        sample = dict(args, request=dict(args["request"], selection=selection))
        self.step("Vertices " + label, "test-extension", sample,
                  {"result.actor.form": int(PLAYER, 16), "result.truncated": False})

    def record(self, phase, key, preset, views=()):
        label = phase + "-" + key
        self.call("Outfit " + label, "LPOBodyRead", "Torso", [ACTOR], int(ITEMS[key] or "0", 16))
        self.call("Preset " + label, "OBodyNative", "GetPresetAssignedToActor", [ACTOR], preset)
        self.call("Regions " + label, "LPOBodyRead", "Regions", [ACTOR])
        channels = (["ArmsFore", "ArmsBicepsBack", "LegsCalfSize", "TorsoMass"] if self.male else
                    ["Arms", "ForearmSize", "MuscleArms", "MuscleButt"])
        for channel in channels:
            self.call("Keys " + label + " " + channel, "LPOBodyRead", "Contributions", [ACTOR, channel])
        if key == "base" and phase in ("afterA", "afterB", "loadedB", "returnA"):
            for channel in self.channels:
                self.call("Output " + label + " " + channel, "NiOverride", "GetBodyMorph",
                          [ACTOR, channel, "LivingPhysique.Morphs"])
        self.geometry(label, key)
        if views:
            self.plates(label, views)
        if self.control and key == "smith" and phase in ("beforeA", "beforeB", "afterA", "afterB"):
            # The next step changes or removes the outfit in each of these phases.
            self.miner(phase, preset, views)

    def miner(self, phase, preset, views):
        label = phase + "-miner"
        self.call("Wear " + label, "Actor", "EquipItem", [{"form": MINER}, False, True], subject=PLAYER)
        self.wait("vanilla control " + label, 2.5)
        self.call("Outfit " + label, "LPOBodyRead", "Torso", [ACTOR], int(MINER, 16))
        self.call("Preset " + label, "OBodyNative", "GetPresetAssignedToActor", [ACTOR], preset)
        self.call("Regions " + label, "LPOBodyRead", "Regions", [ACTOR])
        self.call("Arm " + label, "LPOBodyRead", "Contributions",
                  [ACTOR, "ArmsFore" if self.male else "Arms"])
        self.geometry(label, "miner")
        if views:
            self.plates(label, views)

    def exercise(self, days):
        for day in range(1, days + 1):
            self.day(day)
            self.call(f"Swim {day}", "LivingPhysique", "SubmitActivity", ["swim", 600.], True)
            if day in (1, days):
                arm = 1. - math.exp(-.12 * day)
                self.await_value(f"Arms day {day}", "ArmCondition", {"min": arm - .013, "max": arm + .012})
        self.wait("last morph tick", 5.)

    def calibrate(self):
        a, b = PRESETS[self.family]
        self.assign("initial A", a)
        self.record("beforeA", "base", a)
        self.change("smith")
        self.record("beforeA", "smith", a)
        self.change("iron")
        self.record("beforeA", "iron", a)
        self.assign("switch B", b)
        self.record("beforeB", "iron", b)
        self.change("base")
        self.exercise(1)
        self.record("afterB", "base", b)
        self.assign("return A", a)
        self.record("returnA", "base", a)

    def compare(self, days, views):
        a, b = PRESETS[self.family]
        self.assign("baseline B", b)
        self.record("beforeB", "base", b, views)
        for key in ("smith", "iron"):
            self.change(key)
            self.record("beforeB", key, b, views)
        self.assign("baseline A", a)
        self.record("beforeA", "iron", a, views)
        for key in ("smith", "base"):
            self.change(key)
            self.record("beforeA", key, a, views)
        self.exercise(days)
        self.record("afterA", "base", a, views)
        for key in ("smith", "iron"):
            self.change(key)
            self.record("afterA", key, a, views)
        # Switch while dressed. Measure the same armor before touching it.
        self.assign("trained B", b)
        self.record("afterB", "iron", b, views)
        for key in ("smith", "base"):
            self.change(key)
            self.record("afterB", key, b, views)
        self.save_and_reload("trained")
        self.await_value("Tracked after load", "Tracked", True)
        self.wait("loaded body", 5.)
        self.camera("Loaded third person", "setPov", pov="third")
        self.wait("loaded camera", 1.)
        self.record("loadedB", "base", b)
        self.assign("back to A", a)
        self.record("returnA", "base", a)
        for key in ("smith", "iron"):
            self.change(key)
            self.record("returnA", key, a)

    def plan(self, days=15, views=("full",)):
        self.setup_player()
        if self.smoke:
            self.calibrate()
        else:
            self.compare(days, views)
        self.call("Final sex", "ActorBase", "GetSex", [], int(not self.male), subject=BASE)
        self.call("Final weight", "ActorBase", "GetWeight", [], subject=BASE)
        self.call("Final skin tone count", "Game", "GetNumTintsByType", [6])
        self.call("Final timescale", "GlobalVariable", "GetValue", [], 20., subject="0x0000003A")
        scenario = dict(schemaVersion=1, requireSaveCustody=True, cell="QASmoke",
                        name=f"Living Physique OBody {self.family} {self.label}", steps=self.steps)
        if not self.smoke:
            scenario["startMode"] = "new-game"
        return scenario
