"""Reachable activity histories evaluated by the actual LP kernels."""
from __future__ import annotations

from contextlib import contextmanager, nullcontext
import json
from pathlib import Path
import subprocess

if __package__:
    from .profiles import EXTRA
else:
    from profiles import EXTRA


HERE = Path(__file__).resolve().parent
SOURCE = HERE.parents[1] / "src"
RESOURCES = SOURCE / "main/resources"
DAYS = (1, 7, 21, 42)
UNITS = {"walk": 1400, "run": 300, "sprint": 130, "swim": 230, "sneak": 600,
         "melee": 95, "powerAttack": 45, "archery": 110, "block": 165, "smithing": 100}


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


def exercise_series():
    for name, units in UNITS.items():
        for day in range(1, 43):
            yield name, {"op": "activity", "activity": name, "units": units, "day": day}, day in DAYS
        yield name, {"op": "advance", "day": 63}, True


def nutrition_series():
    for mode in ("starved", "fed", "survival"):
        for day in range(1, 29):
            extra = ({"survival": {"available": True, "enabled": True, "hunger": .8 if day > 14 else .02}}
                     if mode == "survival" else {})
            if mode != "starved":
                yield mode, {"op": "feed", "portions": 6, "day": day, **extra}, False
            yield mode, {"op": "activity", "activity": "swim", "units": 300, "day": day,
                         **extra}, day in (1, 7, 14, 21, 28)


def projections(native, plugin, family, regional):
    """Compare new and stock morphs at identical physiology. Never approximate CLAW."""
    settings = json.loads((RESOURCES / "settings.json").read_bytes())
    settings["maleProfile"] = settings["femaleProfile"] = family
    stock = json.loads((RESOURCES / "profiles" / (family + ".json")).read_bytes())
    scenario = json.loads((SOURCE / "test/resources/stock-pacing.json").read_bytes())
    default = scenario["states"]["trained"]
    sequence = list(exercise_series()) + list(nutrition_series())
    sequence.extend(("mixed", action, index == len(default) - 1) for index, action in enumerate(default))
    sequence.append(("mixed", {"op": "advance", "day": 42}, True))

    wasm = SOURCE / "test/python/live_modes/wasm_oracle.cjs"
    result = []
    oracle = kernel(["node", str(wasm), str(plugin.resolve())]) if plugin else nullcontext()
    with kernel([str(native.resolve(strict=True))]) as run, oracle as compare:
        def request(profile, action):
            return {"schema": 1, "profile": family,
                    "config": {"settings": settings, "profiles": [profile]}, **action}

        last = None
        for label, action, inspect in sequence:
            if last != label:
                source = {"starved": "standalone", "fed": "standalone", "survival": "survival"}
                settings["nutrition"]["mode"] = source.get(label, "off")
                initial = {"op": "initial", "day": 0}
                state = run(request(regional, initial))["state"]
                if len(state) != 336 or state[4] != 3:
                    raise ValueError("Regional input did not enable LPST 3")
                last = label
            response = run(request(regional, dict(action, state=state)))
            state = response["state"]
            if not inspect:
                continue
            where = f"{family}.{label}.{action['day']}"
            evaluation = {"op": "evaluate", "state": state}
            if "survival" in action:
                evaluation["survival"] = action["survival"]
            original = run(request(stock, evaluation))
            if original["regions"] != response["regions"] or original["nutrition"] != response["nutrition"]:
                raise ValueError(f"{where}: profile changed physiology")
            if compare:
                alternate = compare(request(regional, evaluation))
                if alternate["state"] != state or alternate["morphs"] != response["morphs"]:
                    raise ValueError(f"{where}: native and WASM projections disagree")
            # A disabled optional channel has zero contribution in this
            # comparison even when the local TRI supplies its geometry.
            zero = dict.fromkeys(EXTRA[family], 0.0)
            result.append((where, zero | original["morphs"], zero | response["morphs"]))
    return result
