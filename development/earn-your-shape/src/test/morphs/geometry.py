"""Read-only deformation measurements in the undeformed mesh's local space."""
from __future__ import annotations

import numpy as np

from envelope import refine


def dense(morph, count: int) -> np.ndarray:
    """Validate the sparse position records before matching by vertex index."""
    out = np.zeros((count, 3), dtype=np.float64)
    if morph is None:
        return out
    indices = np.asarray(morph.indices)
    offsets = np.asarray(morph.offsets)
    if (indices.ndim != 1 or indices.dtype.kind not in "iu"
            or offsets.shape != (len(indices), 3) or not np.isfinite(offsets).all()
            or len(np.unique(indices)) != len(indices)
            or np.any(indices < 0) or np.any(indices >= count)):
        raise ValueError("Invalid or ambiguous sparse morph")
    out[indices] = offsets
    return out


def normal_motion(points, faces, delta):
    """Fraction of absolute normal flux along the rest face winding.

    Use area-weighted geometric normals. The inspected NIFs have no usable
    vertex normals. Tangential motion cannot by itself create a positive score.
    """
    a, b, c = points[faces].astype(np.float64).transpose(1, 0, 2)
    area_vectors = np.cross(b - a, c - a)
    flux = np.einsum("ij,ij->i", delta[faces].mean(axis=1), area_vectors)
    magnitude = np.abs(flux).sum()
    if not np.isfinite(magnitude):
        raise ValueError("Invalid normal motion")
    return float(flux.clip(min=0).sum() / magnitude) if magnitude else None


def control_metrics(shape, controls: dict, names: list[str]) -> dict:
    """Compare controls by angle and skin weights, without reconstructing anatomy."""
    n = len(shape.verts)
    groups = ("clavicle", "upperarm", "forearm", "spine")
    masks = np.zeros((len(groups), n))
    total = np.zeros(n)
    for key, bone in shape.bones.items():
        weight = bone.mask(n).astype(np.float64)
        if not np.isfinite(weight).all() or np.any(weight < 0):
            raise ValueError("Invalid skin weight")
        total += weight
        for group, col in zip(groups, masks, strict=True):
            if group in key.lower():
                col += weight
    np.divide(masks, total, out=masks, where=total > 0)
    ref = dense(controls[names[0]], n)
    if not np.any(ref):
        raise ValueError("No measured offset on the reference control")
    result = {}
    for name in names:
        d = dense(controls.get(name), n)
        power = (d * d).sum(axis=1)
        if not power.any():
            result[name] = None
            continue
        similarity = np.vdot(d, ref) / (np.linalg.norm(d) * np.linalg.norm(ref))
        fractions = masks @ power / power.sum()
        result[name] = dict(vertices=int(np.count_nonzero(power)),
                            peak=float(np.sqrt(power.max())), norm=float(np.linalg.norm(d)),
                            cosine=float(similarity),
                            positiveFluxShare=normal_motion(shape.verts, shape.tris, d),
                            **dict(zip(groups, fractions.tolist())))
    return result


def normal_polynomial(points: np.ndarray, faces: np.ndarray, deltas: np.ndarray):
    """For each triangle, expand signed projected area ratio as a quadratic.

    The first column is the constant 1. Cross terms include both edge orders.
    For a degenerate rest triangle the reference direction is undefined.
    """
    if (points.ndim != 2 or points.shape[1] != 3 or not np.isfinite(points).all()
            or deltas.ndim != 3 or deltas.shape[1:] != points.shape or not np.isfinite(deltas).all()
            or faces.ndim != 2 or faces.shape[1] != 3 or faces.dtype.kind not in "iu"
            or np.any(faces < 0) or np.any(faces >= len(points))):
        raise ValueError("Invalid geometry")
    parts = np.concatenate([points[None], deltas]).astype(np.float64, copy=False)
    first = parts[:, faces[:, 1]] - parts[:, faces[:, 0]]
    second = parts[:, faces[:, 2]] - parts[:, faces[:, 0]]
    rest = np.cross(first[0], second[0])
    area2 = np.einsum("ij,ij->i", rest, rest)
    valid = area2 > 0
    if not np.any(valid):
        raise ValueError("No non-degenerate faces")
    ref = rest[valid] / area2[valid, None]
    first, second = first[:, valid], second[:, valid]
    pairs = [(i, j) for i in range(1, len(parts)) for j in range(i + 1)]
    terms = []
    for i, j in pairs:
        product = np.cross(first[i], second[j])
        if i != j:
            product += np.cross(first[j], second[i])
        terms.append(np.einsum("ij,ij->i", product, ref))
    coeffs = np.asarray(terms).reshape(len(pairs), len(ref))
    if not np.isfinite(coeffs).all():
        raise ValueError("Unbounded projection")
    return pairs, coeffs, int((~valid).sum())


