"""Inspect local BodySlide output in place and emit aggregate measurements only."""
from __future__ import annotations

from pathlib import Path, PureWindowsPath

import numpy as np

from cases import BODY, EXTRA, REFERENCE, cases, sample_points
from geometry import arm_response, control_metrics, dense, screen, seam_test
from projection import project, sha
from sections import arm_sections


def matching_pair(low, high, tri, expected):
    """Reject a different topology, duplicate names and stale body references."""
    if tri.kind != "TRIP" or set(low.shapes) != set(high.shapes) or not tri.by_shape:
        raise ValueError("Unmatched body pair or wrong TRI format")
    if set(tri.by_shape) - set(low.shapes):
        raise ValueError("Missing geometry for a TRI shape")
    for model in low, high:
        bindings = model.body_tri_bindings or ()
        if (model.duplicate_shape_names or len(bindings) != 1
                or PureWindowsPath(bindings[0]) != PureWindowsPath(expected)):
            raise ValueError("Ambiguous shapes or BODYTRI binding")
    for name, a in low.shapes.items():
        b = high.shapes[name]
        if a.verts.shape != b.verts.shape or not np.array_equal(a.tris, b.tris):
            raise ValueError("Incompatible weight endpoints")
        for morph in tri.by_shape.get(name, {}).values():
            dense(morph, len(a.verts))


def describe_presence(tri, controls):
    if tri.kind != "TRIP":
        raise ValueError("Expected a body TRI")
    return {name: sorted(k for k, v in tri.for_morph(name).items() if v.vertex_count)
            for name in controls}


def scores(low, high, tri, body, projections, cells):
    summary = {}
    for weight in (0, 0.5, 1):
        results = {}
        for name, a in low.shapes.items():
            b = high.shapes[name]
            base = (1 - weight) * a.verts.astype(float) + weight * b.verts.astype(float)
            result = screen(base, a.tris, tri.by_shape.get(name, {}), body["outputs"],
                            projections, cells)
            if result["controls"]:
                results[name] = result
        if not results:
            raise ValueError("No matching shapes")
        worst = min(results, key=lambda n: results[n]["minRatio"])
        summary[str(weight)] = {
            "worstShape": worst,
            "minRatio": results[worst]["minRatio"],
            "nonPositive": sum(r["nonPositive"] for r in results.values()),
            "boxUnresolved": sum(r["boxUnresolved"] for r in results.values()),
            "cellUnresolved": sum(r["cellUnresolved"] for r in results.values()),
            "lowerEstimate": min(r["lowerEstimate"] for r in results.values()),
            "degenerate": sum(r["degenerate"] for r in results.values()),
            "triangles": sum(r["triangles"] for r in results.values()),
            "affected": {k: r["nonPositive"] for k, r in results.items() if r["nonPositive"]},
        }
    return summary


def audit(family: str, generated: Path, stock: Path, editor: Path, cfg):
    from morphbench.common.model import BodyModel
    from morphbench.morphs import MorphSet

    stem = "malebody" if family == "himbo" else "femalebody"
    expected = Path("actors/character/character assets") / (stem + ".tri")
    files = {"low": generated / f"{stem}_0.nif", "high": generated / f"{stem}_1.nif",
             "generated": generated / expected.name, "stock": stock / expected.name,
             "first": stock / ("1stperson" + expected.name)}
    digests = {k: sha(path) for k, path in files.items()}
    low, high = (BodyModel.from_nif(files[k], cfg) for k in ("low", "high"))
    tri = MorphSet.from_file(files["generated"], cfg, model=high)
    matching_pair(low, high, tri, expected)
    if (low.source_sha256, high.source_sha256, tri.source_sha256) != (
            digests["low"], digests["high"], digests["generated"]):
        raise ValueError("Inconsistent input files")
    part = BODY[family]
    shape = high.shapes[part]
    controls = tri.by_shape[part]
    extra = [item[0] for item in EXTRA[family]]
    names = [REFERENCE[family], *extra]
    variants = cases(family)
    missing = {o["name"] for o in variants["extra"]["outputs"]
               if o["name"] not in controls or not controls[o["name"]].vertex_count}
    if missing:
        raise ValueError("Missing measured body controls " + ", ".join(sorted(missing)))
    coverage = {"generated": describe_presence(tri, names)}
    for role in ("stock", "first"):
        coverage[role] = describe_presence(MorphSet.from_file(files[role], cfg), names)

    states, cells = sample_points()
    pose_indices = [states.index((*pair, 0, 0, 0, 0, 0))
                    for pair in ((1, 0), (0, 1), (1, 1))]
    report = dict(profile=family, sha256=digests, samples=len(states), cells=len(cells), coverage=coverage,
                  bodyVertices=shape.vertex_count, targetCount=len(controls),
                  metrics=control_metrics(shape, controls, names),
                  seams=[seam_test(m.shapes[part].verts, m.shapes[part].tris, controls, extra)
                         for m in (low, high)], cases={})
    trained = {}
    for label, body in variants.items():
        rows = project(editor, body, states)
        if label in ("released", "extra"):
            trained[label] = rows[pose_indices[2]]
        report["cases"][label] = {
            "response": arm_response(controls, shape.vertex_count, [rows[i] for i in pose_indices]),
            "weights": scores(low, high, tri, body, rows, cells),
        }
    report["sections"] = {key: arm_sections(model.shapes[part], controls, trained)
                          for key, model in (("low", low), ("high", high))}
    if any(sha(path) != digests[k] for k, path in files.items()):
        raise ValueError("An input changed during measurement")
    return report
