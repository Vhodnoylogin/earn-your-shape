"""Self-contained mesh/wardrobe regression tests. No game assets or SKSE."""
from __future__ import annotations

import copy
import json
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import numpy as np

DEVELOPMENT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(DEVELOPMENT / "tools/regional"))
import build
import clearance
from meshes import Piece, Shape, binding, geometry
from profiles import RECIPES, encode, regional_profile, reproduce
from wardrobe import screen
from movement import inspect, qualify


def shape(name, family, z=0.0):
    vertices = np.array([[0, 0, z], [1, 0, z], [0, 1, z]], dtype=np.float32)
    delta = np.array([[0, 0, .3]] * 3, dtype=np.float32)
    return Shape(name, vertices, vertices + [0, 0, 1], np.array([[0, 1, 2]]),
                 {control: delta.copy() for control in RECIPES[family]})


def piece(name, *shapes):
    return Piece(name, {s.name: s for s in shapes}, name + ".tri")


def stock(family):
    return build.read_json(DEVELOPMENT / "src/main/resources/profiles" / (family + ".json"))


class WardrobeTests(unittest.TestCase):
    def setUp(self):
        self.body = piece("body", shape("CBBE", "cbbe"))
        self.shirt = shape("shirt", "cbbe", .1)
        self.outfit = piece("outfit", self.shirt)

    def test_checked_weights_and_unchanged_stock(self):
        for family, skin in [("cbbe", "CBBE"), ("himbo", "HIMBO - Body HP"), ("3ba", "3BA")]:
            body = piece("body", shape(skin, family))
            outfit = piece("shirt", shape("fabric", family, .1), shape("remote buckle", family, 12))
            outfit.shapes["remote buckle"].deltas.clear()
            decisions = screen(family, body, [outfit])
            self.assertTrue(all(x["status"] == "regional" and x["outfitWeights"] == [0, 50, 100]
                                for x in decisions.values()))
            orig = stock(family)
            base = copy.deepcopy(orig)
            result = regional_profile(orig, family, set(decisions))
            self.assertEqual(orig, base)
            self.assertEqual(result["outputs"], base["outputs"])
            self.assertEqual(result["matrices"]["nutrition"], base["matrices"]["nutrition"])
            for a, b in zip(base["matrices"]["athletic"]["rows"], result["matrices"]["athletic"]["rows"], strict=True):
                if a["output"] not in decisions:
                    self.assertEqual(a, b)
                    continue
                parent, muscles = RECIPES[family][a["output"]]
                self.assertEqual(a.get("below"), b.get("below"))
                self.assertAlmostEqual(sum(a["above"].values()), sum(b["above"].values()))
                for key in a["above"].keys() - {parent}:
                    self.assertEqual(a["above"][key], b["above"][key])
                self.assertTrue(all(b["above"][key] * a["above"][parent] > 0 for key in muscles))
            with self.assertRaises(ValueError):
                regional_profile(result, family, set(decisions))

    def test_one_shared_arm_control_carries_both_loads(self):
        for selection in ("Arms", "MuscleArms"):
            result = regional_profile(stock("cbbe"), "cbbe", {selection})
            row = next(r for r in result["matrices"]["athletic"]["rows"] if r["output"] == selection)
            self.assertEqual(row["above"]["biceps"], row["above"]["triceps"])
            self.assertEqual(row["above"]["biceps"] < 0, selection == "Arms")

    def test_skin_does_not_stand_in_for_a_missing_cloth_morph(self):
        self.shirt.deltas.pop("ForearmSize")
        outfit = piece("shirt", self.shirt, shape("CBBE", "cbbe"))
        decisions = screen("cbbe", self.body, [outfit])
        self.assertEqual(decisions["ForearmSize"]["status"], "fallback")
        self.assertEqual(decisions["MuscleArms"]["status"], "regional")
        self.assertEqual(decisions["ForearmSize"]["outfitWeights"], [])

    def test_divergent_motion_and_middle_contact(self):
        self.shirt.deltas["MuscleArms"] *= -1
        self.shirt.deltas["CalfSize"] *= 0
        self.shirt.deltas["Back"] *= 10
        self.shirt.deltas["MuscleButt"] *= .02
        cuff = shape("cuff", "cbbe")
        cuff.low[:, 2] -= 3
        cuff.high[:, 2] += 3
        cuff.deltas.pop("ForearmSize")
        result = screen("cbbe", self.body, [self.outfit, piece("extra", cuff)])
        self.assertEqual({k for k, row in result.items() if row["status"] == "regional"}, {"Arms"})
        self.assertEqual(result["MuscleArms"]["status"], "fallback")
        self.assertEqual([block["weight"] for block in result["ForearmSize"]["blockers"]], [50])

    def test_first_person_can_veto_but_cannot_qualify(self):
        first = shape("CBBE", "cbbe")
        first.deltas.pop("MuscleArms")
        result = screen("cbbe", self.body, [self.outfit], piece("first", first))
        self.assertEqual(result["MuscleArms"]["status"], "fallback")
        self.assertEqual(result["ForearmSize"]["status"], "regional")
        empty = piece("empty", shape("buckle", "cbbe", 20))
        result = screen("cbbe", self.body, [empty], piece("first", first))
        self.assertEqual(result["ForearmSize"]["status"], "unobserved")

    def test_missing_local_body_morph_keeps_other_controls(self):
        self.body.shapes["CBBE"].deltas.pop("MuscleArms")
        result = screen("cbbe", self.body, [self.outfit])
        self.assertEqual(result["MuscleArms"]["status"], "no body morph")
        self.assertEqual(result["ForearmSize"]["status"], "regional")

    def test_inverted_first_person_and_reference_inputs(self):
        first = piece("1stpersonfemalebody", shape("CBBE", "cbbe"))
        full = piece("femalebody", shape("CBBE", "cbbe"))
        with self.assertRaises(ValueError):
            screen("cbbe", first, [self.outfit])
        with self.assertRaises(ValueError):
            screen("cbbe", self.body, [self.outfit], full)
        with self.assertRaises(ValueError):
            screen("cbbe", self.body, [self.outfit], piece("shirt", self.shirt))
        with self.assertRaises(ValueError):
            screen("cbbe", full, [first])

    def test_family_and_binding_are_unambiguous(self):
        with self.assertRaises(ValueError):
            screen("cbbe", self.body, [self.outfit, self.outfit])
        with self.assertRaises(ValueError):
            screen("cbbe", self.body, [piece("wrong", shape("3BA", "3ba"))])
        with self.assertRaises(ValueError):
            screen("himbo", self.body, [self.outfit])
        n = SimpleNamespace(body_tri_bindings=("armor/torso.tri",))
        path = Path("local/meshes/armor/torso.tri")
        self.assertEqual(binding(n, n, path), "armor/torso.tri")
        for links in [(), None, ("armor/other.tri",), ("../torso.tri",), ("armor/torso.tri", "armor/other.tri")]:
            with self.assertRaises(ValueError):
                binding(n, SimpleNamespace(body_tri_bindings=links), path)
        with self.assertRaises(ValueError):
            binding(n, n, Path("local/meshes/other/torso.tri"))

    def test_invalid_indices_topology_and_ambiguous_identity(self):
        make = lambda: SimpleNamespace(duplicate_shape_names=set(), shapes={
            "cloth": SimpleNamespace(verts=self.shirt.low, tris=self.shirt.faces.copy())})
        low, high = make(), make()
        delta = SimpleNamespace(indices=np.array([0]), offsets=np.array([[0, 1, 0]]))
        tri = SimpleNamespace(kind="TRIP", by_shape={"cloth": {"muscleArms": delta}})
        target = {"MuscleArms"}
        self.assertIn("MuscleArms", geometry(low, high, tri, target)["cloth"].deltas)
        high.shapes["cloth"].tris[:] = [[0, 2, 1]]
        with self.assertRaises(ValueError):
            geometry(low, high, tri, target)
        high = make()
        tri.by_shape["cloth"]["MUSCLeARMS"] = delta
        with self.assertRaises(ValueError):
            geometry(low, high, tri, target)
        del tri.by_shape["cloth"]["MUSCLeARMS"]
        for idx in ([3], [-1], [0, 0]):
            delta.indices = np.array(idx)
            with self.assertRaises(ValueError):
                geometry(low, high, tri, target)

    def test_signed_face_guard_subtracts_baseline_and_rechecks_remaining_controls(self):
        # The cuff folds on one changed coefficient. Translation alone cannot cause it.
        self.shirt.deltas["ForearmSize"][1, 0] = -2
        stock_values = dict.fromkeys(self.shirt.deltas, 0.0)
        flipped = dict(stock_values, ForearmSize=1, MuscleButt=.5)
        cases = [("old", flipped, flipped), ("new", stock_values, flipped)]
        info = inspect(self.outfit, cases)
        self.assertEqual((info["stock"], info["added"], info["unsafe"]), (3, 3, ["ForearmSize"]))
        with patch("movement.projections", side_effect=[cases, [("retest", stock_values, stock_values)]]) as run:
            result, passes = qualify("cbbe", stock("cbbe"), {"ForearmSize", "MuscleButt"},
                                     [self.outfit], "unused")
            self.assertEqual(run.call_count, 2)
            self.assertEqual(passes[0]["removedControls"], ["ForearmSize"])
            self.assertEqual(passes[1]["removedControls"], [])
            self.assertEqual(result, regional_profile(stock("cbbe"), "cbbe", {"MuscleButt"}))
        with patch("movement.projections", return_value=cases), self.assertRaises(ValueError):
            qualify("cbbe", stock("cbbe"), {"ForearmSize"}, [self.outfit], "unused")

    def test_cloth_gap_detects_a_crossing_without_a_fold(self):
        skin = shape("CBBE", "cbbe")
        garment = shape("cuff", "cbbe", .1)
        skin.low[:] = [[.1, .1, 0], [.7, .1, 0], [.1, .7, 0]]
        skin.high = skin.low + [0, 0, 1]
        garment.deltas["ForearmSize"] *= .4
        values = dict.fromkeys(skin.deltas, 0.)
        changed = dict(values, ForearmSize=1, MuscleButt=.5)
        result = inspect(piece("gear", skin, garment), [("sleeve", values, changed)])
        self.assertEqual((result["added"], result["addedOutside"], result["anchors"]), (0, 9, 9))
        self.assertEqual(result["unsafe"], ["ForearmSize"])
        garment.deltas["ForearmSize"] = skin.deltas["ForearmSize"]
        same = inspect(piece("gear", skin, garment), [("moves", values, changed)])
        self.assertEqual((same["addedOutside"], same["comparisons"]), (0, 9))
        self.assertIsNone(clearance.anchors(skin.low, skin.faces, garment.low, garment.faces[:, ::-1]))

    def test_outside_ray_is_not_a_contact(self):
        tri = np.array([[[0, 0, 1], [1, 0, 1], [0, 1, 1]]], dtype=float)
        origin = np.array([[.25, .25, 0], [.1, .3, 2], [2., 0., 0.]])
        distances = clearance.distance(origin, np.array([0., 0., 1.]), tri)
        np.testing.assert_allclose(distances, [1., -1., np.nan])

    def test_package_recreates_only_our_values(self):
        for family in RECIPES:
            original = stock(family)
            profile = regional_profile(original, family, set(RECIPES[family]))
            self.assertEqual(reproduce(encode(original), family, encode(profile)), encode(profile))
            for key, value in [("description", "private input"), ("mesh", [[0, 0, 0]])]:
                with self.assertRaises(ValueError):
                    reproduce(encode(original), family, encode(dict(profile, **{key: value})))
            profile["outputs"][0]["maximum"] += .05
            with self.assertRaises(ValueError):
                reproduce(encode(original), family, encode(profile))

    def test_overlay_is_shared_and_cannot_carry_extra_data(self):
        from profiles import checked_overlay
        source = DEVELOPMENT / "src/main/resources/profiles"
        with tempfile.TemporaryDirectory() as temp:
            destination = Path(temp) / "profiles-only"
            profile = regional_profile(stock("cbbe"), "cbbe", {"Arms"})
            build.export({"cbbe": profile}, destination)
            folder = destination / "SKSE/Plugins/LivingPhysique/profiles"
            (folder / "unrelated.nif").write_bytes(b"not a mesh")
            self.assertEqual(checked_overlay(destination, source), {"cbbe": encode(profile)})
            (folder / "cbbe.json").write_bytes(encode(dict(profile, private=True)))
            with self.assertRaises(ValueError):
                checked_overlay(destination, source)
            with self.assertRaises(ValueError):
                checked_overlay(destination / "absent", source)

    def test_publish_only_json_to_new_location(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            destination = root / "overlay"
            build.export({"cbbe": stock("cbbe")}, destination)
            files = [p.relative_to(destination).as_posix() for p in destination.rglob("*") if p.is_file()]
            self.assertEqual(files, ["SKSE/Plugins/LivingPhysique/profiles/cbbe.json"])
            with self.assertRaises(ValueError):
                build.export({"himbo": stock("himbo")}, destination)
            with self.assertRaises(ValueError):
                build.export({"../cbbe": stock("cbbe")}, root / "traversal")
            self.assertFalse((root / "traversal").exists())
            invalid = stock("cbbe")
            invalid["bad"] = float("inf")
            with self.assertRaises(ValueError):
                build.export({"himbo": stock("himbo"), "cbbe": invalid}, root / "partial")
            self.assertFalse((root / "partial").exists())
            with self.assertRaises(ValueError):
                json.loads('{"nif":"a","nif":"b"}', object_pairs_hook=build.unique)


if __name__ == "__main__":
    unittest.main()
