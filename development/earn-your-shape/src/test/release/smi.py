"""Generate a disposable SE scenario for Survival Mode Improved SKSE 1.7.1."""
from __future__ import annotations

import argparse
import json
from pathlib import Path

import modes
from steps import Sequence


def scenario():
    # Use the real SkyUI selector. The stock SMI INI leaves Survival off.
    # The shared sequence checks that one apple and a swim have no food
    # effect while the provider is off. Five apples remain in inventory.
    doc = modes.scenario(2, via_menu=True)
    doc["name"] = "Earn Your Shape and Survival Mode Improved SKSE 1.7.1"
    q = Sequence("smi")
    probe = "LPReleaseSurvival"
    # This ESP is ESL-flagged. SKSE adds 0x100 to its light index.
    q.call("SMI plugin present", "Game", "GetModByName", ["SurvivalModeImproved.esp"],
           {"min": 0x100, "max": 0x100 + 0xFFF})
    q.call("SMI started disabled", probe, "Enabled", [], 0.)
    q.call("SMI initial hunger", probe, "Hunger", [], 60.)
    q.call("Controls enabled", "Game", "IsFightingControlsEnabled", [], True)
    # A first-time help window can pause the VM in the middle of AdvanceTo.
    # Mark only those three tutorials as seen in this throwaway world.
    for need in ("Hunger", "Exhaustion", "Cold"):
        q.step(f"Skip first {need} tutorial", "console",
               dict(action="exec", command=f"set Survival_HelpShown_{need} to 1"))
    # Request the same toggle the game uses. Never set ModeEnabled or
    # HungerNeedValue. SMI must process the request and supply both outputs.
    q.step("Request Survival on", "console", dict(action="exec", command="set Survival_ModeToggle to 1"))
    q.wait("SMI startup", 4.2)
    q.call("Survival enabled by SMI", probe, "Enabled", [], 1.)
    q.call("EYS reads Survival", probe, "Delegated", [], True)
    q.call("Initial hunger after enabling", probe, "Hunger", [], {"min": 60., "max": 65.})
    q.await_value("Reserve before time passes", "Reserve", {"min": -.003, "max": 0.})
    q.call("Advance the calendar", "LPReleaseClock", "AdvanceTo", [.67], True)
    q.step("Calendar after advance", "inspect", {"kind": "scene"}, {
        "cell.editorId": "QASmoke", "playerLoaded": True, "daysPassed": {"min": .67, "max": .79},
    })
    q.call("Clock restored", "GlobalVariable", "GetValue", [], 20., subject="0x0000003A")
    q.wait("SMI hourly accumulation", 4.2)
    q.call("Hunger accumulated", probe, "Hunger", [], {"min": 95., "max": 190.})
    q.await_value("Hunger depleted reserve", "Reserve", {"min": -.04, "max": -.0001})
    for index in range(2, 7):
        q.consume_apple(index, 6, settle=1.2)
        bounds = {"min": 40., "max": 160.} if index == 2 else {"min": 0., "max": 160.}
        if index == 6:
            bounds["max"] = 39.99
        q.call(f"Hunger after apple {index}", probe, "Hunger", [], bounds)
        q.await_value(f"Reserve after apple {index}", "Reserve",
                      {"min": -.04, "max": 0. if index == 2 else .12})
    q.await_value("EYS surplus while fed", "Reserve", {"min": .01, "max": .10})
    q.call("Still delegated", probe, "Delegated", [], True)
    q.save_and_reload("smi")
    q.wait("SMI after reload", 4.2)
    q.call("Delegated after load", probe, "Delegated", [], True)
    q.call("Fed after load", probe, "Hunger", [], {"min": 0., "max": 39.99})
    q.await_value("Surplus after load", "Reserve", {"min": .01, "max": .10})
    q.step("Request Survival off", "console", dict(action="exec", command="set Survival_ModeToggle to 0"))
    q.wait("SMI shutdown", 4.2)
    q.call("Survival disabled by SMI", probe, "Enabled", [], 0.)
    q.await_value("No independent hunger after disabling", "Source", "Unavailable")
    doc["steps"].extend(q.steps)
    return doc


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    with args.output.open("x", encoding="utf-8") as stream:
        json.dump(scenario(), stream, ensure_ascii=False, indent=2)
