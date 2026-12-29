"""Resolve shape-local NIF coordinates in the reference body's skin frame."""
from __future__ import annotations

from itertools import product

import numpy as np

from wardrobe import main_shape

# Well below both the 0.02 clearance band and the 1.5 contact radius.
POSITION = .001
RIGIDITY = 1e-4


def relative_frame(body, source, points):
    """For a common bone, B_reference * p_reference = B_local * p_local."""
    shared = sorted(body.keys() & source.keys())
    if not shared:
        raise ValueError("No shared body bone for shape placement")
    reference, local = (np.asarray([bones[key] for key in shared], dtype=np.float64)
                        for bones in (body, source))
    for matrices in (reference, local):
        if (matrices.shape != (len(shared), 4, 4) or not np.isfinite(matrices).all()
                or not np.allclose(matrices[:, 3], [0, 0, 0, 1], rtol=0, atol=1e-7)):
            raise ValueError("Invalid skin bind transform")
    try:
        transforms = np.linalg.solve(reference, local)
    except np.linalg.LinAlgError as error:
        raise ValueError("Singular skin bind transform") from error
    rotation, translation = transforms[:, :3, :3], transforms[:, :3, 3]
    if (not np.isfinite(transforms).all() or (np.linalg.det(rotation) <= 0).any()
            or np.abs(np.linalg.svd(rotation, compute_uv=False) - 1).max() > RIGIDITY):
        raise ValueError("Expected a rigid shape-to-body transform")
    # Evaluate error in NIF units on all eight corners of the shape's box.
    # The norm of any affine residual is bounded by the worst corner.
    box = np.array(list(product(*zip(points.min(axis=0), points.max(axis=0), strict=True))))
    mapped = box @ rotation.transpose(0, 2, 1) + translation[:, None]
    if np.linalg.norm(mapped - box, axis=-1).max() <= POSITION:
        return np.eye(4)
    left, _, right = np.linalg.svd(rotation.mean(axis=0))
    frame = np.eye(4)
    frame[:3, :3] = left @ right
    frame[:3, 3] = mapped.mean(axis=(0, 1)) - frame[:3, :3] @ box.mean(axis=0)
    fit = box @ frame[:3, :3].T + frame[:3, 3]
    if np.linalg.det(frame[:3, :3]) <= 0 or np.linalg.norm(mapped - fit, axis=-1).max() > POSITION:
        raise ValueError("Shared bones disagree on skin placement")
    return frame


def place(shape, body):
    low = relative_frame(body, shape.palettes[0], shape.low)
    high = relative_frame(body, shape.palettes[1], shape.high)
    if (np.abs(low[:3, :3] - high[:3, :3]).max() > RIGIDITY
            or np.abs(low[:3, 3] - high[:3, 3]).max() > POSITION):
        raise ValueError("Skin placement changes between NIF weights")
    if np.array_equal(low, np.eye(4)) and np.array_equal(high, np.eye(4)):
        return False
    # Geometry contains copies local to the analysis. Directions do not translate.
    shape.low = shape.low @ low[:3, :3].T + low[:3, 3]
    shape.high = shape.high @ high[:3, :3].T + high[:3, 3]
    shape.deltas = {k: delta @ high[:3, :3].T for k, delta in shape.deltas.items()}
    return True


def align(family, body, pieces):
    reference = main_shape(body, family).palettes[1]
    adjusted = []
    for piece in pieces:
        for name, shape in piece.shapes.items():
            try:
                if place(shape, reference):
                    adjusted.append({"item": piece.label, "shape": name})
            except ValueError as error:
                raise ValueError(f"{piece.label}/{name}: {error}") from error
    return adjusted
