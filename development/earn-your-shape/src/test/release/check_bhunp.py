"""Prepare or check an isolated BHUNP SE trial against the pinned local body."""
from __future__ import annotations

import argparse
from contextlib import contextmanager
import subprocess
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from bhunp import scenario
from check_obody import vertices
from select_frames import inspect_trial, read, require, sha

BODY = "meshes/actors/character/character assets/"
ROOT = "skse/plugins/livingphysique/"
SHAPE = "BaseShape"


@contextmanager
def kernel(command):
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          text=True, encoding="utf-8") as process:
        def send(request):
            process.stdin.write(json.dumps(request, separators=(",", ":"), allow_nan=False) + "\n")
            process.stdin.flush()
            reply = json.loads(process.stdout.readline())
            if reply["ok"] is not True:
                raise ValueError(reply["error"])
            return reply

        try:
            yield send
        finally:
            process.stdin.close()
            if process.wait(timeout=30):
                raise ValueError("LP kernel failed")


def inputs(trial, host):
    from meshes import Reader

    pins = {p["path"].replace("\\", "/").lower(): p for p in read(trial / "config.json")["vfs_pins"]}

    def pinned(key):
        item = pins[key]
        path = Path(item["real"]).resolve(strict=True)
        require(sha(path.read_bytes()) == item["sha256"], "Input changed: " + key)
        return path

    pinned("skse/plugins/livingphysique.dll")
    config = dict(settings=read(pinned(ROOT + "settings.json")),
                  profiles=[read(pinned(key)) for key in sorted(pins) if key.startswith(ROOT + "profiles/")])
    require(config["settings"]["femaleProfile"] == "bhunp", "Expected the BHUNP profile in the separate EYS configuration")
    profile, = [p for p in config["profiles"] if p["id"] == "bhunp"]
    names = {o["name"] for o in profile["outputs"]}
    exclusive = names - {row["output"] for row in profile["matrices"]["athletic"]["rows"]}
    require(len(names) == 24 and len(exclusive) == 7, "Expected the standard 24-channel BHUNP profile")
    tri = pinned(BODY + "femalebody.tri")
    for suffix in ("_0.nif", "_1.nif"):
        name = "femalebody" + suffix
        require(pinned(BODY + name) == tri.with_name(name), "BodySlide inputs must share the same folder")
    reader = Reader(host, trial)
    shape = reader.read({"nif": "femalebody_1.nif"}, tri.parent, names, "BHUNP").shapes[SHAPE]
    reader.verify_sources()
    require(set(shape.deltas) == names and len(shape.high) == 19035, "Unexpected BHUNP mesh")
    return config, shape, exclusive


def predict(command, config, shape):
    import numpy as np

    request = dict(schema=1, profile="bhunp", config=config, day=0)
    with kernel([str(command.resolve(strict=True))]) as native:
        initial = native(dict(request, op="initial"))
        trained = native(dict(request, op="activity", state=initial["state"], activity="swim", units=600))
    values = {k: trained["morphs"].get(k, 0.) for k in shape.deltas}
    probes = set(range(23, len(shape.high), 833))
    for name, delta in shape.deltas.items():
        if abs(values[name]) > 1e-5:
            probes.update(np.argsort(np.linalg.norm(delta, axis=1))[-4:])
    probes.update(np.argsort(np.linalg.norm(displacement(shape, values), axis=1))[-30:])
    require(80 < len(probes) <= 128, "Unexpected sample size")
    return sorted(map(int, probes)), values


def displacement(shape, values):
    return sum(values[k] * delta.astype("float64") for k, delta in shape.deltas.items())


def verify(trial, expected, shape, spec, exclusive, diet):
    import numpy as np

    run, document, checks = inspect_trial(trial)
    require(document == expected, "Scenario differs from the selected trial or current inputs")
    report = read(Path(read(trial / "managed.json")["run"]) / "result.json")
    require(report["gameTermination"]["kind"] == "normal_close" and report["gameTermination"]["exitCode"] == 0
            and report["gracefulGameExit"]["status"] == "observed-gone", "Unexpected game exit")
    obs = {x["name"]: x["observation"] for x in checks}
    calls = {k: v["returned"] for k, v in obs.items() if "returned" in v}
    stages = ("neutral", "fed", "low", "cleared") if diet else ("baseline", "trained", "cleared", "resumed")
    topology = {obs["Vertices " + k]["result"]["geometry"]["topology"]["directFNV64"] for k in stages}
    require(len(topology) == 1, "Topology changed")
    for stage in stages:
        visible = {m["name"] for m in obs["Inventory " + stage]["result"]["geometry"]["matches"]
                   if not m["appCulled"]}
        require({"bra", "panty", SHAPE} <= visible, "Expected the covered BHUNP body")
    points = {k: np.array(vertices(obs, run, k, SHAPE, spec)) for k in stages}
    initial = points[stages[0]]
    require(np.max(np.abs(points["cleared"] - initial)) < 2e-5, "Scope change did not clear the body")
    if diet:
        before, given, eaten = (calls["Apple count " + key] for key in ("before", "supplied", "eaten"))
        require(before + 6 == given == eaten + 6, "Missing food consumption")
        require(calls["Nutrition fed"] > .13 and calls["Nutrition low"] <= -.99, "Expected both reserve signs")
        require(all(abs(calls["low " + k]) > .0001 for k in exclusive), "Missing nutrition channel")
    else:
        require(np.max(np.abs(points["resumed"] - points["trained"])) < 2e-5, "Training was not restored")
    print(run, len(checks), "checks")
    for stage in (("fed", "low") if diet else ("trained",)):
        values = {key: calls[stage + " " + key] for key in shape.deltas}
        predicted = displacement(shape, values)[spec["indices"]]
        actual = points[stage] - initial
        error = np.linalg.norm(actual - predicted, axis=1).max()
        motion = np.linalg.norm(actual, axis=1)
        require(motion.max() > .01 and error < .002, "TRI mismatch: " + stage)
        print(stage, "reserve", calls.get("Nutrition " + stage), "active", sum(v != 0 for v in values.values()),
              "moved", int((motion > .001).sum()), "of", len(motion), "peak", motion.max(), "max error", error)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "check"))
    parser.add_argument("case", choices=("workout", "diet"))
    parser.add_argument("trial", type=Path)
    parser.add_argument("--host", type=Path, required=True)
    parser.add_argument("--native", type=Path, help="Matching native workbench, required for workout")
    parser.add_argument("--settle-mode", action="store_true",
                        help="Allow the 0.3.1 NPC eligibility refresh before the first meal")
    args = parser.parse_args()
    sys.path.insert(0, str(args.host / "launcher/vendor"))
    trial = args.trial
    diet = args.case == "diet"
    config, shape, exclusive = inputs(trial, args.host)
    if diet:
        indices, values = list(range(21, len(shape.high), 153)), shape.deltas.keys()
    else:
        if not args.native:
            parser.error("workout needs --native")
        indices, values = predict(args.native, config, shape)
    doc = scenario(indices, values, diet=diet, settle_mode=args.settle_mode)
    if args.action == "prepare":
        require(not (trial / "managed.json").exists(), "Use a fresh trial")
        with (trial / "scenario.json").open("x", encoding="utf-8") as stream:
            json.dump(doc, stream, indent=2)
    else:
        verify(trial, doc, shape, dict(indices=indices, count=len(shape.high)), exclusive, diet)


if __name__ == "__main__":
    main()
