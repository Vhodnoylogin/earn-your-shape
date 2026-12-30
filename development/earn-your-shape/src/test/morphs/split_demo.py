"""Demonstrate a localised TRIP slider on two original, procedural tubes only."""
from __future__ import annotations

import importlib.util
from pathlib import Path

import numpy as np

from geometry import dense, screen
from projection import project, with_controls

NEAR, FAR = "LP_DemoNear", "LP_DemoFar"


def split(displacement, coord, start=0.25, end=0.75):
    """Two complementary smooth masks over a shared rest-space coordinate."""
    delta = np.asarray(displacement, dtype=np.float64)
    axis = np.asarray(coord, dtype=np.float64)
    if (delta.shape != (axis.size, 3) or axis.ndim != 1 or not 0 <= start < end <= 1
            or not np.isfinite(delta).all() or not np.isfinite(axis).all()
            or (axis < 0).any() or (axis > 1).any()):
        raise ValueError("Invalid displacement, coordinate or transition")
    t = np.clip((axis - start) / (end - start), 0, 1)
    far = (t * t * (3 - 2 * t))[:, None] * delta
    return delta - far, far


def tube(height_steps, sides, radius):
    """Duplicate the texture seam and pin both ends, like a garment section."""
    axial = np.repeat(np.linspace(0, 1, height_steps + 1), sides + 1)
    phase = np.tile(np.arange(sides + 1) % sides, height_steps + 1) * (2 * np.pi / sides)
    outward = np.column_stack((np.cos(phase), np.sin(phase), np.zeros(len(phase))))
    rest = radius * outward
    rest[:, 2] = 4 * axial
    shift = 0.2 * np.sin(np.pi * axial) ** 2
    shift[(axial == 0) | (axial == 1)] = 0
    faces = []
    for i in range(height_steps):
        for j in range(sides):
            a = i * (sides + 1) + j
            b = a + sides + 1
            faces.extend(((a, a + 1, b), (b, a + 1, b + 1)))
    return rest, np.asarray(faces), outward * shift[:, None], axial


def demo_profile():
    base = {"schema": 2, "id": "lp_experiment", "description": "Synthetic tubes",
            "supported": True, "outputs": [],
            "matrices": {key: {"response": "signedSmoothstep", "rows": []}
                         for key in ("athletic", "nutrition")}}
    result = with_controls(base, (NEAR, "arms", -0.6, 0.9), (FAR, "shoulders", -0.6, 0.9))
    for row in result["matrices"]["athletic"]["rows"]:
        for side, gain in (("below", -1.5), ("above", 1.5)):
            row[side][next(iter(row[side]))] = gain
    return result


def round_trip(editor: Path, cfg, scratch: Path):
    """Use MorphBench's bundled PyNifly encoder, then read via MorphBench."""
    from morphbench.morphs import MorphSet

    spec = importlib.util.spec_from_file_location("lp_demo_trip", cfg.pynifly_root() / "tri" / "tripfile.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    writer = module.TripFile()
    shapes = {"Tube": (16, 16, 1.0), "Sleeve": (12, 12, 1.15)}
    for name, args in shapes.items():
        rest, _, delta, axis = tube(*args)
        near, far = split(delta, axis)
        writer.set_morphs(name, {"Whole": rest + delta, NEAR: rest + near, FAR: rest + far}, rest)
    tri = scratch / "procedural-tubes.tri"
    if tri.exists():
        raise FileExistsError(tri)
    writer.write(str(tri))
    decoded = MorphSet.from_file(tri, cfg)
    if decoded.kind != "TRIP" or set(decoded.by_shape) != set(shapes):
        raise ValueError("Missing test shapes")

    body = demo_profile()
    samples = [(a, b, 0, 0, 0, 0, 0) for a in (-1, -0.5, 0, 0.5, 1) for b in (-1, -0.5, 0, 0.5, 1)]
    rows = project(editor, body, samples)
    observed = {tuple(point[:2]): row for point, row in zip(samples, rows, strict=True)}
    for sample, expected in {(-1, 0): (-0.6, 0), (0, 0): (0, 0), (0, 1): (0, 0.9),
                             (0.5, 0.5): (0.75, 0.75), (1, 1): (0.9, 0.9)}.items():
        np.testing.assert_array_equal([observed[sample][NEAR], observed[sample][FAR]],
                                      np.array(expected, dtype=np.float32))

    results = {}
    for name, args in shapes.items():
        rest, faces, delta, axis = tube(*args)
        offsets = decoded.by_shape[name]
        if set(offsets) != {"Whole", NEAR, FAR}:
            raise ValueError("Missing synthetic slider")
        near, far, whole = (dense(offsets[key], len(axis)) for key in (NEAR, FAR, "Whole"))
        np.testing.assert_array_equal(near[axis >= 0.75], 0)
        np.testing.assert_array_equal(far[axis <= 0.25], 0)
        if not np.any(near[axis <= 0.25]) or not np.any(far[axis >= 0.75]):
            raise ValueError("One control did nothing")
        for field in (near, far, whole):
            np.testing.assert_array_equal(field[(axis == 0) | (axis == 1)], 0)
            rings = field.reshape(args[0] + 1, args[1] + 1, 3)
            np.testing.assert_array_equal(rings[:, 0], rings[:, -1])
        error = float(np.abs(near + far - whole).max())
        if error > 0.0002 or np.max(np.abs(near + far - delta)) > 0.0002:
            raise ValueError("Unexpected reconstruction loss after quantisation")
        result = screen(rest, faces, offsets, body["outputs"], rows)
        if result["nonPositive"] or result["degenerate"]:
            raise ValueError("Invalid synthetic deformation")
        results[name] = {**result, "vertices": len(axis), "maxComponentError": error}
    return {"states": len(rows), "shapes": results}
