"""Inspect signed face changes relative to stock on the same local meshes."""
from __future__ import annotations

import numpy as np

import clearance
from profiles import EXTRA, RECIPES, regional_profile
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


def agreement(triangles, reference):
    """Cosine to the rest normal. Treat a collapsed triangle as the worst fit."""
    a, b, c = triangles.transpose(1, 0, 2)
    normal = np.cross(b - a, c - a)
    scale = np.linalg.norm(normal, axis=1) * np.linalg.norm(reference, axis=1)
    return np.divide(np.einsum("ij,ij->i", normal, reference), scale,
                     out=np.full(len(reference), -1.), where=scale > 1e-20)


def implicated(shape, faces, stock, candidate, projected, reference):
    # Compare one row at a time on just the newly reversed faces. A channel
    # can affect a sleeve yet counteract the fold (e.g. 3BA ForearmSize).
    # Reverting such a channel would weaken the result and worsen the fit.
    triangles = projected[faces]
    current = agreement(triangles, reference)
    explained = np.zeros(len(faces), dtype=bool)
    affected = {}
    names = set()
    for name, delta in shape.deltas.items():
        if stock[name] == candidate[name]:
            continue
        offsets = delta[faces].astype(np.float64)
        moves = np.any(offsets != offsets[:, :1], axis=(1, 2))
        if not moves.any():
            continue
        affected[name] = moves
        reverted = triangles + (stock[name] - candidate[name]) * offsets
        improves = moves & (agreement(reverted, reference) > current + 1e-10)
        if improves.any():
            names.add(name)
            explained |= improves
    # Coupled or degenerate failures may have no individually helpful undo.
    # Fall back to all edge-changing controls for those faces only.
    names.update(k for k, moves in affected.items() if (moves & ~explained).any())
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


def inspect(piece, cases, weights=WEIGHTS):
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
        for weight in weights:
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
                    index = start + case
                    unsafe.update(implicated(shape, faces[new[case]], stock[index], regional[index],
                                              origin + candidate[index], reference[new[case]]))
                if new.any() and len(out["examples"]) < 8:
                    case, _ = np.argwhere(new)[0]
                    out["examples"].append(["face", shape.name, int(weight * 100),
                                            labels[start + case], int(new.sum())])
    out["unsafe"] = sorted(unsafe)
    return out


def qualify(family, profile, approved, pieces, native, plugin=None, rigs=None):
    """Repeat after a veto: reverting one row can uncover another interaction."""
    attempts = []
    remaining = set(approved)
    reduced = set()
    while remaining & RECIPES[family].keys():
        candidate = regional_profile(profile, family, remaining, reduced)
        cases = projections(native, plugin, family, candidate)
        rows = {piece.label: inspect(piece, cases) for piece in pieces}
        if rigs is not None and not any(row["added"] or row["addedOutside"] for row in rows.values()):
            from flexion import flexed
            for posed, count in flexed(family, pieces, rigs):
                rows[posed.label] = {**inspect(posed, cases, weights=(1,)), "weightedVertices": count}
        failures = {name for row in rows.values() for name in row["unsafe"]}
        added = sum(row["added"] + row["addedOutside"] for row in rows.values())
        if added and (not failures or not failures <= remaining):
            raise ValueError(f"{family}: could not isolate changed surface motion")
        # Drop optional extras before attenuating any overlapping stock slider.
        # Each veto moves at least one row from full to quarter strength or off.
        remove = failures & EXTRA[family].keys()
        soften = set()
        if not remove:
            remove = failures & reduced
            soften = failures - reduced
        attempts.append({"states": len(cases), "items": rows, "removedControls": sorted(remove),
                         "reducedControls": sorted(soften)})
        if not added:
            return candidate, attempts
        reduced = (reduced | soften) - remove
        remaining -= remove
    raise ValueError(f"{family}: no safe regional controls in the sampled wardrobe")
