"""A tighter numeric lower estimate for faces the independent caps cannot settle."""
from __future__ import annotations

import itertools

import numpy as np

# The upper chest can combine fourteen controls in the optional project.
# Keep enumeration bounded even when a different body carries more sliders.
MAX_AXES = 14


def refine(pairs, coeffs, outputs, cells, lower):
    """Estimate the minimum over sign-separated LP inputs at one fixed weight.

    On each fixed-sign cell the shipped linear/signedSmoothstep contributions
    are monotone per axis. Addition and clipping give per-output extrema on the
    cell corners, even when different outputs reach them at different corners.
    Use the editor's corner values, padded for float rounding. This is a numeric
    screen for these profiles, not a proof for arbitrary response functions.
    """
    result = lower.copy()
    difficult = np.flatnonzero(lower <= 1e-8)
    if not len(difficult):
        return result
    corners = outputs[cells]
    lows, highs = corners.min(axis=1) - 2e-6, corners.max(axis=1) + 2e-6
    left, right = np.asarray(pairs).T
    for face in difficult:
        column = coeffs[:, face]
        use = column != 0
        ids, remap = np.unique(np.r_[0, left[use], right[use]], return_inverse=True)
        if len(ids) - 1 > MAX_AXES:
            continue
        i, j = np.split(remap[1:], 2)
        c = column[use]
        axes = ids[1:] - 1
        boxes = np.stack((lows[:, axes], highs[:, axes]), axis=1)
        lo, hi = np.unique(boxes, axis=0).transpose(1, 0, 2)
        result[face] = max(result[face], chord_lower(i, j, c, lo, hi))
    return result


def chord_lower(i, j, c, lo, hi):
    """Bound 1 + sum(c * x_i * x_j), x_0 = 1, over a union of boxes.

    Replacing each pure square by its endpoint chord makes the expression
    multi-affine, with minimum at a box corner. A positive square coefficient
    can overestimate the true minimum by at most c * (hi - lo)^2 / 4.
    Mixed terms and negative squares need no downward correction.
    """
    flags = np.array(list(itertools.product((0, 1), repeat=lo.shape[1])))
    diagonal = np.where(i == j, np.maximum(c, 0), 0)
    bound = np.inf
    batch = min(16, max(1, 16384 // len(flags)))
    for start in range(0, len(lo), batch):
        low = lo[start:start + batch]
        width = hi[start:start + batch] - low
        x = np.ones((len(low), len(flags), low.shape[1] + 1))
        x[:, :, 1:] = low[:, None, :] + width[:, None, :] * flags
        values = (x[:, :, i] * x[:, :, j]) @ c
        correction = (width[:, i - 1] ** 2) @ diagonal / 4
        bound = min(bound, (1 + values.min(axis=1) - correction).min())
    return bound
