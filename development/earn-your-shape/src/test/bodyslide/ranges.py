"""Exercise the playable profile and its stronger, authoring-only counterpart."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
import tempfile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from minimum import (DETAILS, HERE, TEMPLATES, dense, evaluator, kernel, load_shapes,
                     perimeter, projection_state, require, screen, tapered_arms)
from cases import sample_points
from prepare import body_profile, calibrated_profile
from profiles import GAME_SHARE
from regional.trajectories import projections as histories


def compare(game, authored):
    require(game.keys() == authored.keys(), "Output list changed across limits")
    for key, target in authored.items():
        require(abs(game[key] - GAME_SHARE * target) < 2e-7, f"Clipping or drift on {key}")


def sweep(family, native, wasm):
    """Visit all sign cells of the six-region model and sample their interiors."""
    profiles = body_profile(family, "standard"), calibrated_profile(family, "standard")
    game, author = (evaluator(p, native, wasm) for p in profiles)
    initial = game("initial", day=0)["state"]
    table = {}
    points, cells = sample_points()
    for inputs in points:
        state = projection_state(initial, inputs[:6], inputs[6])
        a, b = (run("evaluate", state=state)["morphs"] for run in (game, author))
        compare(a, b)
        table[inputs] = a, b
    require(not any(table[(0,) * 7][0].values()), "The initial state must stay neutral")
    for key, (region, low, high) in DETAILS.items():
        at_low = table[(-1,) * 7][1][key]
        at_high = table[(1,) * 6 + (0,)][1][key]
        at_surplus = table[(0,) * 6 + (1,)][1][key]
        require(bool(at_low) == bool(low), f"Unexpected minimum for {key}")
        expected = at_surplus if region == "reserve" else at_high
        require(abs(expected - high) < 1e-7, f"Unexpected peak for {key}")
    return profiles, table, cells


def dimensions(points, faces, fields, row):
    positions = points.copy()
    for name, amount in row.items():
        if amount:
            positions += dense(fields[name], len(points)) * amount
    return circumferences(positions, faces)


def circumferences(positions, faces):
    # Keep planes off the exact vertex rows of the reference meshes.
    sites = [([18., -4., 95.013], [-.4, 0, 1]), ([23.57, -2.28, 83.51], [-6.66, -4.97, 12.97]),
             ([0., 0., 79.913], [0, 0, 1]), ([9., -1., 49.313], [0, 0, 1]),
             ([10., -3., 27.513], [0, 0, 1])]
    return np.array([perimeter(positions, faces, centre, normal) for centre, normal in sites])


def bounds_check(shape, fields, table):
    points = shape.verts.astype(float)
    spec = [(0, 0, 0)] + [(m, f, t) for m, f in ((-1, -1), (1, 0), (0, 1)) for t in (0, 1)]
    dims = np.stack([dimensions(points, shape.tris, fields, table[(m,) * 6 + (f,)][t])
                     for m, f, t in spec])
    neutral, low, low_limit, high, high_limit, fat, fat_limit = dims
    require(np.all((low_limit < low) & (low < neutral)), f"Loss of low-end travel {dims}")
    limbs = [0, 1, 3, 4]
    require(np.all((neutral[limbs] < high[limbs]) & (high[limbs] < high_limit[limbs])),
            f"Loss of muscle growth {dims}")
    require(neutral[2] < fat[2] < fat_limit[2], f"Loss of surplus travel {dims}")
    for i in (0, 1):
        tapered_arms(points, shape.tris, fields, table[(-1,) * 7][i])
    return dims.round(3).tolist()


def ranges(args, cfg, native, wasm, family):
    profiles, table, cells = sweep(family, native, wasm)
    optional = [body_profile(family, "regional"), calibrated_profile(family, "regional")]
    regional = [histories(args.native, args.editor, family, p) for p in optional]
    for a, b in zip(*regional, strict=True):
        require(a[:2] == b[:2], "Profile changed the history")
        compare(a[2], b[2])
    folder = args.results / f"variant-zero-{family}"
    body = TEMPLATES[family].body
    for weight in (0, 1):
        shapes = load_shapes(folder, cfg, weight, family)
        record = {"family": family, "weight": weight * 100, "grid": len(table),
                  "histories": len(regional[0]), "measurements": bounds_check(*shapes[body], table)}
        for i, label in enumerate(("game", "author")):
            grid = [v[i] for v in table.values()]
            history = [v[2] for v in regional[i]]
            record[label] = {}
            for name, (shape, fields) in shapes.items():
                if name == body:
                    require((grid[0].keys() | history[0].keys()) <= fields.keys(),
                            f"Missing controls on {name}")
                result = {}
                for kind, p, rows, blocks in (("standard", profiles[i], grid, cells),
                                              ("regional", optional[i], history, None)):
                    stats = screen(shape.verts, shape.tris, fields, p["outputs"], rows, blocks)
                    require(stats["controls"] and not stats["nonPositive"],
                            f"{family} {weight} {label} {name}: {stats}")
                    result[kind] = round(stats["minRatio"], 6)
                    if blocks is not None:
                        require(not stats["cellUnresolved"], f"Check intermediate states on {name}: {stats}")
                        result["lowerEstimate"] = round(stats["lowerEstimate"], 7)
                record[label][name] = result
        print(json.dumps(record), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "results", "native", "editor"):
        parser.add_argument("--" + name, type=Path, required=True)
    args = parser.parse_args()
    sys.path.insert(0, str(args.host.resolve() / "app"))
    from morphbench.config import Config
    oracle = HERE.parent / "python/live_modes/wasm_oracle.cjs"
    with tempfile.TemporaryDirectory(dir=args.results) as scratch, \
            kernel([str(args.native.resolve())]) as native, \
            kernel(["node", str(oracle), str(args.editor.resolve())]) as wasm:
        cfg = Config(Path(scratch) / "settings.json")
        for family in TEMPLATES:
            ranges(args, cfg, native, wasm, family)


if __name__ == "__main__":
    main()
