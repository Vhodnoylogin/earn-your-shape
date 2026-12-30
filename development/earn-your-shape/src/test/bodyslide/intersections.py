"""Blender worker for endpoints.py. Keep local surface arrays private to the test."""
import json
from pathlib import Path
import sys

from mathutils.bvhtree import BVHTree
import numpy as np


def surface(points, faces):
    return BVHTree.FromPolygons(points.tolist(), faces.tolist(), all_triangles=True)


def self_intersections(tree, joined):
    """Adjacent faces meet by design, including duplicated vertices at UV seams."""
    pairs = np.asarray([(a, b) for a, b in tree.overlap(tree) if a < b], dtype=int)
    if not len(pairs):
        return 0
    left, right = joined[pairs[:, 0]], joined[pairs[:, 1]]
    shared = (left[:, :, None] == right[:, None, :]).any(axis=(1, 2))
    return int((~shared).sum())


def check_pair(light, heavy, states, label):
    count = sum(k.startswith("tri") for k in light.files)
    faces = [light[f"tri{i}"] for i in range(count)]
    if any(not np.array_equal(f, heavy[f"tri{i}"]) for i, f in enumerate(faces)):
        raise ValueError(f"{label} cannot interpolate different topology")
    # Identify neighbours from neutral positions, never from a deformed surface.
    indices = np.unique(light["rest0"].round(3), axis=0, return_inverse=True)[1].ravel()
    joined = indices[faces[0]]
    samples = contacts = 0
    for state in states:
        points = [(light[f"{state}{i}"].astype(float), heavy[f"{state}{i}"].astype(float))
                  for i in range(count)]
        for weight in (0, 25, 50, 75, 100):
            parts = [surface(a + (b - a) * (weight / 100), f)
                     for (a, b), f in zip(points, faces, strict=True)]
            hits = self_intersections(parts[0], joined)
            if hits:
                raise ValueError(f"{label} {weight} {state}: {hits} non-adjacent body intersections")
            # Integral garments already cross the body on unmodified zero builds.
            contacts += any(parts[0].overlap(piece) for piece in parts[1:])
            samples += 1
    return {"samples": samples, "selfIntersections": 0, "samplesWithGarmentContact": contacts}


def main(folder):
    scene = json.loads((folder / "scene.json").read_bytes())
    checks = {}
    for family in scene["families"]:
        for project in ("original", "variant", "author"):
            label = f"{family}-{project}"
            with np.load(folder / f"{family}-0-{project}.npz") as light, \
                    np.load(folder / f"{family}-1-{project}.npz") as heavy:
                checks[label] = check_pair(light, heavy, scene["states"], label)
            print(f"Checked {label}", flush=True)
    views = 0
    if scene["render"]:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        from reference_views import render
        views = render(folder, scene)
    summary = {"checks": checks, "renderedViews": views}
    (folder / "summary.json").write_text(json.dumps(summary), encoding="utf-8")


if __name__ == "__main__":
    main(Path(sys.argv[sys.argv.index("--") + 1]))
