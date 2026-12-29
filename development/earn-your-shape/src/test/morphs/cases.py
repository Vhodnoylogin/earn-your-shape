"""Candidate Living Physique settings, kept out of distributed profiles."""
from __future__ import annotations

import itertools
import random
from copy import deepcopy
from pathlib import Path

from projection import REGIONS, profile, project, with_controls

# Input names and gains only. Neither displacements nor masks come from a mod.
EXTRA = {
    "himbo": [("ArmsBrachio", "arms", 0, 0.25), ("ArmsDeltsUpper", "shoulders", 0, 0.35)],
    "cbbe": [("MuscleMoreArms_v2", "shoulders", 0, 0.10)],
    "3ba": [("MuscleMoreArms_v2", "shoulders", 0, 0.10)],
}
STRESS = {
    "himbo": ("ArmsBiceps", "arms", 0.5),
    "cbbe": ("Thighs", "legs", 0.60),
    "3ba": ("Thighs", "legs", 0.50),
}
REFERENCE = {"himbo": "ArmsDelts", "cbbe": "MuscleArms", "3ba": "MuscleArms"}
BODY = {"himbo": "HIMBO - Body HP", "cbbe": "CBBE", "3ba": "3BA"}


def cases(family):
    stock = profile(family)
    experimental = with_controls(stock, *EXTRA[family])
    output, region, trial = STRESS[family]

    def limit(bound, branch, value):
        stress = deepcopy(stock)
        next(o for o in stress["outputs"] if o["name"] == output)[bound] = value
        rows = stress["matrices"]["athletic"]["rows"]
        next(r for r in rows if r["output"] == output)[branch][region] = value
        return stress

    return {"released": stock, "extra": experimental,
            "stress": limit("maximum", "above", trial),
            "negative": limit("minimum", "below", -1.0)}


def cap_test(editor: Path):
    """Isolate gain vs bound on a known release control. No TRI data required."""
    base = profile("himbo")
    sample = [(v, 0, 0, 0, 0, 0, 0) for v in (-1, -0.5, 0, 0.5, 1)]
    # The baseline has both endpoint gains equal to their respective caps.
    def scale(variant):
        return [v["ArmsBiceps"] for v in project(editor, variant, sample)]
    cap_only = deepcopy(base)
    output = next(o for o in cap_only["outputs"] if o["name"] == "ArmsBiceps")
    output.update(minimum=-0.75, maximum=0.5)
    narrowed = deepcopy(base)
    next(o for o in narrowed["outputs"] if o["name"] == "ArmsBiceps").update(
        minimum=-0.4, maximum=0.15)
    before = scale(base)
    after = scale(cap_only)
    smaller = scale(narrowed)
    if before != after or not (smaller[0] > before[0] and smaller[-1] < before[-1]):
        raise ValueError("Unexpected gain vs limit behaviour")
    return {"values": [s[0] for s in sample], "released": before,
            "widerCaps": after, "narrowCaps": smaller}


def sample_points():
    """Signed input cells. Extra leg landmarks separate thigh and garment effects."""
    import numpy as np

    axes = [(-1, -0.5, 0, 0.5, 1) if key == "legs" else (-1, 0, 1)
            for key in (*REGIONS, "reserve")]
    grid = list(itertools.product(*axes))
    indices = np.arange(len(grid)).reshape(*map(len, axes))
    cells = np.lib.stride_tricks.sliding_window_view(indices, (2,) * len(axes))
    rng = random.Random(30174)
    # Exact binary fractions, to exercise intermediate responses and clipping.
    interior = [tuple(rng.randint(-255, 255) / 256 for _ in range(len(REGIONS) + 1))
                for _ in range(256)]
    return grid + interior, cells.reshape(-1, 2 ** len(axes))
