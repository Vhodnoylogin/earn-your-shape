"""Compare the shipped EYS profiles and stock bodies with a matching local build.

Read reference profiles from the actual installer. Optionally send temporary
model-space surfaces to a local, headless Blender for inspection.
"""
from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from minimum import (DETAILS, HERE, TEMPLATES, dense, evaluator, kernel,
                     load_shapes, projection_state, require)
from prepare import PROFILES, body_profile, calibrated_profile
from ranges import circumferences

STATES = {"rest": (0, 0), "low": (-1, -1), "muscle": (1, 0),
          "fat": (0, 1), "together": (1, 1), "fit": (1, -1), "soft": (-1, 1)}
SITES = ("upperArm", "forearm", "abdomen", "thigh", "calf")


def packaged_json(installer, suffix):
    members = [m for m in installer.infolist() if ("/" + m.filename).lower().endswith(suffix)]
    require(len(members) == 1, f"Expected one packaged file ending in {suffix}")
    return json.loads(installer.read(members[0]))


def shipped(installer, family):
    profile = packaged_json(installer, f"/skse/plugins/livingphysique/profiles/{family}.json")
    require(profile["id"] == family and profile["supported"], "Wrong reference profile")
    require(not any(o["name"].lower().startswith("eys_") for o in profile["outputs"]),
            "The reference already includes the experimental controls")
    return profile


def endpoints(profile, native, wasm):
    run = evaluator(profile, native, wasm)
    initial = run("initial", day=0)["state"]
    rows = {}
    for key, (muscle, reserve) in STATES.items():
        state = projection_state(initial, [muscle] * 6, reserve)
        rows[key] = run("evaluate", state=state)["morphs"]
    require(not any(rows["rest"].values()), "Rest is not neutral")
    idle = run("advance", day=1200, state=initial)
    require(idle["nutrition"]["reserve"] == -1
            and all(r["condition"] == -1 for r in idle["regions"].values())
            and rows["low"] == idle["morphs"],
            "Long inactivity disagrees with the lower endpoint")
    return rows


def surfaces(shapes, row):
    for name, (shape, fields) in shapes.items():
        v = shape.verts.astype(np.float64)
        for key, amount in row.items():
            if amount and key in fields:
                v += dense(fields[key], len(v)) * amount
        require(np.isfinite(v).all(), f"Invalid projection on {name}")
        yield name, v


def compare(results, cfg, family, weight, rows, scratch=None):
    body = TEMPLATES[family].body
    models = {key: load_shapes(results / f"{key}-zero-{family}", cfg, weight, family)
              for key in ("original", "variant")}
    source, local = models["original"], models["variant"]
    require(source.keys() == local.keys(), "Garment selection changed")
    for name in source:
        a, b = source[name][0], local[name][0]
        require(np.array_equal(a.tris, b.tris) and np.array_equal(a.verts, b.verts),
                f"Cannot compare different neutral surfaces on {name}")
    shape, stock = source[body]
    new = local[body][1]
    require(new.keys() == stock.keys() | DETAILS.keys(), "Unexpected local TRI controls")
    table = {}
    if scratch:
        models["author"] = local
        require(next(iter(source)) == body, "Expected body before integrated garment pieces")
    for label, shapes in models.items():
        table[label] = {}
        if scratch:
            buffers = {f"tri{i}": mesh.tris.astype(np.int32)
                       for i, (mesh, _) in enumerate(shapes.values())}
        for key, row in rows[label].items():
            require(row.keys() <= shapes[body][1].keys(), f"Missing morph in {label} {key}")
            posed = dict(surfaces(shapes, row))
            if scratch:
                buffers.update({f"{key}{i}": v.astype("<f4") for i, v in enumerate(posed.values())})
            values = circumferences(posed[body], shape.tris)
            table[label][key] = {
                "sections": dict(zip(SITES, values.round(5).tolist(), strict=True)),
                "xyzSha256": {k: sha256(v.astype("<f4").tobytes()).hexdigest()
                              for k, v in posed.items()},
            }
        if scratch:
            np.savez(scratch / f"{family}-{weight}-{label}.npz", **buffers)
    require(table["original"]["rest"] == table["variant"]["rest"], "Neutral shape changed")
    old, current = table["original"], table["variant"]
    for state in STATES.keys() - {"rest"}:
        require(old[state]["xyzSha256"][body] != current[state]["xyzSha256"][body],
                f"{family} {weight} {state} lacks visible geometry input")
    low, high = (current[s]["sections"] for s in ("low", "muscle"))
    require(low["forearm"] < low["upperArm"] and high["forearm"] < high["upperArm"],
            f"{family} {weight} forearm wider than upper arm")
    require(low["thigh"] < old["low"]["sections"]["thigh"], "Low thigh circumference regression")
    return dict(family=family, weight=weight * 100, vertices=len(shape.verts),
                bones=len(shape.bones), stockChannels=len(stock), localChannels=len(new), poses=table)


def inspect_build(args, scratch):
    options = dict(families=list(TEMPLATES), states=list(STATES),
                   render=args.render or [], views=str(args.results.resolve() / "views"))
    (scratch / "scene.json").write_text(json.dumps(options), encoding="utf-8")
    command = [str(args.blender.resolve(strict=True)), "-b", "--factory-startup", "--disable-autoexec",
               "--python-exit-code", "1", "--python", str(HERE / "intersections.py"), "--", str(scratch)]
    subprocess.run(command, check=True, stdout=sys.stderr)
    return json.loads((scratch / "summary.json").read_bytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("host", "results", "installer", "native", "editor", "original-editor"):
        parser.add_argument("--" + name, type=Path, required=True)
    parser.add_argument("--blender", type=Path, help="Optional Blender executable for surface checks")
    parser.add_argument("--render", choices=STATES, nargs="+",
                        help="Also render these states into a fresh views/ under --results")
    args = parser.parse_args()
    if args.render and not args.blender:
        parser.error("--render requires --blender")
    if args.render and (args.results / "views").exists():
        parser.error("Use a fresh views/ destination")
    sys.path.insert(0, str(args.host.resolve() / "app"))
    from morphbench.config import Config

    oracle = HERE.parent / "python/live_modes/wasm_oracle.cjs"
    report = dict(installerSha256=sha256(args.installer.read_bytes()).hexdigest(),
                  states=STATES, records=[])
    with ZipFile(args.installer) as installer, TemporaryDirectory(dir=args.results) as scratch, \
            kernel([str(args.native.resolve())]) as native, \
            kernel(["node", str(oracle), str(args.original_editor.resolve())]) as original, \
            kernel(["node", str(oracle), str(args.editor.resolve())]) as local:
        scratch = Path(scratch).resolve()
        cfg = Config(scratch / "settings.json")
        settings = json.loads((PROFILES.parent / "settings.json").read_bytes())
        settings["nutrition"]["mode"] = "standalone"
        require(packaged_json(installer, "/standalone/skse/plugins/livingphysique/settings.json")
                == settings, "The two builds use different standalone settings")
        for family in TEMPLATES:
            rows = {"original": endpoints(shipped(installer, family), native, original),
                    "variant": endpoints(body_profile(family, "standard"), native, local)}
            if args.blender:
                rows["author"] = endpoints(calibrated_profile(family, "standard"), native, local)
            for weight in (0, 1):
                report["records"].append(compare(args.results, cfg, family, weight, rows,
                                                 scratch if args.blender else None))
        if args.blender:
            report["inspection"] = inspect_build(args, scratch)
    print(json.dumps(report, allow_nan=False))


if __name__ == "__main__":
    main()
