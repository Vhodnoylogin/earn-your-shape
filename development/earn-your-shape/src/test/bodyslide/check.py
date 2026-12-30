"""Compare actual BodySlide output at both weights, including post-zap TRI indices."""
from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import Path
import sys
import tempfile
from xml.etree import ElementTree as ET

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from probes import DETAILS, SIZES, TEMPLATES
from sculpt import channels


def require(condition, message):
    if not condition:
        raise ValueError(message)


def dense(morph, n):
    idx = morph.indices
    require(idx.size and idx.min() >= 0 and idx.max() < n and np.unique(idx).size == idx.size,
            f"Invalid output TRI indices in {morph.name}")
    result = np.zeros((n, 3))
    result[idx] = morph.offsets
    require(np.isfinite(result).all(), "Non-finite TRI")
    return result


def preset_values(root, male):
    file, name = ("HIMBO.xml", "HIMBO Five") if male else ("CBBE.xml", "CBBE Strong")
    preset = ET.parse(root / "SliderPresets" / file).find(f"Preset[@name='{name}']")
    require(preset is not None, f"Missing preset {name}")
    return {(item.get("name"), item.get("size")): float(item.get("value")) / 100
            for item in preset.findall("SetSlider")}


def check_family(family, root, bs, cfg):
    from morphbench.common.model import BodyModel
    from morphbench.morphs import MorphSet

    main = TEMPLATES[family].body
    male = family == "himbo"
    relative = Path("actors/character/character assets")
    stem = "malebody" if male else "femalebody"
    values = preset_values(bs, male)

    def files(label):
        folder = root / f"{label}-{family}" / "meshes" / relative
        return tuple(folder / (stem + ext) for ext in ("_0.nif", "_1.nif", ".tri"))

    def read(label, endpoint):
        path = files(label)[endpoint]
        model = BodyModel.from_nif(path, cfg)
        links = {Path(v.replace("\\", "/")).as_posix().lower() for v in model.body_tri_bindings}
        require(links == {(relative / (stem + ".tri")).as_posix()}, f"{path}: BODYTRI")
        require(not model.duplicate_shape_names and main in model.shapes, f"{path}: body")
        return model

    def read_tri(label):
        model = read(label, 1)
        morphs = MorphSet.from_file(files(label)[2], cfg, model=model)
        require(morphs.kind == "TRIP" and main in morphs.by_shape, "Missing body TRIP")
        return morphs.by_shape[main]

    old = read_tri("original-zero")
    new = read_tri("variant-zero")
    n = len(read("original-zero", 1).shapes[main].verts)
    require(new.keys() == old.keys() | DETAILS.keys() and not old.keys() & DETAILS.keys(),
            "A slider was lost, unrequested or already defined")
    changed = {}
    for key in old:
        delta = dense(new[key], n) - dense(old[key], n)
        if np.abs(delta).max() > .0005:
            changed[key] = delta
    require(set(changed) == set(channels(male)), f"Unexpected stock edits: {sorted(changed)}")
    details = {key: dense(new[key], n) for key in DETAILS}
    expected_tri = sha256(files("variant-zero")[2].read_bytes()).digest()
    for label in ("variant-preset", *DETAILS):
        require(sha256(files(label)[2].read_bytes()).digest() == expected_tri, f"{label}: TRI drift")
    counts, peak_error, moved_by_key = [], 0., {}
    for weight, (size, amount) in enumerate(SIZES.items()):
        baseline = read("original-zero", weight).shapes[main]
        require(files("original-zero")[weight].read_bytes() == files("variant-zero")[weight].read_bytes(),
                "Neutral base changed")

        def vertices(label):
            shape = read(label, weight).shapes[main]
            require(len(shape.verts) == n and np.array_equal(shape.tris, baseline.tris), f"{label}: topology")
            return shape.verts.astype(np.float64)

        observed = vertices("variant-preset") - vertices("original-preset")
        expected = sum(delta * values.get((key, size), 0.) for key, delta in changed.items())
        count = int((np.linalg.norm(observed, axis=1) > .001).sum())
        error = float(np.abs(observed - expected).max())
        require(count and error < .001, f"{family} {size}: preset mismatch {error}")
        counts.append(count)
        peak_error = max(peak_error, error)
        for key, delta in details.items():
            observed = vertices(key) - baseline.verts
            error = float(np.abs(observed - delta * (amount / 100)).max())
            moved = int((np.linalg.norm(observed, axis=1) > .001).sum())
            require(moved > 0 and error < .0002, f"{family} {key} {size}: mismatch {error}")
            moved_by_key.setdefault(key, []).append(moved)
            peak_error = max(peak_error, error)
    return dict(body=main, vertices=n, before=len(old), after=len(new), changed=sorted(changed),
                presetMoved=counts, individualMoved=moved_by_key, maxComponentError=peak_error)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--host", required=True, type=Path)
    p.add_argument("--body-slide", required=True, type=Path)
    p.add_argument("--results", required=True, type=Path)
    args = p.parse_args()
    sys.path.insert(0, str(args.host.resolve() / "app"))
    from morphbench.config import Config
    with tempfile.TemporaryDirectory(dir=args.results) as work:
        cfg = Config(Path(work) / "settings.json")
        for family in TEMPLATES:
            print(json.dumps(check_family(family, args.results, args.body_slide, cfg)), flush=True)


if __name__ == "__main__":
    main()
