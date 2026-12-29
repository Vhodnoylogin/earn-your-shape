"""Fixed cross-sections of the upper arm. Geometry stays in memory."""
from __future__ import annotations

import numpy as np

from geometry import dense


def perimeter(points, faces, center, normal):
    """Length of the closest closed section winding once around the given point."""
    normal = np.asarray(normal, dtype=float)
    length = np.linalg.norm(normal)
    if normal.shape != (3,) or not 0 < length < np.inf:
        raise ValueError("Section needs a direction")
    normal = normal / length
    distance = (points - center) @ normal
    if not np.isfinite(distance).all() or np.any(abs(distance) < 1e-9):
        raise ValueError("Section is invalid or passes through a vertex")
    edges = np.stack([faces, np.roll(faces, -1, axis=1)], axis=-1)
    a, b = edges[(distance[edges] < 0).sum(axis=2) == 1].T
    if not len(a):
        raise ValueError("Section misses the mesh")
    hit = (points[a] * distance[b, None] - points[b] * distance[a, None])
    hit /= (distance[b] - distance[a])[:, None]
    # Each intersected triangle contributes a segment. Weld its endpoints
    # across triangles, including the two sides of a texture seam.
    xyz, ids = np.unique(np.round(hit, 6), axis=0, return_inverse=True)
    links = [[] for _ in xyz]
    for a, b in ids.reshape(-1, 2):
        if a == b:
            raise ValueError("Indeterminate section segment")
        links[a].append(b)
        links[b].append(a)
    first = int(np.linalg.norm(xyz - center, axis=1).argmin())
    ring = [first]
    used = {first}
    while True:
        neighbors = links[ring[-1]]
        if len(neighbors) != 2:
            raise ValueError("Open or ambiguous section")
        node = neighbors[0] if len(ring) == 1 or neighbors[0] != ring[-2] else neighbors[1]
        if node == first:
            break
        if node in used:
            raise ValueError("Self-touching section")
        ring.append(node)
        used.add(node)
    v = xyz[ring] - center
    v -= (v @ normal)[:, None] * normal
    if np.any(np.linalg.norm(v, axis=1) < 1e-6):
        raise ValueError("Section anchor is on the contour")
    w = np.roll(v, -1, axis=0)
    angles = np.arctan2(np.cross(v, w) @ normal, (v * w).sum(axis=1))
    if not np.isclose(abs(angles.sum()), 2 * np.pi):
        raise ValueError("Section does not surround its anchor")
    return float(np.linalg.norm(w - v, axis=1).sum())


def arm_sections(shape, controls, rows):
    """Use the same planes for all states, from forearm and upper arm skin weights."""
    base = shape.verts.astype(float)
    states = {"rest": base}
    for name, row in rows.items():
        states[name] = base + sum(value * dense(controls[key], len(base))
                                  for key, value in row.items() if value)
    result = {}
    for side in ("L", "R"):
        def anchor(bone):
            mask = shape.bones[f"NPC {side} {bone}"].mask(len(base))
            return np.average(base, weights=mask, axis=0)
        proximal = anchor(f"UpperarmTwist1 [{side}Ut1]")
        axis = anchor(f"Forearm [{side}Lar]") - proximal
        for fraction in (0.25, 0.50, 0.75):
            center = proximal + fraction * axis
            result[f"{side}{fraction:g}"] = {
                name: perimeter(mesh, shape.tris, center, axis)
                for name, mesh in states.items()}
    return result
