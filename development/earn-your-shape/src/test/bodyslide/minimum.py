"""Check both weight endpoints in actual BodySlide output, without shipping any meshes."""
from __future__ import annotations

import argparse
from itertools import product
import json
from pathlib import Path
import sys
import tempfile

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "morphs"), str(HERE.parent / "python")]
from check import DETAILS, TEMPLATES, require
from contours import join_mask
from geometry import dense, screen
from live_modes.projection_oracle import projection_state
from prepare import PROFILES, body_profile
from regional.trajectories import kernel
from sections import perimeter


def evaluator(profile, native, wasm):
    """Evaluate the same state with both production kernels."""
    family = profile["id"]
    settings = json.loads((PROFILES.parent / "settings.json").read_bytes())
    settings["nutrition"]["mode"] = "standalone"
    settings["maleProfile"] = settings["femaleProfile"] = family

    def run(op, **options):
        q = dict(schema=1, op=op, config=dict(settings=settings, profiles=[profile]),
                 profile=family, **options)
        a, b = native(q), wasm(q)
        require(a["morphs"] == b["morphs"], f"{family}: mismatched WASM projection")
        return a

    return run


def projections(profile, native, wasm):
    """Use the production kernels for both reachable and independently selected states."""
    family = profile["id"]
    run = evaluator(profile, native, wasm)
    start = run("initial", day=0)
    require(not any(start["morphs"].values()), "Non-neutral initial state")
    idle = run("advance", day=1200, state=start["state"])
    require(all(region["condition"] == -1 for region in idle["regions"].values())
            and idle["nutrition"]["reserve"] == -1, "Minimum not reached")
    require(run("advance", day=1400, state=idle["state"])["morphs"] == idle["morphs"],
            "Minimum not stable")

    def projection(muscles, reserve):
        state = projection_state(start["state"], muscles, reserve)
        return run("evaluate", state=state)["morphs"]

    low = idle["morphs"]
    detrained = projection([-1] * 6, 0)
    hungry = projection([0] * 6, -1)
    if family != "himbo":
        for control in ("BreastFlatness", "BreastsSmall"):
            require(detrained[control] == 0 and hungry[control] == low[control] > 0,
                    f"{family}: {control} must only follow nutrition")
    if DETAILS.keys() <= low.keys():
        inactive = {k for k in DETAILS if not low[k]}
        require(inactive == {k for k, (_, negative, _) in DETAILS.items() if not negative},
                "Wrong detail channels")
    rows = [projection(s[:6], s[6]) for s in product((-1, 1), repeat=7)]
    require(rows[0] == low, "Synthetic minimum disagrees with long idle")
    return [*rows, detrained, hungry]


def tapered_arms(base, triangles, controls, low):
    """Measure closed cross sections on both arms, from wrist to elbow."""
    positions = base.copy()
    for key, value in low.items():
        if value:
            positions += value * dense(controls[key], len(base))
    wrist = np.array([26.9, .2, 77.])
    axis = np.array([20.24, -4.77, 89.97]) - wrist
    sides = []
    for side in (-1, 1):
        mirror = np.array([side, 1., 1.])
        lengths = [perimeter(positions, triangles, (wrist + f * axis) * mirror, axis * mirror)
                   for f in (.25, .5, .75)]
        require(lengths[0] < lengths[1] < lengths[2], f"Reversed forearm taper {lengths}")
        sides.append(lengths)
    return np.mean(sides, axis=0).round(3).tolist()


def load_shapes(folder, cfg, weight, family):
    from morphbench.common.model import BodyModel
    from morphbench.morphs import MorphSet

    body = TEMPLATES[family].body
    stem = "malebody" if family == "himbo" else "femalebody"
    assets = folder / "meshes/actors/character/character assets"
    model = BodyModel.from_nif(assets / f"{stem}_{weight}.nif", cfg)
    fields = MorphSet.from_file(assets / f"{stem}.tri", cfg, model=model).by_shape
    visible = [body, "HIMBO - Boxers"] if family == "himbo" else [body, "Bra", "Panty"]
    return {k: (model.shapes[k], fields[k]) for k in visible}


def evaluate_build(folder, cfg, weight, profile, rows, detailed):
    family = profile["id"]
    body = TEMPLATES[family].body
    shapes = load_shapes(folder, cfg, weight, family)
    main, body_fields = shapes[body]
    require(rows[0].keys() <= body_fields.keys(), f"{family}: missing body controls")
    ratios = {}
    for name, (shape, controls) in shapes.items():
        points = shape.verts.astype(float)
        stats = screen(points, shape.tris, controls, profile["outputs"], rows)
        require(stats["controls"] and stats["nonPositive"] == 0,
                f"{folder.name} weight {weight} {name}: orientation {stats}")
        ratios[name] = round(stats["minRatio"], 5)
    result = dict(family=family, detail=detailed, weight=100 * weight, minAreaRatio=ratios)
    if detailed:
        base = main.verts.astype(float)
        fixed = join_mask(base, main.tris) == 0
        for key in DETAILS:
            require(not dense(body_fields[key], len(base))[fixed].any(), f"{key} moves a join")
        result["forearm"] = tapered_arms(base, main.tris, body_fields, rows[0])
    return result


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
            standard = json.loads((PROFILES / (family + ".json")).read_bytes())
            for label, profile in (("original", standard), ("variant", body_profile(family, "standard"))):
                folder = args.results / f"{label}-zero-{family}"
                rows = projections(profile, native, wasm)
                for weight in (0, 1):
                    stats = evaluate_build(folder, cfg, weight, profile, rows, label == "variant")
                    print(json.dumps(stats), flush=True)


if __name__ == "__main__":
    main()
