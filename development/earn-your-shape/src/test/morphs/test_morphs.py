"""Synthetic tests. Use Python 3.12, NumPy and optionally Node, no installed body required."""
import json
import shutil
import subprocess
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace as Item

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

from audit import matching_pair
from cases import EXTRA, cases, sample_points
from envelope import MAX_AXES, chord_lower, refine
from geometry import (arm_response, dense, evaluate_grid, normal_motion,
                      normal_polynomial, screen, seam_test)
from projection import profile, with_controls
from preview import payload
from sections import perimeter
from split_demo import split, tube


def sparse(delta):
    return Item(indices=np.arange(len(delta)), offsets=np.asarray(delta))


class SplitTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which("node"), "Node is needed to check the HTML example")
    def test_interactive_rings_match_tube(self):
        html = Path(__file__).with_name("split.html").read_text(encoding="utf-8")
        math = html.split('<script id="math">', 1)[1].split("</script>", 1)[0]
        # One radial sample per ring, covering every transition allowed in the UI.
        _, _, d, u = tube(16, 16, 1.0)
        d, u = d[::17], u[::17]
        inputs, expected = [], []
        for i in range(20):
            for j in range(i + 1, 21):
                start, end = i / 20, j / 20
                near, far = split(d, u, start, end)
                _, weight = split(np.ones_like(d), u, start, end)
                for a, b, low, high in [(1.5, -1.5, -0.6, 0.9), (1.5, 1.5, -1.5, 1.5),
                                        (-0.1, 0.4, -1, 0.5)]:
                    inputs.extend([x, start, end, a, b, low, high] for x in u)
                    split_delta = near * np.clip(a, low, high) + far * np.clip(b, low, high)
                    expected.extend(zip(weight[:, 0], split_delta[:, 0], d[:, 0] * high))
        script = math + """
        const samples = JSON.parse(require('node:fs').readFileSync(0, 'utf8'));
        console.log(JSON.stringify(samples.map(args => {
            const p = splitAt(...args);
            return [p.far, p.split, p.whole];
        })));
        """
        actual = subprocess.check_output(["node", "-e", script], input=json.dumps(inputs),
                                         text=True, timeout=30)
        np.testing.assert_allclose(json.loads(actual), expected, rtol=0, atol=1e-14)

    def test_complementary_at_seam_and_pinned_ends(self):
        base, faces, delta, axis = tube(24, 13, 1.0)
        near, far = split(delta, axis)
        np.testing.assert_allclose(near + far, delta, atol=1e-15)
        np.testing.assert_array_equal(near[axis >= 0.75], 0)
        np.testing.assert_array_equal(far[axis <= 0.25], 0)
        masks = {"near": sparse(near), "far": sparse(far)}
        seams = seam_test(base, faces, masks, list(masks))
        self.assertEqual(seams["duplicates"], 25)
        self.assertEqual(seams["boundary"], 26)
        self.assertEqual(seams["nonManifoldEdges"], 0)
        self.assertEqual(seams["repeatedDirectedEdges"], 0)
        for row in seams["moves"].values():
            self.assertEqual(row, dict(separated=0, cutMoved=0))

    def test_focus_can_move_without_changing_joint_response(self):
        _, _, d, t = tube(20, 12, 2)
        left = split(d, t, 0.1, 0.4)
        right = split(d, t, 0.6, 0.9)
        self.assertGreater(np.linalg.norm(right[0]), np.linalg.norm(left[0]))
        np.testing.assert_allclose(sum(left), sum(right), atol=1e-15)

    def test_mismatch_and_discontinuity(self):
        base, faces, delta, t = tube(16, 10, 1)
        for bad in (t[:-1], t[:, None], t + 0.2, t * np.nan):
            with self.assertRaises(ValueError):
                split(delta, bad)
        with self.assertRaises(ValueError):
            split(delta, t, 0.5, 0.5)
        delta[0] = (0.5, 0, 0)
        row = seam_test(base, faces, {"bad": sparse(delta)}, ["bad"])["moves"]["bad"]
        self.assertEqual(row, dict(separated=1, cutMoved=1))

    def test_sparse_index_contract(self):
        for idx in ([1, 1], [-1, 2], [0, 3], [0.0, 1.0]):
            with self.assertRaises(ValueError):
                dense(Item(indices=np.array(idx), offsets=np.zeros((2, 3))), 3)
        with self.assertRaises(ValueError):
            dense(sparse([[0, np.nan, 2]]), 1)


