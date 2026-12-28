"""Inspect signed face changes relative to stock on the same local meshes."""
from __future__ import annotations

import numpy as np

import clearance
from profiles import regional_profile
from trajectories import projections
from wardrobe import SKIN, WEIGHTS, is_skin


def motion(shape, vectors):
    names = list(shape.deltas)
    if not names:
        return np.zeros((len(vectors), len(shape.low), 3))
    table = np.array([shape.deltas[k] for k in names], dtype=np.float64)
    coeff = np.array([[row[k] for k in names] for row in vectors], dtype=np.float64)
    return np.einsum("ij,jkl->ikl", coeff, table)


def normals(points, faces):
    a, b, c = (points[:, column] for column in faces.T)
    return np.cross(b - a, c - a)


def reversals(points, faces, reference):
    dot = np.einsum("cij,ij->ci", normals(points, faces), reference)
    if not np.isfinite(dot).all():
        raise ValueError("Non-finite projected face")
    return dot <= 0


def implicated(shape, faces, stock, candidate):
    # Only controls that changed and alter a triangle edge can turn its
    # normal. A common translation of the three corners has no effect.
    names = set()
    for name, delta in shape.deltas.items():
        if stock[name] != candidate[name] and np.any(delta[faces] != delta[faces[:, :1]]):
            names.add(name)
    return names


def check_layer(skin, fabric, origin, weight, skin_moves, fabric_moves, cases, out, unsafe):
    body = skin.points(weight).astype(np.float64)
    link = clearance.anchors(body, skin.faces, origin, fabric.faces)
    if link is None:
        return
    vertex, faces, _ = link
    out["anchors"] += len(vertex)
    for start in range(0, len(cases), 4):
        batch = slice(start, start + 4)
        count, old, loss, (tests, samples) = clearance.compare(
            body, origin, link, tuple(d[batch] for d in skin_moves), tuple(d[batch] for d in fabric_moves))
        out["comparisons"] += count
        out["stockOutside"] += old
        out["addedOutside"] += len(samples)
        out["maxGapLoss"] = max(out["maxGapLoss"], loss)
        for index in np.unique(tests):
            affected = samples[tests == index]
            label, before, after = cases[start + index]
            for control in skin.deltas.keys() | fabric.deltas.keys():
                if before[control] == after[control]:
                    continue
                a, b = skin.deltas.get(control), fabric.deltas.get(control)
                # A displacement common to the skin point and all three cloth
                # corners cannot change the clearance along the selected ray.
                body_shift = 0 if a is None else a[vertex[affected], None]
                cloth_shift = 0 if b is None else b[faces[affected]]
                if np.any(body_shift != cloth_shift):
                    unsafe.add(control)
            if len(out["examples"]) < 8:
                out["examples"].append(["gap", fabric.name, int(weight * 100), label, len(affected)])


def inspect(piece, cases):
    labels, stock, regional = zip(*cases, strict=True)
    unsafe = set()
    out = {"shapes": len(piece.shapes), "peakSkin": 0.0, "peakCloth": 0.0,
           "added": 0, "removed": 0, "stock": 0, "examples": [],
           "anchors": 0, "comparisons": 0, "stockOutside": 0, "addedOutside": 0, "maxGapLoss": 0.0}
    skin = next((shape for shape in piece.shapes.values()
                 if any(shape.name in names for names in SKIN.values())), None)
    skin_moves = (motion(skin, stock), motion(skin, regional)) if skin is not None else None
    for shape in piece.shapes.values():
        base, candidate = skin_moves if shape is skin else (motion(shape, stock), motion(shape, regional))
        diff = np.linalg.norm(candidate - base, axis=2)
        key = "peakSkin" if is_skin(shape.name) else "peakCloth"
        out[key] = max(out[key], float(diff.max()))
        for weight in WEIGHTS:
            origin = shape.points(weight).astype(np.float64)
            if skin is not None and not is_skin(shape.name):
                check_layer(skin, shape, origin, weight, skin_moves, (base, candidate), cases, out, unsafe)
            normal = normals(origin[None], shape.faces)[0]
            good = np.linalg.norm(normal, axis=1) > 1e-10
            faces, reference = shape.faces[good], normal[good]
            for start in range(0, len(labels), 8):
                batch = slice(start, start + 8)
                prior = reversals(origin + base[batch], faces, reference)
                after = reversals(origin + candidate[batch], faces, reference)
                new = after & ~prior
                out["stock"] += int(prior.sum())
                out["added"] += int(new.sum())
                out["removed"] += int((prior & ~after).sum())
                for case in np.flatnonzero(new.any(axis=1)):
                    unsafe.update(implicated(shape, faces[new[case]], stock[start + case], regional[start + case]))
                if new.any() and len(out["examples"]) < 8:
                    case, _ = np.argwhere(new)[0]
                    out["examples"].append(["face", shape.name, int(weight * 100),
                                            labels[start + case], int(new.sum())])
    out["unsafe"] = sorted(unsafe)
    return out


def qualify(family, profile, approved, pieces, native, plugin=None):
    """Repeat after a veto: reverting one row can uncover another interaction."""
    attempts = []
    remaining = set(approved)
    while remaining:
        candidate = regional_profile(profile, family, remaining)
        cases = projections(native, plugin, family, candidate)
        rows = {piece.label: inspect(piece, cases) for piece in pieces}
        failures = {name for row in rows.values() for name in row["unsafe"]}
        added = sum(row["added"] + row["addedOutside"] for row in rows.values())
        attempts.append({"states": len(cases), "items": rows, "removedControls": sorted(failures)})
        if not added:
            return candidate, attempts
        if not failures or not failures <= remaining:
            raise ValueError(f"{family}: could not isolate changed surface motion")
        remaining -= failures
    raise ValueError(f"{family}: no safe regional controls in the sampled wardrobe")