def evaluate_grid(pairs, coeffs, samples, limits):
    """Return exact sampled minima and a conservative independent interval check.

    All samples are LP outputs. The cap box includes combinations which LP may
    never emit. A low interval bound is inconclusive on that triangle.
    """
    if (len(samples) == 0 or samples.ndim != 2 or limits.shape != (samples.shape[1], 2)
            or not np.isfinite(samples).all() or not np.isfinite(limits).all()
            or np.any(limits[:, 0] > 0) or np.any(limits[:, 1] < 0)
            or np.any(samples < limits[:, 0]) or np.any(samples > limits[:, 1])):
        raise ValueError("Invalid sample matrix or output limits")
    inputs = np.column_stack((np.ones(len(samples)), samples))
    bounds = np.vstack(([1.0, 1.0], limits))
    lower = np.ones(coeffs.shape[1])
    for (i, j), column in zip(pairs, coeffs, strict=True):
        products = np.outer(bounds[i], bounds[j])
        lo = 0 if i == j else products.min()
        lower += np.minimum(lo * column, products.max() * column)
    worst = np.full(len(lower), np.inf)
    if not len(pairs):
        return np.ones_like(lower), lower
    # Only distinct LP outputs need to be sampled. Keep peak memory bounded.
    data = np.unique(inputs, axis=0)
    for start in range(0, len(data), 96):
        batch = data[start:start + 96]
        products = np.column_stack([batch[:, i] * batch[:, j] for i, j in pairs])
        worst = np.minimum(worst, 1 + (products @ coeffs).min(axis=0))
    if not np.isfinite(worst).all() or not np.isfinite(lower).all() or np.any(worst < lower - 1e-8):
        raise ValueError("Inconsistent projected area")
    return worst, lower


def screen(points, faces, controls, outputs, rows, cells=None) -> dict:
    present = [o for o in outputs if o["name"] in controls]
    if not present:
        return {"controls": 0}
    delta = np.stack([dense(controls[o["name"]], len(points)) for o in present])
    matrix = np.array([[row[o["name"]] for o in present] for row in rows], dtype=np.float64)
    # The final projection converts a bound to binary32, even when it rounds outward.
    limits = np.array([[o["minimum"], o["maximum"]] for o in present],
                      dtype=np.float32).astype(np.float64)
    pairs, coeffs, skipped = normal_polynomial(points, faces, delta)
    worst, lower = evaluate_grid(pairs, coeffs, matrix, limits)
    tighter = lower if cells is None else refine(pairs, coeffs, matrix, cells, lower)
    if not np.isfinite(tighter).all() or np.any(worst < tighter - 1e-8):
        raise ValueError("Output cells fail to enclose observed deformations")
    return dict(controls=len(present), triangles=len(worst), degenerate=skipped,
                minRatio=float(worst.min()), nonPositive=int((worst <= 0).sum()),
                boxUnresolved=int((lower <= 1e-8).sum()),
                cellUnresolved=int((tighter <= 1e-8).sum()), lowerEstimate=float(tighter.min()))


def seam_test(points, faces, controls, added):
    """Check added targets at exact duplicate positions and open boundary cuts."""
    xyz, groups, copies = np.unique(points, axis=0, return_inverse=True, return_counts=True)
    groups = groups.ravel()
    edges = np.concatenate([faces[:, [a, b]] for a, b in ((0, 1), (1, 2), (2, 0))])
    _, directed = np.unique(groups[edges], axis=0, return_counts=True)
    unique, counts = np.unique(np.sort(groups[edges], axis=1), axis=0, return_counts=True)
    boundary = np.unique(unique[counts == 1])
    open_cut = np.isin(groups, boundary)
    moves = {}
    for key in added:
        delta = dense(controls[key], len(points))
        low = np.full(xyz.shape, np.inf)
        high = -low
        np.minimum.at(low, groups, delta)
        np.maximum.at(high, groups, delta)
        moves[key] = dict(separated=int(np.any(high != low, axis=1).sum()),
                          cutMoved=int(np.any(delta[open_cut] != 0, axis=1).sum()))
    return dict(duplicates=int((copies > 1).sum()), boundary=len(boundary),
                nonManifoldEdges=int((counts > 2).sum()),
                repeatedDirectedEdges=int((directed > 1).sum()), moves=moves)


def arm_response(controls, count, rows):
    """Compare the two projected displacement fields using their Gram matrix."""
    names = [key for key in rows[0] if any(row[key] for row in rows)]
    directions = np.stack([dense(controls[key], count).ravel() for key in names])
    amounts = np.asarray([[row[key] for key in names] for row in rows])
    gram = amounts @ (directions @ directions.T) @ amounts.T
    lengths = np.sqrt(gram.diagonal())
    if len(rows) != 3 or not np.all(lengths > 0):
        raise ValueError("Need three nonzero arm responses")
    return dict(arms=float(lengths[0]), shoulders=float(lengths[1]), both=float(lengths[2]),
                cosine=float(gram[0, 1] / (lengths[0] * lengths[1])))