class AreaTests(unittest.TestCase):
    def test_closed_section_welds_the_seam_and_ignores_a_second_tube(self):
        v, f, _, _ = tube(8, 16, 2.0)
        other = v + [10, 0, 0]
        both = np.concatenate([v, other])
        faces = np.vstack([f, f + len(v)])
        expected = 2 * 16 * 2 * np.sin(np.pi / 16)
        for x in (0, 10):
            result = perimeter(both, faces, [x, 0, 1.4375], [0, 0, 4])
            self.assertAlmostEqual(result, expected, places=5)

    def test_section_rejects_open_cut_and_wrong_anchor(self):
        v, f, _, _ = tube(8, 16, 1.0)
        for center, normal in (([0, 0, 2.0], [0, 0, 1]), ([0, 0, 1.5], [0, 0, 0]),
                               ([5, 0, 2.15], [0, 0, 1])):
            with self.assertRaises(ValueError):
                perimeter(v, f, center, normal)
        with self.assertRaises(ValueError):
            perimeter(v, f[2:], [0, 0, 0.13], [0, 0, 1])

    def test_flux_uses_area_winding_and_motion_direction(self):
        v = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0],
                      [0, 0, 1], [3, 0, 1], [0, 1, 1]])
        f = np.array([[0, 1, 2], [3, 4, 5]])
        d = np.array([[0, 0, -1]] * 3 + [[0, 0, 1]] * 3)
        self.assertEqual(normal_motion(v, f, d), 0.75)
        self.assertEqual(normal_motion(v, f[:, ::-1], d), 0.25)
        self.assertIsNone(normal_motion(v, f, d[:, ::-1]))

    def test_box_chord_accounts_for_an_interior_minimum(self):
        # 1 - 6*x + 6*x*x is positive at both ends of [0,1], negative at 0.5.
        i, j = np.array([1, 1]), np.array([0, 1])
        lo, hi = np.array([[0.0]]), np.array([[1.0]])
        value = chord_lower(i, j, np.array([-6, 6]), lo, hi)
        self.assertAlmostEqual(value, -0.5)

    def test_coupled_morphs_cannot_both_be_at_their_positive_limit(self):
        pairs = [(1, 0), (2, 0)]
        c = np.array([[-0.75], [-0.75]])
        grid = np.array([[1, 0], [0, 0], [0, 1]])
        cells = np.array([[0, 1], [1, 2]])
        _, lower = evaluate_grid(pairs, c, grid, np.array([[0, 1], [0, 1]]))
        self.assertEqual(lower[0], -0.5)
        self.assertAlmostEqual(refine(pairs, c, grid, cells, lower)[0], 0.25, places=5)

    def test_interval_check_cannot_ignore_mixed_terms_or_unhandled_faces(self):
        rng = np.random.default_rng(46311)
        i, j = np.tril_indices(5)
        i, j = i[1:], j[1:]
        lo = rng.uniform(-2, 0, (40, 4))
        hi = rng.uniform(0, 2, (40, 4))
        values = rng.uniform(lo, hi, (512, *lo.shape))
        x = np.concatenate([np.ones((*values.shape[:-1], 1)), values], axis=2)
        for c in (rng.normal(size=len(i)), np.ones(len(i)), -np.ones(len(i))):
            direct = 1 + (x[:, :, i] * x[:, :, j]) @ c
            self.assertLessEqual(chord_lower(i, j, c, lo, hi), direct.min() + 1e-12)
        for count in (11, MAX_AXES, MAX_AXES + 1):
            pairs = [(i, 0) for i in range(1, count + 1)]
            grid = np.zeros((2, count))
            bound = refine(pairs, np.ones((count, 1)), grid, np.array([[0, 1]]), np.array([-1.0]))
            if count <= MAX_AXES:
                self.assertAlmostEqual(bound[0], 1 - count * 2e-6)
            else:
                self.assertEqual(bound[0], -1)

    def test_quadratic_matches_direct_cross_products(self):
        rng = np.random.default_rng(54)
        v = rng.normal(size=(20, 3))
        faces = np.array([(i, i+1, i+2) for i in range(len(v)-2)])
        d = rng.normal(size=(5, 20, 3))
        samples = rng.uniform(-0.5, 1.2, (205, len(d)))
        bounds = np.array([[-0.5, 1.2]] * len(d))
        pairs, q, skip = normal_polynomial(v, faces, d)
        self.assertEqual(skip, 0)
        worst, lower = evaluate_grid(pairs, q, samples, bounds)

        def normals(points):
            a, b, c = points[faces].transpose(1, 0, 2)
            return np.cross(b - a, c - a)

        ref = normals(v)
        ratios = []
        for sample in samples:
            actual = normals(v + np.einsum("i,ijk->jk", sample, d))
            ratios.append((actual * ref).sum(axis=1) / (ref * ref).sum(axis=1))
        np.testing.assert_allclose(worst, np.min(ratios, axis=0), atol=1e-12)
        self.assertTrue(np.all(worst >= lower - 1e-12))

    def test_opposition_and_degenerate_reference_are_distinct(self):
        v = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0]], dtype=float)
        f = np.array([[0, 1, 2], [0, 0, 1]])
        controls = {"turn": sparse([[0, 0, 0], [-2, 0, 0], [0, 0, 0]])}
        out = [{"name": "turn", "minimum": -1, "maximum": 1}]
        values = screen(v, f, controls, out, [{"turn": 1}, {"turn": 0.5}])
        self.assertEqual(values["degenerate"], 1)
        self.assertEqual(values["nonPositive"], 1)
        self.assertEqual(values["minRatio"], -1)
        self.assertEqual(values["boxUnresolved"], 1)
        above = screen(v, f, controls, out, [{"turn": -1}])
        self.assertEqual(above["minRatio"], 3)
        with self.assertRaises(ValueError):
            screen(v, f, controls, out, [{"turn": 2}])

    def test_float32_cap_and_shape_without_control(self):
        v, f, delta, _ = tube(8, 8, 1)
        out = [{"name": "bend", "minimum": 0, "maximum": 0.2}]
        rows = [{"bend": float(np.float32(0.2))}]
        self.assertEqual(screen(v, f, {}, out, rows), {"controls": 0})
        self.assertEqual(screen(v, f, {"bend": sparse(delta)}, out, rows)["nonPositive"], 0)

    def test_field_cosine_and_strength(self):
        controls = {"a": sparse([[2, 0, 0]]), "b": sparse([[0, 3, 0]])}
        result = arm_response(controls, 1, [dict(a=1, b=0), dict(a=0, b=1), dict(a=1, b=1)])
        self.assertEqual(result, dict(arms=2, shoulders=3, both=np.sqrt(13), cosine=0))


