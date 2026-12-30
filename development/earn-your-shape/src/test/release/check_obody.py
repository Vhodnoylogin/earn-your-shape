"""Read a closed Skyrim Autotest run. Never use a screenshot as the morph oracle."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path
import struct
import sys

# The bundled MorphBench interpreter uses an isolated python312._pth.
if __name__ == "__main__":
    sys.path.insert(0, str(Path(__file__).resolve().parent))
from obody import CONTROL_POINTS, GARMENTS, ITEMS, MINER, PRESETS, Trial, polling
from select_frames import camera, inspect_trial, read, require, sha

PHASES = ("beforeB", "beforeA", "afterA", "afterB", "loadedB", "returnA")


def values(returned, prefix, count):
    parts = returned.split("|")
    numbers = tuple(float(x) for x in parts[1:])
    require(parts[0] == prefix and len(numbers) == count and all(map(math.isfinite, numbers)),
            "Bad probe " + prefix)
    return numbers


def photos(trial, run, checks):
    frames = {}
    pose = {}
    marks = [i for i, check in enumerate(checks) if check["name"].startswith("Wait for LP-photo-")]
    if not marks:
        return {}
    lines = (trial / "frames.jsonl").read_bytes().splitlines()
    require(len(lines) == len(marks), "Incomplete image set")
    for i, line in zip(marks, lines, strict=True):
        frame = json.loads(line)
        name = frame["name"]
        require(frame["run"] == run and i == frame["index"] and
                checks[i]["name"] == "Wait for LP-photo-" + trial.name + "-" + name,
                "Unexpected frame marker")
        view = name.split("-")[-1]
        before = camera(checks[i - 1], "Before " + name)
        after = camera(checks[i + 1], "After " + name)
        require(before == after == pose.setdefault(view, before), "Camera mismatch " + name)
        data = (trial / "shots" / (name + ".png")).read_bytes()
        require(data[:8] == b"\x89PNG\r\n\x1a\n" and sha(data) == frame["sha256"], "Wrong image")
        width, height = struct.unpack(">II", data[16:24])
        require(width * 5 == height * 4 and width >= 960, "Unexpected resolution")
        frames[name] = frame["sha256"]
    expected = {f"{phase}-{key}-full" for phase in PHASES[:4] for key in ITEMS}
    if any(m["name"] == "Provide vanilla control" for m in checks):
        expected.update(f"{phase}-miner-full" for phase in PHASES[:4])
    require(frames.keys() == expected and len(set(frames.values())) == len(marks),
            "Missing or repeated frame")
    return frames


def vertices(observations, run, label, shape, spec):
    inventory = observations["Inventory " + label]["result"]["geometry"]
    matches = [m for m in inventory["matches"] if m["name"] == shape]
    require(len(matches) == 1 and matches[0]["vertexCount"] == spec["count"] and
            not matches[0]["appCulled"], "Unexpected mesh " + label)
    sample = observations["Vertices " + label]
    geo = sample["result"]["geometry"]
    require(sample["evidence"]["runId"] == run and geo["matches"] == matches and
            geo["status"] == geo["vertexStatus"] == "available" and
            geo["topologyStatus"] == "available" and geo["window"]["consistent"] and
            geo["window"]["frameBefore"] == geo["window"]["frameAfter"] and
            not sample["result"]["truncated"],
            "Unavailable geometry " + label)
    require([v["index"] for v in geo["vertices"]] == spec["indices"], "Wrong indices " + label)
    points = [v["cpuPosition"] for v in geo["vertices"]]
    require(all(len(p) == 3 and all(map(math.isfinite, p)) for p in points), "Invalid points " + label)
    return points


def check_character(family, calls, observations):
    female = family != "HIMBO"
    require(all(calls[k] == int(female) for k in ("Initial player sex", "Verify player sex", "Final sex")),
            "Unexpected player sex")
    require(calls["Skin tone count"] == calls["Final skin tone count"] > 0, "Missing or changed tint")
    for phase in PHASES:
        inventory = observations["Inventory " + phase + "-base"]["result"]["geometry"]
        names = {m["name"] for m in inventory["matches"] if not m["appCulled"]}
        head = "FemaleHead" if female else "MaleHead"
        require(any(n.startswith(head) for n in names), "Wrong head at " + phase)
        if female:
            require(not any(n.startswith(("MaleHead", "HumanBeard", "HairMale")) for n in names)
                    and {"Bra", "Panty"} <= names, "Unexpected female model at " + phase)
        else:
            require("HIMBO - Boxers" in names, "Expected HIMBO NeverNude at " + phase)


def analyze(trial: Path, host: Path, scratch: Path, family: str):
    from obody_meshes import compare, select

    run, scenario, checks = inspect_trial(trial)
    receipt = read(trial / "managed.json")
    result = read(Path(receipt["run"]) / "result.json")
    require(result["gameTermination"]["exitCode"] == 0 and result["gracefulGameExit"]["status"] == "observed-gone",
            "No clean game exit")
    observations = {x["name"]: x["observation"] for x in checks}
    calls = {name: row["returned"] for name, row in observations.items() if "returned" in row}
    swims = [s for s in scenario["steps"] if s["name"].startswith("Swim ")]
    require([s["name"] for s in swims] == [f"Swim {i}" for i in range(1, 16)] and
            all(s["args"]["script"] == "LivingPhysique" and s["args"]["function"] == "SubmitActivity" and
                s["args"]["args"] == ["swim", 600.] and calls[s["name"]] is True for s in swims),
            "Expected 15 accepted swim submissions")
    check_character(family, calls, observations)
    pins = read(trial / "config.json")["vfs_pins"]
    expected_profile, channels = profile(pins, family)
    weight = calls["Actor weight"]
    require(0 <= weight == calls["Final weight"] <= 100, "Invalid or changed weight")
    regions, outputs, keyed = {}, {}, {}
    for phase in PHASES:
        label = phase + "-base"
        if phase not in ("beforeA", "beforeB"):
            prefix = "Output " + label + " "
            outputs[phase] = {name[len(prefix):]: v for name, v in calls.items() if name.startswith(prefix)}
            require(set(outputs[phase]) == channels and any(abs(x) > .01 for x in outputs[phase].values()),
                    "Missing LP outputs")
        for key in ITEMS if phase != "loadedB" else ("base",):
            name = phase + "-" + key
            require(calls["Outfit " + name] == int(ITEMS[key] or "0", 16), "Wrong item " + name)
            require(calls["Preset " + name] == PRESETS[family][int(phase.endswith("B"))], "Wrong preset")
            regions[name] = values(calls["Regions " + name], "LP", 6)
            prefix = "Keys " + name + " "
            keyed[name] = {k[len(prefix):]: values(v, k[len(prefix):], 3)
                           for k, v in calls.items() if k.startswith(prefix)}
    docs, meshes = select(host, scratch, family, pins, channels)
    samples, topologies = {}, {}
    for label in regions:
        key = label.split("-")[1]
        name = GARMENTS[family][key]
        spec = docs[family][key]["shapes"][name]
        samples[label] = vertices(observations, run, label, name, spec)
        topo = observations["Vertices " + label]["result"]["geometry"]["topology"]["directFNV64"]
        require(topo and topo == topologies.setdefault(key, topo), "Topology changed for " + key)
    control = "Provide vanilla control" in observations
    if control:
        male = family == "HIMBO"
        shape = "MinerClothes" if male else "FemaleMinerClothes"
        probe = "ArmsFore" if male else "Arms"
        for phase in PHASES[:4]:
            label = phase + "-miner"
            require(calls["Outfit " + label] == int(MINER, 16) and
                    calls["Preset " + label] == PRESETS[family][int(phase.endswith("B"))],
                    "Wrong control outfit or preset")
            geo = observations["Vertices " + label]["result"]["geometry"]
            require(len(geo["matches"]) == 1, "Unexpected vanilla control")
            spec = {"count": geo["matches"][0]["vertexCount"], "indices": CONTROL_POINTS}
            samples[label] = vertices(observations, run, label, shape, spec)
            topo = geo["topology"]["directFNV64"]
            require(topo and topo == topologies.setdefault("miner", topo), "Vanilla topology changed")
            require(values(calls["Regions " + label], "LP", 6) == regions[phase + "-base"] and
                    values(calls["Arm " + label], probe, 3)[:2] == keyed[phase + "-base"][probe][:2],
                    "Actor state changed with vanilla armor")

    def shift(frm, to, key):
        a, b = [samples[p + "-" + key] for p in (frm, to)]
        return max(math.dist(i, j) for i, j in zip(a, b, strict=True))

    def effect(p, key):
        label = p + "-" + key
        shape = GARMENTS[family][key]
        spec = docs[family][key]["shapes"][shape]
        return compare(meshes[key], spec["indices"], samples["before" + label],
                       samples["after" + label], outputs["after" + p])
    measures = {key: dict(A=effect("A", key), B=effect("B", key),
                          preset=shift("afterA", "afterB", key),
                          restored=shift("afterA", "returnA", key)) for key in ITEMS}
    measures["base"]["reload"] = shift("afterB", "loadedB", "base")
    vanilla = None
    if control:
        vanilla = dict(training=shift("beforeA", "afterA", "miner"),
                       trainingB=shift("beforeB", "afterB", "miner"),
                       preset=shift("afterA", "afterB", "miner"),
                       presetBefore=shift("beforeA", "beforeB", "miner"))
    immediate = [calls["First LP read " + p] for p in ("trained B", "back to A")]
    return dict(run=run, family=family, profileSha256=expected_profile, weight=weight,
                phases=regions, keys=keyed, outputs=outputs, firstReads=immediate,
                meshes=measures, vanilla=vanilla, frames=photos(trial, run, checks))


def profile(pins, family):
    path = "skse/plugins/livingphysique/profiles/" + family.lower() + ".json"
    pin, = [p for p in pins if p["path"].replace("\\", "/").lower() == path]
    data = Path(pin["real"]).read_bytes()
    require(pin["sha256"].lower() == sha(data), "LP profile changed")
    parsed = json.loads(data)
    require(parsed["id"] == family.lower(), "Wrong profile")
    return sha(data), {output["name"] for output in parsed["outputs"]}


def verify(data):
    """Keep evidence of failures. The thresholds here describe these poses and meshes only."""
    reference = data["phases"]["afterA-base"]
    require(min(reference) > .75, "Workout did not train all six regions")
    for name, sample in data["phases"].items():
        expected = (0.,) * 6 if name.startswith("before") else reference
        require(max(abs(a-b) for a, b in zip(sample, expected, strict=True)) <= 1e-6,
                "Training state changed at " + name)
    base = data["outputs"]["afterA"]
    probe = "ArmsFore" if data["family"] == "HIMBO" else "Arms"
    require(all(abs(x - base[probe]) < 1e-6 for x in data["firstReads"]), "Lost LP key on preset switch")
    for stage, row in data["outputs"].items():
        require(max(abs(v - base[k]) for k, v in row.items()) <= 1e-6, "Lost LP outputs " + stage)
    for name, channels in data["keys"].items():
        phase, item = name.split("-")
        same_preset = data["keys"][f"before{phase[-1]}-{item}"]
        require(len(channels) == 4 and channels.keys() == same_preset.keys(), "Missing contributions")
        for key, (training, preset, refit) in channels.items():
            expected = 0. if name.startswith("before") else base[key]
            require(abs(training - expected) <= 1e-6, "LP key changed on " + name)
            require(abs(preset - same_preset[key][1]) <= 1e-6 and abs(refit - same_preset[key][2]) <= 1e-6,
                    "OBody or OClothe key changed at fixed preset and outfit on " + name)
    if data.get("vanilla") is not None:
        require(max(data["vanilla"].values()) < .001, "Unexpected movement on vanilla control")
    for key, mesh in data["meshes"].items():
        require(any(abs(v[1] - data["keys"]["afterB-" + key][k][1]) > .001
                    for k, v in data["keys"]["afterA-" + key].items()), "No preset key difference")
        require(mesh["preset"] > .001, "No visible preset displacement on " + key)
        require(max(mesh["restored"], mesh.get("reload", 0.)) < .001, "Not reversible on " + key)
        for tag in ("A", "B"):
            measurement = mesh[tag]
            require(measurement["changed"] > 0, "No workout displacement on " + key)
            require(measurement["maxError"] < .001, "Wrong workout displacement on " + key + " " + tag)


def prepare(trial, host, scratch, family, smoke=False, pictures=True, control=False):
    """Only write to a new trial, using the local private config with all VFS winners pinned."""
    from obody_meshes import select

    config_path = trial / "config.json"
    config = read(config_path)
    require(config["game_edition"] == "se" and not (trial / "scenario.json").exists() and
            not (trial / "managed.json").exists(), "Expected a new Skyrim SE trial")
    pins = config["vfs_pins"]
    _, channels = profile(pins, family)
    selection, _ = select(host, scratch, family, pins, channels)
    script = Trial(trial.name, family, selection, smoke, channels=() if smoke else sorted(channels),
                   control=control)
    scenario = script.plan(views=("full",) if pictures else ())
    config.update(allow_owned_save_load=True, subject_reads=polling(), se_new_game_ui=not smoke)
    config_path.write_text(json.dumps(config, indent=2), encoding="utf-8")
    with (trial / "scenario.json").open("x", encoding="utf-8") as output:
        json.dump(scenario, output, indent=2)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("smoke", "prepare", "check"))
    parser.add_argument("family", choices=sorted(PRESETS))
    parser.add_argument("trial", type=Path)
    parser.add_argument("--host", required=True, type=Path, help="MorphBench root")
    parser.add_argument("--scratch", required=True, type=Path, help="Existing private work folder")
    parser.add_argument("--numbers-only", action="store_true", help="Prepare a scenario without WGC markers")
    parser.add_argument("--vanilla-control", action="store_true", help="Also test untouched Skyrim miner clothes")
    args = parser.parse_args()
    parameters = (args.trial.resolve(), args.host.resolve(), args.scratch.resolve(), args.family)
    if args.action != "check":
        prepare(*parameters, smoke=args.action == "smoke", pictures=not args.numbers_only,
                control=args.vanilla_control)
    else:
        summary = analyze(*parameters)
        verify(summary)
        print(json.dumps(summary, ensure_ascii=False, indent=2, allow_nan=False))
