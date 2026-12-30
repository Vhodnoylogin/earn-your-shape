"""Check restored SE or VR travel scenarios against the default EYS walking rule."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

from fast_travel import scenario
from select_frames import inspect_trial, read, require, sha
import vr_gameplay


def measure(values):
    """One measured walking leg, followed by one measured mounted leg."""
    def number(label):
        value = values[label]
        require(type(value) in (float, int) and math.isfinite(value), "Invalid reading for " + label)
        return value

    labels = ("Before walk", "After walk", "Before ride", "After ride")
    regions = ("legs", "core", "arms")
    samples = []
    for label in labels:
        require(values[label + " mounted"] is label.endswith("ride"), "Wrong rider state at " + label)
        require(0 <= number(label + " distance") <= 1600, "Wrong location at " + label)
        samples.append(tuple(number(label + " " + region) for region in regions))
    require(samples[0] == (0., 0., 0.), "Teleport or earlier activity changed muscle condition")
    require(values["Horse has rider"] is True and values["Same horse has rider"] is True,
            "No continuous horse identity at the endpoints")
    times = [number(label + " calendar") for label in labels]
    require(times == sorted(times), "Clock ran backwards")
    walk, ride = (24 * (times[i + 1] - times[i]) for i in (0, 2))
    require(1 < walk < 36 and 1 < ride < 36, "Unexpected trip duration")
    # Default walk scale, weights and gain. The calendar reads straddle
    # ordinary game ticks in addition to the engine's reported trip hours.
    for index, weight in enumerate((.5, .1)):
        expected = -math.expm1(-.12 * weight * .001 * 10 * walk)
        require(abs(samples[1][index] - expected) <= .00003, "Missing or duplicate " + regions[index] + " load")
    require(samples[1][2] == 0., "Walking trained arms")
    require(samples[1] == samples[2] == samples[3], "Mount or ride changed condition")
    return dict(walkHours=walk, rideHours=ride, condition=dict(zip(regions, samples[1])))


def verify_providers(pins, vfs, *, vr):
    """Include absence pins and the two VR guards added by Autotest 0.7."""
    expected = {p["path"].casefold(): p for p in pins}
    require(len(expected) == len(pins) > 0, "Missing or duplicate VFS pins")
    if vr:
        for path in ("skse/plugins/opencompositeinput.dll", "root/openvr_api.dll"):
            expected.setdefault(path, {"absent": True})
            require(expected[path].get("absent") is True, "Unexpected VR override")
    actual = {r["path"].casefold(): r for r in vfs["files"]}
    require(vfs["complete"] and len(actual) == len(vfs["files"]) and actual.keys() == expected.keys(),
            "Incomplete or duplicate VFS inventory")
    for path, pin in expected.items():
        row = actual[path]
        if pin.get("absent"):
            require(row["status"] == "not-found" and not row["real"] and not row["sha256"],
                    "Unexpected provider for " + path)
        else:
            require(row["status"] == "verified" and row["sha256"] == pin["sha256"] and
                    Path(row["real"]).resolve() == Path(pin["real"]).resolve(), "Wrong provider for " + path)
    return len(actual)


def verify_order(result, run):
    """Run before removing the private source profile used by Autotest."""
    if "profileStartup" in result:
        startup = result["profileStartup"]
        require(not startup["changedOrderFiles"] and
                startup["coldModlistSha256"] == startup["postBootModlistSha256"],
                "Profile changed during startup")
        return

    # Autotest 0.7 records the source hashes and retains the managed copy.
    order = result["profileOrderInputs"]
    source = Path(order["sourceProfile"])
    for name in ("plugins.txt", "loadorder.txt", "modlist.txt"):
        before = (source / name).read_bytes()
        after = (run / "test-profile" / name).read_bytes()
        require(sha(before) == order["files"][name], "Source profile changed: " + name)
        if name == "modlist.txt":
            # MO2 can add disabled folders from other profiles on startup.
            def enabled(blob):
                return [line for line in blob.decode("utf-8-sig").splitlines()
                        if line and not line.startswith(("#", "-"))]

            require(enabled(before) and enabled(before) == enabled(after), "Active mod order changed")
        else:
            require(before == after, "Plugin order changed: " + name)


def check(folder):
    config = read(folder / "config.json")
    vr = config["game_edition"] == "vr"
    require(vr or config["game_edition"] == "se", "Unexpected edition")
    identity, plan, checks = inspect_trial(folder, expected_cell=vr_gameplay.CELL if vr else "QASmoke")
    if plan == (vr_gameplay.scenario("travel") if vr else scenario("menu")):
        case = "menu"
    else:
        require(plan == (vr_gameplay.scenario(journey=True) if vr else scenario()), "Unexpected travel scenario")
        case = "journey"
    run = Path(read(folder / "managed.json")["run"])
    result = read(run / "result.json")
    exit_info = result["gameTermination"]
    require(exit_info["kind"] == "normal_close" and exit_info["exitCode"] == 0, "Abnormal game exit")
    verify_order(result, run)
    with (run / "steps.jsonl").open(encoding="utf-8-sig") as stream:
        verifications = [row for row in map(json.loads, stream) if row["kind"] == "skse-predispatch-vfs-verified"]
    require(len(verifications) == 1 and verifications[0]["runId"] == identity, "Missing pre-launch VFS check")
    count = verify_providers(config["vfs_pins"], verifications[0]["observation"], vr=vr)
    summary = dict(run=identity, edition=config["game_edition"], case=case, files=count, steps=len(checks))
    if case == "menu":
        return summary
    cells = [c["observation"]["cell"]["editorId"] for c in checks if c["name"].endswith(" world")
             and c["name"] != "Disposable world"]
    require(cells == ["WhiterunExterior01", "RiftenCityNorthGateExterior",
                      "RiftenCityNorthGateExterior", "WhiterunExterior01"], "Wrong stable cells")
    values = {c["name"]: c["observation"]["returned"] for c in checks
              if "returned" in (c.get("observation") or {})}
    return dict(**summary, **measure(values))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    print(json.dumps(check(parser.parse_args().folder), indent=2))
