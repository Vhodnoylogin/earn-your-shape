"""Offline checks for the SE OBody trial. No Skyrim, NIF or TRI installation needed."""
from copy import deepcopy
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "release"))
try:
    from check_obody import PHASES, verify
    from obody import GARMENTS, ITEMS, PRESETS, Trial
finally:
    del sys.path[0]


class OBodyTrialTests(unittest.TestCase):
    def test_presets_while_dressed_then_reload_and_return(self):
        for family, (a, b) in PRESETS.items():
            for control in (False, True):
                with self.subTest(family=family, control=control):
                    models = {k: {"shapes": {name: {"indices": [0, 1]}}}
                              for k, name in GARMENTS[family].items()}
                    trial = Trial("case1", family, {family: models}, channels=["probe"], control=control)
                    scenario = trial.plan()
                    steps = scenario["steps"]
                    names = [s["name"] for s in steps]
                    self.assertTrue(scenario["requireSaveCustody"])
                    self.assertEqual(scenario["startMode"], "new-game")
                    self.assertEqual(sum("LP-photo-" in n for n in names), 16 if control else 12)
                    self.assertEqual(sum(n.startswith("Swim ") for n in names), 15)
                    self.assertFalse(any(s["tool"] == "capture" for s in steps))
                    changes = [s for s in steps if s["args"].get("function") == "AssignPresetToActor"]
                    self.assertEqual([s["args"]["args"][1:] for s in changes],
                                     [[p, True, False] for p in (b, a, b, a)])
                    self.assertFalse(any(s.get("poll") for s in changes))
                    start = names.index("Vertices afterA-iron")
                    switch = names.index("Assign trained B")
                    end = names.index("Vertices afterB-iron")
                    self.assertTrue(start < switch < end < names.index("save_game trained"))
                    self.assertEqual(names[switch + 1], "First LP read trained B")
                    self.assertFalse(any(s["args"].get("function") in {"EquipItem", "UnequipAll"}
                                         for s in steps[start:end]))
                    self.assertLess(names.index("load_game trained"), names.index("Output loadedB-base probe"))
                    self.assertLess(names.index("Output loadedB-base probe"), names.index("Assign back to A"))
                    self.assertIn("Vertices returnA-iron", names)

    def test_reject_loss_of_either_owner_and_spurious_movement(self):
        contributions = dict(Arms=-.5, ForearmSize=.3, MuscleArms=.2, MuscleButt=.1)
        phases, keys = {}, {}
        for phase in PHASES:
            before = phase.startswith("before")
            for item in ITEMS if phase != "loadedB" else ("base",):
                label = phase + "-" + item
                phases[label] = [0. if before else .8] * 6
                keys[label] = {name: [0. if before else v, .25 if phase.endswith("A") else .5, 0.]
                               for name, v in contributions.items()}
        meshes = {item: dict(A=dict(changed=42, maxError=.00001), B=dict(changed=42, maxError=.00001),
                             preset=1., restored=0., reload=0.) for item in ITEMS}
        reference = dict(family="CBBE", phases=phases, keys=keys, meshes=meshes, firstReads=[-.5, -.5],
                         outputs={p: contributions.copy() for p in PHASES[2:]}, vanilla=dict(training=0.))
        verify(reference)
        for path in (("firstReads", 0), ("outputs", "loadedB", "Arms"), ("phases", "returnA-iron", 1),
                     ("keys", "afterB-smith", "Arms", 0), ("keys", "afterA-base", "Arms", 1),
                     ("keys", "loadedB-base", "MuscleArms", 2), ("meshes", "base", "reload"),
                     ("meshes", "iron", "restored"), ("meshes", "smith", "B", "maxError"),
                     ("vanilla", "training")):
            with self.subTest(path=path), self.assertRaises(ValueError):
                damaged = deepcopy(reference)
                target = damaged
                for part in path[:-1]:
                    target = target[part]
                target[path[-1]] += .05
                verify(damaged)
