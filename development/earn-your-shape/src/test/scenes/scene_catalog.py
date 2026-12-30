"""One standalone archive per distinct set of EYS scene helpers."""
from __future__ import annotations

import argparse
import json
from pathlib import Path

import scene_actors

READ = "LPReleaseRead"
CLOCK = "LPReleaseClock"
SURVIVAL = "LPReleaseSurvival"
ACTORS = "ActorIntegration"
SCENES = {
    "Observation": (READ,),
    "Calendar": (READ, CLOCK),
    "Survival": (READ, SURVIVAL),
    "SurvivalImproved": (READ, CLOCK, SURVIVAL),
    "OBody": (READ, CLOCK, "LPOBodyRead"),
    ACTORS: (scene_actors.SCRIPT,),
}


def filename(scene: str) -> str:
    return f"test_EYS_{scene}.zip"


def members(scene: str) -> set[str]:
    names = {f"Scripts/{script}.pex" for script in SCENES[scene]}
    if scene == ACTORS:
        names.add(scene_actors.PLUGIN)
    return names


def for_scenario(plan: dict) -> str:
    """Match the exact helper set in a generated release scenario, never add a quest."""
    required = {step["args"]["script"].casefold() for step in plan["steps"]
                if step["tool"] == "papyrus" and step["args"].get("action") == "call"
                and step["args"]["script"].casefold().startswith("lp")}
    for name, scripts in SCENES.items():
        if name != ACTORS and {script.casefold() for script in scripts} == required:
            return name
    raise ValueError(f"No matching release scene for {sorted(required)}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description="Select a test ZIP for an EYS release scenario.")
    parser.add_argument("scenario", type=Path)
    args = parser.parse_args()
    print(filename(for_scenario(json.loads(args.scenario.read_bytes()))))
