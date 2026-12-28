"""A controlled elbow/knee sensitivity experiment on the installed high weight NIF.

This is a synthetic flexion, not a Skyrim animation. Calculate common pivots from
the reference mesh. Use each part's own skin weights to move both the original
vertices and their TRIP vectors. Nothing from an input mesh is written out.
"""
from __future__ import annotations

import math

import numpy as np

from meshes import Piece, Shape
from wardrobe import main_shape

ELBOW_ANGLES = (30, 45, 60, 75, 90)
JOINTS = (
    ("Forearm", "Lar", ("Forearm", "ForearmTwist1", "ForearmTwist2", "Hand", "Finger")),
    ("Calf", "Clf", ("Calf", "RearCalf", "Foot", "Toe")),
)


def joints(body, elbow=60, knee=-40):
    result = {}
    for side in ("L", "R"):
        for (part, code, children), angle in zip(JOINTS, (elbow, knee), strict=True):
            name = f"NPC {side} {part} [{side}{code}]"
            m = np.asarray(body.skin_to_bone[name])
            # Only the bind-space location of the bone origin is used.
            if (m.shape != (4, 4) or not np.isfinite(m).all()
                    or not np.allclose(m[3], [0, 0, 0, 1]) or np.linalg.det(m[:3, :3]) <= 0
                    or not np.allclose(np.linalg.svd(m[:3, :3], compute_uv=False), 1, rtol=1e-4)):
                raise ValueError(f"Unsuitable reference joint: {name}")
            pivot = np.linalg.solve(m[:3, :3], -m[:3, 3])
            c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
            delta = np.array([[0., 0., 0.], [0., c - 1, -s], [0., s, c - 1]])
            result[tuple(f"NPC {side} {child}" for child in children)] = pivot, delta
    return result


def bend(shape, source, hinges):
    n = len(shape.high)
    weights = np.zeros((n, len(hinges)))
    total = np.zeros(n)
    for name, bone in source.bones.items():
        indices = np.fromiter(bone.weights, dtype=np.int64)
        values = np.fromiter(bone.weights.values(), dtype=np.float64)
        if np.any((indices < 0) | (indices >= n)) or not np.isfinite(values).all() or (values < 0).any():
            raise ValueError(f"{shape.name}: bad skin data")
        total[indices] += values
        for i, children in enumerate(hinges):
            if name.startswith(children):
                weights[indices, i] += values
                break
    if not source.bones or (total <= 0).any():
        raise ValueError(f"{shape.name}: missing skin influences")
    weights /= total[:, None]
    moving = np.flatnonzero(weights.any(axis=1))
    base = shape.high.astype(np.float64)
    posed = base.copy()
    deltas = {k: v.astype(np.float64) for k, v in shape.deltas.items()}
    for i, (pivot, delta) in enumerate(hinges.values()):
        selected = np.flatnonzero(weights[:, i])
        factor = weights[selected, i, None]
        posed[selected] += ((base[selected] - pivot) @ delta.T) * factor
        for key, value in deltas.items():
            value[selected] += (shape.deltas[key][selected] @ delta.T) * factor
    return Shape(shape.name, posed, posed, shape.faces, deltas), len(moving)


def flexed(family, pieces, rigs):
    """Generate one pose at a time. Same model-space hinges for body and clothing."""
    body = pieces[0]
    reference = rigs[body.label].shapes[main_shape(body, family).name]
    for angle in ELBOW_ANGLES:
        hinges = joints(reference, elbow=angle)
        for piece in pieces:
            posed = Piece(f"{piece.label}.elbow{angle}", {}, piece.binding)
            moved = 0
            for name, shape in piece.shapes.items():
                mesh = rigs[piece.label].shapes[name]
                posed.shapes[name], count = bend(shape, mesh, hinges)
                moved += count
            if piece is body and not moved:
                raise ValueError(f"{piece.label}: reference body has no moving joint weights")
            if moved:
                yield posed, moved