class InputTests(unittest.TestCase):
    def test_reject_topology_and_binding_mismatches(self):
        def model():
            v, f, _, _ = tube(4, 6, 1)
            return Item(shapes={"example": Item(verts=v, tris=f)},
                        body_tri_bindings=("demo.tri",), duplicate_shape_names=set())
        a, b = model(), model()
        tri = Item(kind="TRIP", by_shape={"example": {"a": sparse([[0, 1, 0]])}})
        matching_pair(a, b, tri, "demo.tri")
        b.shapes["example"].tris[0] = b.shapes["example"].tris[0, ::-1]
        with self.assertRaises(ValueError):
            matching_pair(a, b, tri, "demo.tri")
        with self.assertRaises(ValueError):
            matching_pair(a, model(), tri, "other.tri")

    def test_no_profile_edits(self):
        for name in ("himbo", "cbbe", "3ba"):
            baseline = profile(name)
            variants = cases(name)
            self.assertEqual(baseline, variants["released"])
            self.assertNotEqual(baseline, variants["extra"])
            with self.assertRaises(ValueError):
                with_controls(baseline, (baseline["outputs"][0]["name"].lower(), "arms", 0, 1))
            self.assertEqual(baseline, profile(name))

    def test_cells_cover_grid_and_split_at_zero(self):
        states, cells = sample_points()
        self.assertEqual(len(set(states)), 3645 + 256)
        self.assertEqual(cells.shape, (256, 128))
        self.assertEqual(set(cells.ravel()), set(range(3645)))
        points = np.asarray(states)[cells]
        self.assertTrue((points.max(axis=1) * points.min(axis=1) >= 0).all())
        for group in points:
            self.assertEqual(len(np.unique(group, axis=0)), 128)

    def test_import_contains_only_extra_outputs_and_stock_catalogue(self):
        doc = payload()
        config = doc["config"]
        self.assertEqual(config["settings"]["nutrition"]["mode"], "off")
        self.assertNotIn("state", doc)
        self.assertEqual(len(config["profiles"]), 8)
        by_id = {p["id"]: p for p in config["profiles"]}
        for family in EXTRA:
            self.assertEqual(by_id[family], profile(family))
            variant = by_id[family + "-regional"]
            target = cases(family)["extra"]
            self.assertEqual(variant["outputs"], target["outputs"])
            self.assertEqual(variant["matrices"], target["matrices"])


if __name__ == "__main__":
    unittest.main()
