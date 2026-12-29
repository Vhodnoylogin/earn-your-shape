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
import preview
from alignment import align, relative_frame
from flexion import bend, joints
from meshes import Piece, Shape, binding, geometry
from profiles import EXTRA, RECIPES, encode, regional_profile, reproduce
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
            check = screen(family, body, [outfit])
            decisions = {name: check[name] for name in RECIPES[family]}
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

    def test_optional_channels_require_both_body_meshes_and_clothing(self):
        for family, skin in [("himbo", "HIMBO - Body"), ("cbbe", "CBBE"), ("3ba", "3BA")]:
            control = next(iter(EXTRA[family]))
            a = shape(skin, family)
            b = shape("HIMBO - First" if family == "himbo" else skin, family)
            c = shape("cloth", family, .1)
            body, first, outfit = piece("body", a), piece("first", b), piece("outfit", c)

            def state(fp=first):
                return screen(family, body, [outfit], fp)[control]["status"]

            sample = next(iter(a.deltas.values()))
            self.assertEqual(state(), "no body morph")
            a.deltas[control] = sample
            self.assertEqual(state(None), "no first person morph")
            self.assertEqual(state(), "no first person morph")
            b.deltas[control] = sample
            self.assertEqual(state(), "fallback")
            c.deltas[control] = sample
            self.assertEqual(state(), "regional")
            start = stock(family)
            all_controls = RECIPES[family].keys() | EXTRA[family].keys()
            candidate = regional_profile(start, family, all_controls)
            self.assertEqual(reproduce(encode(start), family, encode(candidate)), encode(candidate))
            self.assertEqual(candidate["outputs"][:len(start["outputs"])], start["outputs"])
            for row in candidate["outputs"][len(start["outputs"]):]:
                self.assertEqual(row["minimum"], 0)
                self.assertAlmostEqual(sum(EXTRA[family][row["name"]].values()), row["maximum"])
            with self.assertRaises(ValueError):
                regional_profile(start, family, set(EXTRA[family]))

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
        with patch("movement.projections", side_effect=[cases, cases, [("retest", stock_values, stock_values)]]) as run:
            result, passes = qualify("cbbe", stock("cbbe"), {"ForearmSize", "MuscleButt"},
                                     [self.outfit], "unused")
            self.assertEqual(run.call_count, 3)
            self.assertEqual(passes[0]["reducedControls"], ["ForearmSize"])
            self.assertEqual(passes[1]["removedControls"], ["ForearmSize"])
            self.assertEqual(passes[2]["removedControls"], [])
            self.assertEqual(result, regional_profile(stock("cbbe"), "cbbe", {"MuscleButt"}))
        with patch("movement.projections", return_value=cases), self.assertRaises(ValueError):
            qualify("cbbe", stock("cbbe"), {"ForearmSize"}, [self.outfit], "unused")

    def test_counteracting_and_coupled_controls_on_reversed_faces(self):
        old = dict.fromkeys(self.shirt.deltas, 0.)
        new = dict(old, MuscleArms=1., ForearmSize=1.)
        # Their sum reverses the face. The forearm motion actually reduces
        # the turn. Reinstating the stock forearm would make the fold worse.
        a = self.shirt.deltas["MuscleArms"]
        b = self.shirt.deltas["ForearmSize"]
        a[1] += [-3, 0, 1]
        b[1] += [1, 0, 0]
        cases = [("sleeve", old, new)]
        self.assertEqual(inspect(self.outfit, cases)["unsafe"], ["MuscleArms"])
        # When both displacements individually turn the face 180 degrees
        # there is no marginal improvement. Keep both in the fallback.
        a[1] = b[1] = [-1.2, 0, .3]
        self.assertEqual(inspect(self.outfit, cases)["unsafe"], ["ForearmSize", "MuscleArms"])

    def test_lower_tier_must_be_remeasured_and_reproducible(self):
        self.shirt.deltas["ForearmSize"][1, 0] = -2
        original = dict.fromkeys(self.shirt.deltas, 0.)
        trials = [[("full", original, dict(original, ForearmSize=1))],
                  [("quarter", original, dict(original, ForearmSize=.25))]]
        cfg = stock("cbbe")
        approved = {"ForearmSize", "MuscleButt"}
        with patch("movement.projections", side_effect=trials):
            result, passes = qualify("cbbe", cfg, approved, [self.outfit], "unused")
        self.assertEqual(passes[0]["reducedControls"], ["ForearmSize"])
        self.assertEqual(result, regional_profile(cfg, "cbbe", approved, {"ForearmSize"}))
        self.assertEqual(reproduce(encode(cfg), "cbbe", encode(result)), encode(result))
        full = regional_profile(cfg, "cbbe", approved)
        for a, b in zip(full["matrices"]["athletic"]["rows"], result["matrices"]["athletic"]["rows"], strict=True):
            if a["output"] == "ForearmSize":
                self.assertEqual(a["above"]["forearms"], b["above"]["forearms"] * 4)
                self.assertAlmostEqual(sum(a["above"].values()), sum(b["above"].values()))
                b["above"]["forearms"] *= .5
            else:
                self.assertEqual(a, b)
        with self.assertRaises(ValueError):
            reproduce(encode(cfg), "cbbe", encode(result))

    def test_compact_report_separates_rejected_poses_from_final_totals(self):
        static = {"added": 0, "addedOutside": 0, "stock": 2, "stockOutside": 3,
                  "comparisons": 10, "unsafe": []}
        pose = dict(static, weightedVertices=20)
        final = {"cbbe.outfits[2]": static, "cbbe.outfits[2].elbow30": pose,
                 "cbbe.outfits[2].elbow60": pose}
        bad = dict(final)
        bad["cbbe.outfits[2].elbow60"] = dict(pose, added=1, unsafe=["ForearmSize"])
        report = {"outfits": 3, "firstPersonChecked": True, "placedShapes": [],
                  "controls": {"ForearmSize": {"status": "regional quarter", "blockers": []}},
                  "movement": [{"items": bad, "removedControls": [], "reducedControls": ["ForearmSize"]},
                               {"items": final, "states": 67, "removedControls": [], "reducedControls": []}]}
        row = build.concise({"cbbe": report})["cbbe"]
        self.assertEqual(row["limitedBy"], {"ForearmSize": ["cbbe.outfits[2].elbow60"]})
        self.assertEqual(row["quarter"], ["ForearmSize"])
        self.assertEqual(row["movement"], {"states": 67, "passes": 2, "flexedPieces": 1, "poseChecks": 2,
                                          "stockFaceReversals": 6, "stockCrossings": 9,
                                          "addedFaceReversals": 0, "pairedGaps": 30, "newCrossings": 0})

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

    def test_local_sleeve_translation_moves_points_only(self):
        bind = {"arm": np.eye(4), "forearm": np.eye(4)}
        local = {n: b.copy() for n, b in bind.items()}
        for frame in local.values():
            frame[2, 3] = -80
        ref = self.body.shapes["CBBE"]
        ref.palettes = (bind, bind)
        self.shirt.palettes = (local, local)
        self.shirt.low[:, 2] += 80
        self.shirt.high[:, 2] += 80
        self.shirt.deltas.pop("CalfSize")
        self.assertEqual(screen("cbbe", self.body, [self.outfit])["CalfSize"]["status"], "unobserved")
        placed = align("cbbe", self.body, [self.body, self.outfit])
        self.assertEqual(placed, [{"item": "outfit", "shape": "shirt"}])
        self.assertEqual(screen("cbbe", self.body, [self.outfit])["CalfSize"]["status"], "fallback")
        np.testing.assert_allclose(self.shirt.deltas["Arms"][:, 2], .3)
        np.testing.assert_allclose(self.shirt.high[:, 2], 1.1)

    def test_rotated_skin_frame_and_ambiguous_placement(self):
        base = {"arm": np.eye(4), "chest": np.eye(4)}
        rotate = np.array([[1., 0., 0., 2.], [0., 0., -1., 3.], [0., 1., 0., 9.], [0., 0., 0., 1.]])
        self.body.shapes["CBBE"].palettes = (base, base)
        arm = {"arm": rotate}
        self.shirt.palettes = (arm, base)
        with self.assertRaises(ValueError):
            align("cbbe", self.body, [self.outfit])
        self.shirt.palettes = (arm, arm)
        align("cbbe", self.body, [self.outfit])
        np.testing.assert_allclose(self.shirt.deltas["Arms"][0], [0., -.3, 0.])
        np.testing.assert_allclose(self.shirt.low[0], [2., 2.9, 9.])
        for invalid in ({}, {"chest": rotate, "arm": np.eye(4)}, {"arm": np.full((4, 4), np.nan)},
                        {"arm": np.diag([-1., 1., 1., 1.])}, {"arm": np.diag([1., .8, 1., 1.])}):
            with self.assertRaises(ValueError):
                relative_frame(base, invalid, self.shirt.high)
        with self.assertRaises(ValueError):
            relative_frame({"arm": np.diag([1., 0., 1., 1.])}, arm, self.shirt.high)

    def test_frame_tolerance_is_measured_on_the_shape(self):
        bind = {"joint": np.eye(4)}
        slight = np.eye(4)
        slight[0, 0] += .00002
        local = {"joint": slight}
        np.testing.assert_array_equal(relative_frame(bind, local, self.shirt.high), np.eye(4))
        with self.assertRaises(ValueError):
            relative_frame(bind, local, self.shirt.high * 1000)

    def test_weighted_elbow_moves_displacements_as_vectors(self):
        source = SimpleNamespace(bones={
            "NPC L Forearm [LLar]": SimpleNamespace(weights={0: 1., 1: .5}),
            "NPC L UpperArm [LUar]": SimpleNamespace(weights={1: .5, 2: 1.})})
        pivot, transform = np.array([1., 0., 2.]), np.array([[0., 0., 0.], [0., -1., -1.], [0., 1., -1.]])
        posed, count = bend(self.shirt, source, {("NPC L Forearm",): (pivot, transform)})
        self.assertEqual(count, 2)
        expected = np.array([[0., -.3, 0.], [0., -.15, .15], [0., 0., .3]])
        np.testing.assert_allclose(posed.deltas["Arms"], expected)
        np.testing.assert_allclose(posed.high[0], [0., .9, 2.])
        np.testing.assert_allclose(posed.high[2], self.shirt.high[2])
        np.testing.assert_allclose(self.shirt.deltas["Arms"][0], [0., 0., .3])
        source.bones.pop("NPC L UpperArm [LUar]")
        with self.assertRaises(ValueError):
            bend(self.shirt, source, {("NPC L Forearm",): (pivot, transform)})

    def test_joint_anchors_use_invertible_reference_frames(self):
        names = ["NPC " + side + " " + part + " [" + side + code + "]" for side in "LR"
                 for part, code in (("Forearm", "Lar"), ("Calf", "Clf"))]
        body = SimpleNamespace(skin_to_bone={name: np.eye(4) for name in names})
        body.skin_to_bone[names[0]][:3, 3] = [2, -3, 4]
        refs = joints(body)
        self.assertEqual(len(refs), 4)
        np.testing.assert_allclose(next(iter(refs.values()))[0], [-2., 3., -4.])
        body.skin_to_bone[names[1]][0, 0] = 0
        with self.assertRaises(ValueError):
            joints(body)

    def test_reviewed_selection_is_derived_and_rejects_drift(self):
        selected = preview.reviewed()
        self.assertEqual(selected.keys(), RECIPES.keys())
        for family, value in selected.items():
            self.assertEqual(reproduce(encode(stock(family)), family, encode(value)), encode(value))
        with tempfile.TemporaryDirectory() as directory:
            local = Path(directory)
            for family in selected:
                base = stock(family)
                if family == "3ba":
                    base["description"] += " New defaults"
                (local / (family + ".json")).write_bytes(encode(base))
            with self.assertRaisesRegex(ValueError, "3ba: regional profile changed"):
                preview.reviewed(local)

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
