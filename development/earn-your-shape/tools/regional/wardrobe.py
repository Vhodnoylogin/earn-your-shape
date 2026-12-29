"""Conservative contact screening in the unposed NIF coordinate system."""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import PurePosixPath

import numpy as np

from meshes import Piece, Shape
from profiles import EXTRA, controls


SKIN = {"himbo": {"HIMBO - Body HP", "HIMBO - Body", "HIMBO - First"},
        "cbbe": {"CBBE"}, "3ba": {"3BA"}}
WEIGHTS = (0, .5, 1)
RADIUS = 1.5  # in NIF space
MIN_AGREEMENT = .60


@dataclass(frozen=True)
class Contact:
    nearby: int
    moving: int
    aligned: int

    @property
    def passes(self) -> bool:
        return self.nearby > 0 and self.aligned >= MIN_AGREEMENT * self.nearby


def anchors(skin: Shape, control: str, weight: float):
    """Only the strong part of a slider defines the zone of interest."""
    if control not in skin.deltas:
        raise ValueError(f"No positional offsets on the body for {control}")
    delta = skin.deltas[control]
    length = np.linalg.norm(delta, axis=1)
    selected = length >= max(.01, .25 * float(length.max()))
    if not selected.any():
        raise ValueError(f"No usable body movement for {control}")
    return skin.points(weight)[selected], delta[selected]


def nearest(points, reference):
    """Find nearest active body vertices within the contact radius in bounded chunks."""
    keep = np.all((points >= reference.min(axis=0) - RADIUS) &
                  (points <= reference.max(axis=0) + RADIUS), axis=1)
    indices = np.flatnonzero(keep)
    chunk = max(1, 200_000 // len(reference))
    for i in range(0, len(indices), chunk):
        idx = indices[i:i + chunk]
        difference = points[idx, None, :] - reference
        distance2 = np.einsum("ijk,ijk->ij", difference, difference)
        linked = distance2.argmin(axis=1)
        close = distance2[np.arange(len(idx)), linked] <= RADIUS * RADIUS
        if close.any():
            yield idx[close], linked[close]


def contact(shape: Shape, control: str, weight: float, reference) -> Contact:
    """Compare nonzero motion and direction. A matching name alone is insufficient."""
    positions, body_delta = reference
    garment = shape.deltas.get(control)
    nearby = moving = aligned = 0
    for idx, linked in nearest(shape.points(weight), positions):
        nearby += len(idx)
        if garment is None:
            continue
        a, b = garment[idx], body_delta[linked]
        size = np.linalg.norm(a, axis=1)
        source = np.linalg.norm(b, axis=1)
        moving += int((size > 0).sum())
        compatible = ((size >= .10 * source) & (size <= 3 * source) &
                      (np.einsum("ij,ij->i", a, b) > .20 * size * source))
        aligned += int(compatible.sum())
    return Contact(nearby, moving, aligned)


def is_skin(name: str) -> bool:
    return any(name in names for names in SKIN.values()) or name.startswith("3BA_")


def main_shape(piece: Piece, family: str) -> Shape:
    candidates = [shape for name, shape in piece.shapes.items()
                  if name in SKIN[family] and name != "HIMBO - First"]
    if len(candidates) != 1:
        raise ValueError(f"{piece.label}: expected one {family} body shape")
    return candidates[0]


def check_family(piece: Piece, family: str):
    if any(piece.shapes.keys() & names for other, names in SKIN.items() if other != family):
        raise ValueError(f"{piece.label}: other body family in NIF")


def screen(family: str, body: Piece, outfits: list[Piece], first: Piece | None = None):
    """An outfit may be partial. Every close shape can veto a regional change."""
    if not outfits:
        raise ValueError("Select at least one garment")
    pieces = [body, *outfits] + ([first] if first else [])
    if len({piece.binding for piece in pieces}) != len(pieces):
        raise ValueError("Select one effective file for each BODYTRI path")
    for piece in pieces:
        check_family(piece, family)
    skin = main_shape(body, family)
    # Stock first-person CBBE/3BA models use the same shape name as the full
    # body. A reversed plan would anchor all clothing on a partial mesh.
    base = "malebody.tri" if family == "himbo" else "femalebody.tri"
    if PurePosixPath(body.binding).name.startswith("1stperson"):
        raise ValueError(f"{body.label}: select the full body as the reference")
    if first is not None:
        if not first.shapes.keys() & SKIN[family] or PurePosixPath(first.binding).name == base:
            raise ValueError(f"{first.label}: expected a matching first-person body")
    for outfit in outfits:
        if PurePosixPath(outfit.binding).name in {base, "1stperson" + base}:
            raise ValueError(f"{outfit.label}: a body cannot qualify as clothing")
    result = {}
    for control in controls(family):
        blockers = []
        witnessed = set()
        if control not in skin.deltas:
            result[control] = {"status": "no body morph", "outfitWeights": [], "blockers": []}
            continue
        if control in EXTRA[family] and not (first and any(
                control in shape.deltas for name, shape in first.shapes.items() if name in SKIN[family])):
            result[control] = {"status": "no first person morph", "outfitWeights": [], "blockers": []}
            continue
        for weight in WEIGHTS:
            ref = anchors(skin, control, weight)
            for piece in pieces:
                for shape in piece.shapes.values():
                    if shape is skin:
                        continue
                    hit = contact(shape, control, weight, ref)
                    if not hit.nearby:
                        continue
                    if not hit.passes:
                        reason = "absent" if not hit.moving else "weak or divergent"
                        blockers.append({"item": piece.label, "shape": shape.name, "weight": int(weight * 100),
                                         "reason": reason, "near": hit.nearby, "aligned": hit.aligned})
                    elif piece is not body and piece is not first and not is_skin(shape.name):
                        witnessed.add(int(weight * 100))
        status = "fallback" if blockers else "unobserved" if len(witnessed) < len(WEIGHTS) else "regional"
        result[control] = {"status": status, "outfitWeights": sorted(witnessed), "blockers": blockers}
    return result
