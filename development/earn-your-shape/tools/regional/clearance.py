"""Static skin-to-cloth checks on parts that actually contain both meshes."""
from __future__ import annotations

import numpy as np

from wardrobe import RADIUS


def vertex_normals(points, faces):
    a, b, c = (points[index] for index in faces.T)
    area = np.cross(b - a, c - a)
    normals = np.zeros_like(points, dtype=np.float64)
    for column in faces.T:
        np.add.at(normals, column, area)
    lengths = np.linalg.norm(normals, axis=1, keepdims=True)
    np.divide(normals, lengths, out=normals, where=lengths > 0)
    return normals


def _pairs(points, triangles):
    """Sweep skin points along Z and clip by the expanded face box on X/Y."""
    order = np.argsort(points[:, 2])
    height = points[order, 2]
    lower, upper = triangles.min(axis=1) - RADIUS, triangles.max(axis=1) + RADIUS
    begin = np.searchsorted(height, lower[:, 2])
    end = np.searchsorted(height, upper[:, 2], side="right")
    active = np.flatnonzero(end > begin)
    # Limit potential matches per batch even for a plate spanning the whole body.
    step = max(1, 500_000 // len(points))
    for offset in range(0, len(active), step):
        subset = active[offset:offset + step]
        sizes = end[subset] - begin[subset]
        f = np.repeat(subset, sizes)
        start = begin[subset] - (sizes.cumsum() - sizes)
        v = order[np.repeat(start, sizes) + np.arange(len(f))]
        close = np.ones(len(f), dtype=bool)
        for axis in (0, 1):
            close &= (lower[f, axis] <= points[v, axis]) & (points[v, axis] <= upper[f, axis])
        if close.any():
            yield v[close], f[close]


def dot(a, b):
    return np.einsum("...i,...i->...", a, b)


def distance(points, rays, triangles):
    """Signed distance along a rest-skin normal, or NaN outside that cloth face."""
    a, b, c = triangles[..., 0, :], triangles[..., 1, :], triangles[..., 2, :]
    u, v = b - a, c - a
    normal = np.cross(u, v)
    denom = dot(rays, normal)
    good = denom > np.maximum(1e-12, .45 * np.linalg.norm(normal, axis=-1))
    # Ray/triangle intersection. Reject nearly tangent surfaces, flipped cloth,
    # tiny triangles and projections that crossed a garment edge.
    safe = np.where(good, denom, 1)
    shift = a - points
    side = np.cross(shift, rays)
    s, t = dot(side, v) / safe, -dot(side, u) / safe
    inside = good & (s >= 0) & (t >= 0) & (s + t <= 1)
    return np.where(inside, dot(shift, normal) / safe, np.nan)


def anchors(skin, faces, cloth, triangles):
    """Pair each covered skin vertex with the closest outward fabric triangle."""
    normals = vertex_normals(skin, faces)
    selected = []
    tri = cloth[triangles]
    for vertex, face in _pairs(skin, tri):
        d = distance(skin[vertex], normals[vertex], tri[face])
        ok = (d >= 0) & (d <= RADIUS)
        if ok.any():
            selected.append((vertex[ok], face[ok], d[ok]))
    if not selected:
        return None
    vertex, face, d = [np.concatenate(arrays) for arrays in zip(*selected, strict=True)]
    by_depth = np.lexsort((d, vertex))
    first = np.unique(vertex[by_depth], return_index=True)[1]
    chosen = by_depth[first]
    index = vertex[chosen]
    return index, triangles[face[chosen]], normals[index]


def compare(skin, cloth, mapping, skin_moves, cloth_moves):
    """Same skin vertices, same rays and same cloth triangles in both versions."""
    vertices, faces, normals = mapping
    before, after = (
        distance(skin[vertices] + body[:, vertices], normals, cloth[faces] + fabric[:, faces])
        for body, fabric in zip(skin_moves, cloth_moves, strict=True)
    )
    observed = np.isfinite(before) & np.isfinite(after)
    # Ignore contacts within the tolerance band. A positive gap becoming
    # negative is a candidate for inspection, not a claim about rendered pixels.
    new = (before >= .02) & (after <= -.02)
    old = (before <= -.02) & observed
    loss = np.max(before - after, where=observed, initial=0.)
    return int(observed.sum()), int(old.sum()), float(loss), np.nonzero(new)
