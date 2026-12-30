"""Check a restored SE journey against the default EYS walking rule."""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

from fast_travel import scenario
from select_frames import inspect_trial, read, require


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


def check(folder):
    identity, plan, checks = inspect_trial(folder)
    case = "menu" if plan == scenario("menu") else "journey"
    require(plan == scenario(case), "Unexpected fast travel scenario")
    run = Path(read(folder / "managed.json")["run"])
    result = read(run / "result.json")
    exit_info = result["gameTermination"]
    require(exit_info["kind"] == "normal_close" and exit_info["exitCode"] == 0, "Abnormal game exit")
    startup = result["profileStartup"]
    require(not startup["changedOrderFiles"] and startup["coldModlistSha256"] == startup["postBootModlistSha256"],
            "Profile changed during startup")
    pins = read(folder / "config.json")["vfs_pins"]
    with (run / "steps.jsonl").open(encoding="utf-8-sig") as stream:
        verifications = [row for row in map(json.loads, stream) if row["kind"] == "skse-predispatch-vfs-verified"]
    require(len(verifications) == 1 and verifications[0]["runId"] == identity, "Missing pre-launch VFS check")
    vfs = verifications[0]["observation"]
    require(vfs["complete"] and len(vfs["files"]) == len(pins) > 0, "Incomplete VFS inventory")

    def providers(rows):
        return {(r["path"].casefold(), Path(r["real"]).resolve(), r["sha256"]) for r in rows}

    require(providers(pins) == providers(vfs["files"]), "Unexpected file provider")
    summary = dict(run=identity, case=case, files=len(pins), steps=len(checks))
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
