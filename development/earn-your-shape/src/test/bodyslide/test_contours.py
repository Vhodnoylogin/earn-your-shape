"""Geometry and profile checks independent of third-party meshes and game files."""
from __future__ import annotations

import json
import unittest
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools/bodyslide"))
from contours import join_mask
from prepare import PROFILES, body_profile, calibrated_profile
from regional.preview import reviewed
from profiles import GAME_SHARE, make_profile
from sculpt import channels, DEPLETION, DETAILS, sculpt


def open_rings():
    """Synthetic triangle fans with coincident UV duplicates at their joins."""
    vertices, triangles, edges = [], [], []
    for x, z, n in [(0., 116., 26), (-27., 77., 10), (27., 77., 10),
                    (-11., 8., 10), (11., 8., 10)]:
        centre = len(vertices)
        vertices.append((x, 0., z + (5 if z < 100 else -5)))
        for a in np.linspace(0., np.pi * 2., n + 1):
            edges.append(len(vertices))
            vertices.append((x + np.cos(a), np.sin(a), z))
        triangles.extend((centre, centre + i, centre + i + 1) for i in range(1, n + 1))
    return np.array(vertices), np.array(triangles), np.array(edges)


class ContourTests(unittest.TestCase):
    def test_touching_edges_and_uv_duplicates_stay_fixed(self):
        points, faces, edges = open_rings()
        mask = join_mask(points, faces)
        self.assertTrue(np.all(mask[edges] == 0.))
        self.assertEqual(int(np.count_nonzero(mask == 1.)), 5)
        with self.assertRaises(ValueError):
            join_mask(points, faces[1:])

    def test_reflection_and_locality(self):
        # Front, back, limb and axis samples. No game shape is used here.
        right = np.array([(6., -1., 110.), (5.9, 6., 97.), (5.5, 5., 103.),
                          (6., 6., 89.), (3., 6., 86.), (12., -5., 28.),
                          (27., .2, 77.), (27., -1.7, 82.), (23., -3., 87.),
                          (16., 0., 104.), (18., -3., 94.), (10., 4., 50.),
                          (3., 6., 80.), (2.4, 6., 85.5), (5., -8., 93.),
                          (18., -7.5, 95.), (9., -5., 92.), (5.8, 5., 102.8),
                          (10., -8., 27.), (4.52, -7.5, 99.), (9., -1., 80.5),
                          (10., -6., 50.), (7.5, -3., 108.), (8.7, 3.8, 50.)])
        mirror = np.array([-1., 1., 1.])
        pts = np.concatenate([right, right * mirror])
        n = len(right)
        for male in (True, False):
            direction = np.sign(pts) * .2
            old = {key: direction.copy() for key in channels(male)}
            edited, added = sculpt(pts, old, male)
            self.assertEqual(set(edited), set(old))
            self.assertEqual(set(added), set(DETAILS))
            for key, delta in {**edited, **added}.items():
                np.testing.assert_allclose(delta[:n] * mirror, delta[n:], atol=1e-12, err_msg=key)
                self.assertTrue(np.isfinite(delta).all(), key)
            self.assertLess(added["EYS_NeckHollow"][0, 0], 0)
            self.assertEqual(bool(added["EYS_ChestPlane"][1, 1] < 0), male)
            self.assertLess(added["EYS_CalfTaper"][5, 0], 0)
            self.assertLess(added["EYS_ForearmTaper"][7, 0], 0)
            self.assertTrue(np.all(added["EYS_ForearmTaper"][:7] == 0.))
            self.assertTrue(np.all(added["EYS_AbdominalRelief"][14] == 0.))
            self.assertLess(added["EYS_RibContour"][4, 1], 0)
            self.assertGreater(added["EYS_RibContour"][3, 1], 0)
            self.assertLess(added["EYS_TricepsSweep"][15, 1], 0)
            self.assertGreater(added["EYS_LatSpread"][16, 0], 0)
            self.assertGreater(added["EYS_UpperChest"][17, 1], 0)
            self.assertLess(added["EYS_CalfHead"][18, 1], 0)
            self.assertLess(added["EYS_Scapula"][19, 1], 0)
            self.assertGreater(added["EYS_FlankRoll"][20, 0], 0)
            self.assertGreater(added["EYS_ForearmRidge"][8, 0], 0)
            self.assertLess(added["EYS_UpperArmSoftness"][15, 1], 0)
            self.assertGreater(added["EYS_Midriff"][13, 1], 0)
            self.assertLess(added["EYS_Hamstring"][21, 1], 0)
            self.assertGreater(added["EYS_Trapezius"][22, 2], 0)
            self.assertLess(added["EYS_ThighTaper"][23, 1], 0)
            self.assertGreater(added["EYS_ThighTaper"][21, 1], 0)
            self.assertFalse(added["EYS_Hamstring"][23].any())
            self.assertFalse(added["EYS_ForearmRidge"][[0, 1, 5, 6, 7, 10]].any())
            self.assertFalse(added["EYS_Midriff"][[0, 5, 6, 7, 8, 10]].any())
            for key in ("TricepsSweep", "LatSpread", "UpperChest", "CalfHead", "Scapula", "FlankRoll"):
                self.assertFalse(added["EYS_" + key][[0, 6, 7]].any(), key)

    def test_thigh_fields_stop_before_joints_and_retain_front_and_back(self):
        from definition import lower_body
        for male in (True, False):
            z = 56. if male else 63.
            pts = np.array([(9., -6., 38.), (11., 3., z), (8., 4., 50.),
                            (10., -6., 50.), (0., 5., 50.), (24., -3., 50.)])
            front, rear, loss = lower_body(pts, male)
            for field in (front, rear, loss):
                self.assertFalse(field[[0, 1, 4, 5]].any())
                self.assertFalse(field[:, 2].any())
            self.assertGreater(front[2, 1], 0.)
            self.assertLess(rear[3, 1], 0.)
            self.assertFalse(front[3].any() or rear[2].any())
            self.assertTrue(loss[2, 1] < 0. < loss[3, 1])

    def test_abdomen_shows_paired_relief_and_preserves_the_back(self):
        from definition import abdominal_wall
        v = np.array([(0., 6., 86.), (2.2, 6., 86.), (2.2, 6., 83.7),
                      (2.2, -3., 86.), (13., 6., 86.), (2.2, 6., 97.)])
        for male in (True, False):
            y = abdominal_wall(v, male)[:, 1]
            self.assertLess(y[0], 0.)
            self.assertGreater(y[1], 0.)
            self.assertGreater(y[1], y[2])
            self.assertFalse(y[3:].any())

    def test_body_profile_preserves_the_selected_training(self):
        with self.assertRaises(ValueError):
            body_profile("himbo", "other")
        for family, selected in reviewed().items():
            raw = json.loads((PROFILES / (family + ".json")).read_bytes())
            standard = body_profile(family, "standard")
            self.assertEqual(standard, make_profile(raw, family))
            detailed = body_profile(family, "regional")
            self.assertEqual(standard["matrices"]["nutrition"], detailed["matrices"]["nutrition"])

            def rows(profile):
                return {r["output"]: r for r in profile["matrices"]["athletic"]["rows"]}

            regional = rows(detailed)
            for name, row in rows(standard).items():
                self.assertEqual(row.get("below"), regional[name].get("below"))
                self.assertAlmostEqual(sum(row.get("above", {}).values()),
                                       sum(regional[name].get("above", {}).values()))
            for name, row in rows(selected).items():
                self.assertEqual(row.get("above", {}).keys(), regional[name].get("above", {}).keys())
            for key, source in (("EYS_BicepsPeak", "biceps"), ("EYS_TricepsSweep", "triceps"),
                                ("EYS_LatSpread", "lats"), ("EYS_CalfHead", "calves"),
                                ("EYS_ForearmRidge", "forearms")):
                self.assertEqual(regional[key]["above"], {source: DETAILS[key][2] * GAME_SHARE})

    def test_both_signs_and_sources_leave_authoring_headroom(self):
        self.assertEqual(GAME_SHARE, .8)
        for family in reviewed():
            for mode in ("standard", "regional"):
                authored = calibrated_profile(family, mode)
                game = body_profile(family, mode)
                for a, g in zip(authored["outputs"], game["outputs"], strict=True):
                    self.assertEqual(a["name"], g["name"])
                    for bound in ("minimum", "maximum"):
                        self.assertLessEqual(abs(g[bound]), GAME_SHARE, a["name"])
                        self.assertAlmostEqual(g[bound] * 1.25, a[bound], places=10)
                for layer, matrix in authored["matrices"].items():
                    for a, g in zip(matrix["rows"], game["matrices"][layer]["rows"], strict=True):
                        self.assertEqual(a["output"], g["output"])
                        for side in ("below", "above"):
                            self.assertEqual(a.get(side, {}).keys(), g.get(side, {}).keys())
                            for name, amount in a.get(side, {}).items():
                                self.assertAlmostEqual(g[side][name] * 1.25, amount, places=10)

    def test_stock_masks_change_local_gain_without_extending_support(self):
        probes = np.array([(18., -3., 94.), (14.5, -2., 105.), (10., 4., 50.),
                           (5.5, 6., 101.), (2., 6., 85.), (6.5, 5., 89.),
                           (1., 6., 80.), (8.5, 1., 83.), (22., -4., 88.),
                           (0., 0., 8.)])
        for male in (True, False):
            names = channels(male)
            arm, shoulder, *_, forearm = names
            delta = np.tile([.13, -.2, .04], (len(probes), 1))
            points = np.vstack([probes, probes])
            fields = {k: np.vstack([delta, np.zeros_like(delta)]) for k in names}
            edited, _ = sculpt(points, fields, male)
            self.assertEqual(edited.keys(), fields.keys())
            for name, result in edited.items():
                supported, still = np.split(result, 2)
                self.assertFalse(still.any(), name)
                ratios = supported / delta
                np.testing.assert_allclose(ratios, np.tile(ratios[:, :1], (1, 3)))
                self.assertTrue((ratios > 0).all(), name)
                np.testing.assert_array_equal(ratios[-1], np.ones(3))
            self.assertGreater(edited[arm][0, 0], delta[0, 0])
            self.assertLess(edited[arm][1, 0], delta[1, 0])
            self.assertLess(edited[shoulder][0, 0], delta[0, 0])
            self.assertGreater(edited[shoulder][1, 0], delta[1, 0])
            self.assertLess(edited[forearm][8, 0], delta[8, 0])

    def test_training_and_reserve_share_only_the_intended_channels(self):
        for family in ("himbo", "cbbe", "3ba"):
            base = json.loads((PROFILES / (family + ".json")).read_bytes())
            result = make_profile(base, family)
            self.assertEqual(base, json.loads((PROFILES / (family + ".json")).read_bytes()))
            with self.assertRaises(ValueError):
                make_profile(result, family)
            outputs = {item["name"]: item for item in result["outputs"]}
            stock = {item["name"] for item in base["outputs"]}
            self.assertEqual(len(outputs), len(result["outputs"]))
            self.assertEqual(set(outputs) - stock, set(DETAILS))
            a, b = (result["matrices"][layer]["rows"] for layer in ("athletic", "nutrition"))
            active, nutrition = ({row["output"]: row for row in rows} for rows in (a, b))
            self.assertEqual((set(active) & set(nutrition)) & set(DETAILS),
                             DEPLETION | {"EYS_AbdominalRelief"})
            for key in ("EYS_Midriff", "EYS_WaistFold", "EYS_FlankRoll", "EYS_UpperArmSoftness"):
                self.assertNotIn(key, active)
                self.assertEqual(nutrition[key], {"output": key, "above": {"reserve": GAME_SHARE}})
            for key in DEPLETION:
                region, inactive, _ = DETAILS[key]
                self.assertAlmostEqual(active[key]["below"][region], inactive * GAME_SHARE)
                self.assertAlmostEqual(active[key]["below"][region] + nutrition[key]["below"]["reserve"],
                                       GAME_SHARE)
                self.assertEqual((outputs[key]["minimum"], outputs[key]["maximum"]), (0., GAME_SHARE))
            if family != "himbo":
                for key in ("BreastsSmall", "BreastFlatness"):
                    self.assertNotIn(key, active)
                    self.assertGreater(nutrition[key]["below"]["reserve"], 0.)
                    self.assertNotIn("above", nutrition[key])


if __name__ == "__main__":
    unittest.main()
