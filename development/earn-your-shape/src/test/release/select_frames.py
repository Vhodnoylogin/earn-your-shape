"""Export only the selected PNGs and public measurements of a closed SE trial."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct

from capture import read

CAMERA = ("camX", "camY", "camZ", "camPitch", "camYaw", "worldFov")
METRICS = {
    "series": {"neutral": "Neutral key", "trained": "Trained key", "rested": "Detrained key"},
    "food": {"balanced": "Initial belly", "surplus": "Surplus belly"},
}


def require(value, reason):
    if not value:
        raise ValueError(reason)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def inspect_trial(folder, *, expected_cell="QASmoke"):
    receipt = read(folder / "managed.json")
    run = Path(receipt["run"]).resolve(strict=True)
    config = read(folder / "config.json")
    require(run.parent == Path(config["runtime"]).resolve(strict=True) / "runs", "Wrong runtime")
    result = read(run / "result.json")
    require(receipt["result"] == result["result"] == "passed" and receipt["restored"] and
            receipt["launchNoticeClosed"] and result["restored"] and result["restoreErrors"] == [] and
            read(run / "state.json")["done"], "Incomplete test or restoration")
    before = run / "original-saves-before.json"
    after = read(run / "original-saves-final.json")
    require(after["before"]["sha256"] == sha(before.read_bytes()) and after["difference"]["identical"] and
            after["status"] == "unchanged" and after["snapshot"] == read(before)["snapshot"], "Save drift")
    scenario = read(folder / "scenario.json")
    require(scenario["requireSaveCustody"] and scenario["cell"] == expected_cell, "Unexpected world")
    all_checks = result["checks"]
    require(all(c["result"] in ("passed", "observed") for c in all_checks), "Failed check")
    # The runner can prepend startup checks, separate from the scenario markers.
    checks = all_checks[-len(scenario["steps"]):]
    require([s["name"] for s in scenario["steps"]] == [s["name"] for s in checks], "Step order changed")
    return run.name, scenario, checks


def camera(check, name):
    row = check["observation"]
    require(check["name"] == name and row["freeCam"] and row["freeCamOwned"] and
            row["showMenus"] is False, "Wrong HUD or camera at " + name)
    pose = [row[k] for k in CAMERA]
    require(all(math.isfinite(v) for v in pose), "Invalid coordinates")
    return pose


def collect(folder, kind, views):
    require(views and len(set(views)) == len(views) and all(re.fullmatch("[a-z]+", v) for v in views),
            "Expected distinct view names")
    run, scenario, checks = inspect_trial(folder)
    readings = {q["name"]: q["observation"]["returned"] for q in checks
                if "returned" in (q.get("observation") or {})}
    weight = readings["Initial weight"]
    require(readings["Final weight"] == weight, "Body weight drift")
    require(readings["Initial skin tone"] and readings["Final skin tone"] == readings["Initial skin tone"],
            "Missing or changed skin tone")
    frames = [json.loads(row) for row in (folder / "frames.jsonl").read_bytes().splitlines()]
    lookup = {item["name"]: item for item in frames}
    require(len(lookup) == len(frames), "Duplicate capture")
    images, poses = {}, {}
    metrics = {stage: readings[label] for stage, label in METRICS[kind].items()}
    for view in views:
        for stage in metrics:
            name = stage + "-" + view
            item = lookup[name]
            i = item["index"]
            require(item["run"] == run and 0 < i < len(checks) - 1 and
                    checks[i]["name"] == "Wait for LP-photo-" + folder.name + "-" + name,
                    "Wrong capture marker " + name)
            pose = camera(checks[i - 1], "Before " + name)
            require(camera(checks[i + 1], "After " + name) == pose == poses.setdefault(view, pose),
                    "Camera changed for " + name)
            data = (folder / "shots" / (name + ".png")).read_bytes()
            require(data[:8] == b"\x89PNG\r\n\x1a\n" and sha(data) == item["sha256"], "Changed image " + name)
            width, height = struct.unpack(">II", data[16:24])
            require(width * 5 == height * 4 and width >= 960, "Unexpected portrait size")
            images[name] = data
    digests = {name: sha(data) for name, data in images.items()}
    require(len(set(digests.values())) == len(images), "Repeated frame")
    fixture = scenario["fixture"]
    seed = sha((fixture["essSha256"] + fixture["skseSha256"]).encode("ascii"))
    return dict(weight=weight, seed=seed, poses=poses, metrics=metrics, images=digests), images


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trial", type=Path)
    parser.add_argument("kind", choices=METRICS)
    parser.add_argument("destination", type=Path)
    parser.add_argument("views", nargs="+")
    args = parser.parse_args()
    data, images = collect(args.trial.resolve(strict=True), args.kind, args.views)
    dest = args.destination
    dest.mkdir(parents=True, exist_ok=False)
    for name, content in images.items():
        with (dest / (name + ".png")).open("xb") as stream:
            stream.write(content)
    with (dest / "measurements.json").open("x", encoding="ascii") as stream:
        json.dump(data, stream, indent=2, allow_nan=False)
    print(len(images), "original frames", data["metrics"])


if __name__ == "__main__":
    main()
