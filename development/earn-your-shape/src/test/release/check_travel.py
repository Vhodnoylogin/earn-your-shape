"""Check restored SE or VR travel scenarios against the default EYS walking rule."""
from __future__ import annotations

import argparse
import json
import math
import re
from pathlib import Path

from fast_travel import RATES, scenario
from select_frames import inspect_trial, read, require, sha
import vr_gameplay


def trip_hours(log, values, timestamps, *, sweep):
    """Check order, rider, setting and duration against the observed calendar."""
    events = re.findall(r"Fast travel admitted: hours=([0-9.]+) walking=(true|false) inactivity=(\d+)%", log)
    expected = [25, 25] + ([100, 100, *RATES] if sweep else [])
    require(len(events) == log.count("Fast travel admitted:") == len(expected), "Missing or extra journey")
    for index, (hours, walk, rate) in enumerate(events):
        require((walk == "true") == (index == 0) and int(rate) == expected[index], "Wrong journey policy")
        require(1. < float(hours) < 36., "Unexpected trip length")

    def compare(index, start, end):
        # The two external reads enclose the trip plus normal unpaused ticks.
        # Bound those by the test profile's timescale (20) and one polling tick.
        first, last = values[start], values[end]
        seconds = timestamps[last] - timestamps[first]
        extra = 24 * (last - first) - float(events[index][0])
        require(seconds > 0 and -.0001 <= extra <= (seconds + 1) * 20 / 3600,
                "Trip outside observed clock interval: " + start)

    compare(0, "Before walk calendar", "After walk calendar")
    compare(1, "Before ride calendar", "After ride calendar")
    if sweep:
        for index, rate in enumerate(RATES, start=4):
            compare(index, f"Ride {rate}% before day", f"Ride {rate}% after day")
    return [float(e[0]) for e in events]


def measure(values, hours):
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
    walk, ride = hours[:2]
    require(1 < walk < 36 and 1 < ride < 36, "Unexpected trip duration")
    # Use the exact event duration. Papyrus returns single-precision values.
    for index, weight in enumerate((.5, .1)):
        expected = -math.expm1(-.12 * weight * .001 * 10 * walk)
        require(abs(samples[1][index] - expected) <= 1e-8, "Missing or duplicate " + regions[index] + " load")
    require(samples[1][2] == 0., "Walking trained arms")
    require(samples[1] == samples[2] == samples[3], "Mount or ride changed condition")
    return dict(walkHours=walk, rideHours=ride, condition=dict(zip(regions, samples[1])))


def measure_rates(values):
    """Use the in-game calendar. Allow up to about 20 real seconds of normal ticks per leg."""
    results = {}
    for rate in RATES:
        tag = f"Ride {rate}%"
        before, after = ([values[f"{tag} {point} {key}"] for key in ("day", "condition", "reserve")]
                         for point in ("before", "after"))
        require(all(type(v) in (float, int) and math.isfinite(v) for v in before + after),
                "Invalid travel sample")
        duration = after[0] - before[0]
        require(.45 < duration < .55 and -.15 < after[2] < before[2] <= 0., "Wrong trip or hunger state")
        require(-1. < after[1] <= before[1] < 0., "Unexpected arm training or grace period")
        decay_days = math.log((1. + before[1]) / (1. + after[1])) / .035
        hunger_days = (before[2] - after[2]) * 14.
        require(abs(decay_days - duration * rate / 100) <= .005, "Wrong inactivity clock on " + tag)
        require(abs(hunger_days - duration) <= .005, "Wrong hunger clock on " + tag)
        results[rate] = dict(hours=24 * duration, inactiveHours=24 * decay_days, hungerHours=24 * hunger_days)
    return results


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
    startup = result.get("profileStartup")
    if "profileOrderInputs" not in result:
        require(startup and not startup["changedOrderFiles"] and
                startup["coldModlistSha256"] == startup["postBootModlistSha256"], "Unverified startup order")
        return

    # Autotest 0.7 records the source hashes and retains the managed copy.
    order = result["profileOrderInputs"]
    source = Path(order["sourceProfile"])

    def rows(blob):
        return [line for line in blob.decode("utf-8-sig").splitlines() if line and not line.startswith("#")]

    for name in ("plugins.txt", "loadorder.txt", "modlist.txt"):
        before = (source / name).read_bytes()
        after = (run / "test-profile" / name).read_bytes()
        require(sha(before) == order["files"][name], "Source profile changed: " + name)
        if name != "modlist.txt":
            # The game can rewrite the plugins.txt comment header on exit.
            require(rows(before) == rows(after), "Plugin order changed: " + name)
            continue

        # Accept only additions of disabled folders, keeping every original row in place.
        original, copied = rows(before), rows(after)
        known = set(original)
        extra = [line for line in copied if line not in known]
        require(original and [line for line in copied if line in known] == original and
                all(line.startswith("-") for line in extra), "Unexpected mod list change")
        if startup is not None:
            require(not startup["changedOrderFiles"] and startup["coldModlistSha256"] == sha(before)
                    and startup["postBootModlistSha256"] == sha(after), "Different mod order at boot")
            require([line[1:] for line in extra] == startup.get("registeredDisabledMods", []),
                    "Unreported disabled mod registrations")


def check(folder):
    config = read(folder / "config.json")
    vr = config["game_edition"] == "vr"
    require(vr or config["game_edition"] == "se", "Unexpected edition")
    identity, plan, checks = inspect_trial(folder, expected_cell=vr_gameplay.CELL if vr else "QASmoke")
    if plan == (vr_gameplay.scenario("travel") if vr else scenario("menu")):
        case = "menu"
    elif not vr and plan == scenario("rates"):
        case = "rates"
    else:
        require(plan == (vr_gameplay.scenario(journey=True) if vr else scenario()), "Unexpected travel scenario")
        case = "journey"
    run = Path(read(folder / "managed.json")["run"])
    result = read(run / "result.json")
    exit_info = result["gameTermination"]
    require(exit_info["kind"] == "normal_close" and exit_info["exitCode"] == 0, "Abnormal game exit")
    verify_order(result, run)
    verifications, timestamps = [], {}
    with (run / "steps.jsonl").open(encoding="utf-8-sig") as stream:
        for row in map(json.loads, stream):
            if row["kind"] == "skse-predispatch-vfs-verified":
                verifications.append(row)
            elif (row["kind"] == "tool" and row.get("tool") == "papyrus" and
                  row["args"].get("function") == "GetCurrentGameTime"):
                timestamps[row["result"]["returned"]] = row["at"]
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
    log = (run / "evidence" / "LivingPhysique.log").read_text(encoding="utf-8-sig")
    hours = trip_hours(log, values, timestamps, sweep=case == "rates")
    if case == "rates":
        summary["rates"] = measure_rates(values)
    return dict(**summary, **measure(values, hours))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    print(json.dumps(check(parser.parse_args().folder), indent=2))
