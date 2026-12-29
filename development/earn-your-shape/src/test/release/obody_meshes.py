"""Select local TRI probes and compare the live LP displacement with the authored offsets."""

from __future__ import annotations

from pathlib import Path
import sys

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[2] / "tools/regional"))
from meshes import Reader  # noqa: E402
from obody import GARMENTS  # noqa: E402

MALE = ("ArmsFore", "ArmsBiceps", "ArmsBicepsBack", "LegsThigh", "LegsCalfSize", "TorsoBackSize",
        "TorsoMass", "TorsoVLine", "Chubby", "LegsGlutes", "ArmsDeltsUpper", "PecsMass")
FEMALE = ("Arms", "ForearmSize", "MuscleArms", "MuscleLegs", "CalfSize", "MuscleBack_v2",
          "MuscleButt", "MuscleAbs", "Thighs", "Back", "BigTorso", "ChubbyWaist",
          "ChubbyArms", "Butt", "BackWing_v2")


def probes(shape, male):
    """Sample both sides of active regions, then spread the remaining points over the mesh."""
    count = min(len(shape.high), 48)
    seen = []
    for name in MALE if male else FEMALE:
        if name not in shape.deltas:
            continue
        size = np.linalg.norm(shape.deltas[name], axis=1)
        for side in [shape.high[:, 0] >= 0, shape.high[:, 0] < 0]:
            candidates = np.flatnonzero(side & (size > 1e-5))
            if candidates.size:
                index = int(candidates[size[candidates].argmax()])
                if index not in seen:
                    seen.append(index)
    seen.extend(int(i) for i in np.linspace(0, len(shape.high) - 1, count, dtype=int) if i not in seen)
    return seen[:count]


def select(host, scratch, family, pins, targets):
    """Resolve the exact VFS inputs, never copy a model into the test suite."""
    reader = Reader(host, scratch)
    male = family == "HIMBO"
    names = {
        "base": "actors/character/character assets/" + ("male" if male else "female") + "body",
        "smith": "clothes/blacksmith/" + ("m" if male else "f") + "/torso",
        "iron": "armor/iron/" + ("male" if male else "f") + "/cuirasslight",
    }
    sources = {p["path"].replace("\\", "/").lower(): p for p in pins if "real" in p}
    shapes, selected = {}, {}
    for key, path in names.items():
        nif = Path(sources["meshes/" + path + "_1.nif"]["real"])
        piece = reader.read({"nif": str(nif)}, scratch, targets, key)
        name = GARMENTS[family][key]
        shape = piece.shapes[name]
        selected[key] = shape
        shapes[key] = {"shapes": {name: {"count": len(shape.high), "indices": probes(shape, male)}}}
    reader.verify_sources()
    for file, digest in reader.inputs.items():
        rel = file.as_posix().lower().rsplit("/meshes/", 1)[1]
        pin = sources["meshes/" + rel]
        if Path(pin["real"]).resolve() != file or pin["sha256"].lower() != digest.lower():
            raise ValueError(f"Unexpected mesh or TRI for {rel}")
    return {family: shapes}, selected


def compare(shape, indices, before, after, contributions):
    """Check a same-preset training difference in CPU coordinates, before applying the pose."""
    observed = np.asarray(after, dtype=float) - np.asarray(before, dtype=float)
    expected = np.zeros((len(indices), 3))
    for channel, delta in shape.deltas.items():
        expected += contributions[channel] * delta[indices]
    if observed.shape != expected.shape or not np.isfinite(observed).all() or not np.isfinite(expected).all():
        raise ValueError("Bad sample")
    lengths = np.linalg.norm(observed, axis=1)
    residual = np.linalg.norm(observed - expected, axis=1)
    return dict(samples=len(indices), changed=int((lengths > .001).sum()),
                maximum=float(lengths.max()), rms=float(np.sqrt(np.mean(lengths**2))),
                maxError=float(residual.max()), rmsError=float(np.sqrt(np.mean(residual**2))))
