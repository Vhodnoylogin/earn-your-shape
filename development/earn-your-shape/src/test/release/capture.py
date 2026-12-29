"""Observe marked photographs of an owned, queued Autotest run, without injecting into the game."""
from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import time

OWNER = "Earn Your Shape"


def read(path):
    return json.loads(path.read_bytes())


def sessions(runs):
    # A new managed runtime only gets a runs directory after queue admission.
    try:
        return set(runs.iterdir())
    except FileNotFoundError:
        return set()


def watch(process, trial, runs, before, scenario, configuration, camera, full_client=False):
    prefix = f"Wait for LP-photo-{trial.name}-"
    markers = {i: step["name"] for i, step in enumerate(scenario["steps"]) if step["name"].startswith(prefix)}
    seen = set()
    while process.poll() is None:
        time.sleep(.12)
        fresh = sessions(runs) - before
        if not fresh:
            continue
        if len(fresh) != 1:
            raise RuntimeError("Ambiguous sessions in the dedicated runtime")
        run = fresh.pop()
        try:
            state = read(run / "state.json")
        except (OSError, ValueError):
            continue
        if state.get("done") or state.get("restoringFiles"):
            break
        step = state.get("activeScenarioStep") or {}
        index = step.get("index")
        if index not in markers or index in seen or markers[index] != step.get("name"):
            continue
        if (state["scenario"]["name"] != scenario["name"] or state["id"] != run.name or
                state["configuration"]["mo2"] != configuration["mo2"] or
                (state.get("launchNotice") or {}).get("requester") != OWNER or
                state["scenario"]["steps"][index]["name"] != markers[index]):
            raise RuntimeError("Window is not owned by the expected managed trial")
        label = markers[index][len(prefix):]
        game = state["game"]
        expected_game = Path(configuration["game"]) / "SkyrimSE.exe"
        if Path(game["path"]).resolve() != expected_game.resolve() or not label.replace("-", "").isalnum():
            raise RuntimeError("Unexpected game or output name")
        seen.add(index)
        path = trial / "shots" / (label + ".png")
        command = [str(camera), str(game["pid"]), str(game["birth"]), game["path"], str(path)]
        if full_client:
            command.append("--full-client")
        result = subprocess.run(command, capture_output=True, timeout=6)
        after = read(run / "state.json").get("activeScenarioStep") or {}
        if result.returncode or not path.is_file():
            raise RuntimeError((result.stdout + result.stderr).decode(errors="replace")[:250])
        if after.get("index") != index or after.get("name") != step["name"]:
            raise RuntimeError("Capture exceeded its marked interval")
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        with (trial / "frames.jsonl").open("a", encoding="utf-8") as output:
            print(json.dumps(dict(name=label, run=run.name, index=index, sha256=digest)), file=output)
        print(label, result.stdout.decode().strip(), flush=True)
    if seen != set(markers):
        raise RuntimeError("Incomplete capture sequence")


def main(trial: Path, tool: Path, camera: Path, full_client=False):
    config, scenario = read(trial / "config.json"), read(trial / "scenario.json")
    profile = (trial / "profile.txt").read_text().strip()
    mo2 = Path(config["mo2"]).resolve(strict=True)
    installed = mo2 / "mods/Skyrim Autotest SE/SKSE/SkyrimAutotest/Autotest.cmd"
    prefix = f"Wait for LP-photo-{trial.name}-"
    labels = [s["name"][len(prefix):] for s in scenario["steps"] if s["name"].startswith(prefix)]
    if not labels or len(set(labels)) != len(labels) or not all(s.replace("-", "").isalnum() for s in labels):
        raise ValueError("Expected unique photo markers for this trial")
    if (tool != installed or mo2.name.lower() != "mo2 se test" or not profile.startswith(OWNER + " ") or
            not trial.name.isalnum() or any((trial / "shots").iterdir()) or config["game_edition"] != "se" or
            any(row.get("tool") == "capture" for row in scenario["steps"])):
        raise ValueError("Expected an isolated SE trial and an empty output directory")
    runs = Path(config["runtime"]) / "runs"
    before = sessions(runs)
    command = [str(tool), "--config", str(trial / "config.json"), "run", "--json", "--requester", OWNER,
               "--profile", profile, "--scenario", str(trial / "scenario.json"), "--launch-attempts", "1"]
    with (trial / "managed.json").open("xb") as out, (trial / "managed.err").open("xb") as err:
        process = subprocess.Popen(command, stdout=out, stderr=err)
        try:
            watch(process, trial, runs, before, scenario, config, camera, full_client)
        finally:
            # Never cancel or retry an in-flight game to recover a failed PNG.
            status = process.wait()
    receipt = read(trial / "managed.json")
    if not (receipt.get("restored") and receipt.get("launchNoticeClosed")):
        raise RuntimeError("Check the managed restoration before continuing")
    return status


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for field in ("trial", "tool", "camera"):
        parser.add_argument(field, type=Path)
    parser.add_argument("--full-client", action="store_true", help="Keep the full game UI for menu screenshots")
    options = parser.parse_args()
    raise SystemExit(main(options.trial.resolve(strict=True), options.tool.resolve(strict=True),
                          options.camera.resolve(strict=True), options.full_client))
