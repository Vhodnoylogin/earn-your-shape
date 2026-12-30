"""Check every selectable MorphBench training day against the native LP CLI."""
from __future__ import annotations

import argparse
import json
import subprocess
from pathlib import Path
from zipfile import ZipFile

from check_packages import DEV, RECIPES, ROOT, TRIALS, kernel


def traces(installer, native):
    curves = {}
    with ZipFile(installer) as z, kernel([str(native.resolve(strict=True))]) as run:
        settings = json.loads(z.read("10 Modes/off/SKSE/Plugins/LivingPhysique/settings.json"))
        assert settings["nutrition"]["mode"] == "off"
        profiles = [json.loads(z.read(p)) for p in z.namelist() if p.startswith(ROOT)]
        for family in RECIPES:
            settings["femaleProfile"] = "3ba" if family == "himbo" else family
            inputs = {"schema": 1, "profile": family, "config": {"settings": settings, "profiles": profiles}}
            curves[family] = {}
            for name, units in TRIALS.items():
                history = []
                state = None
                upper = name in ("archery", "block")
                if family == "himbo":
                    outputs = ("ArmsBiceps", "ArmsBicepsBack", "ArmsFore") if upper else ("LegsCalfSize", "LegsGlutes")
                else:
                    outputs = ("Arms", "MuscleArms", "ForearmSize") if upper else ("CalfSize", "MuscleButt")
                regions = ("arms", "biceps", "triceps", "forearms") if upper else ("legs", "calves", "glutes")
                for day in range(43):
                    if not day:
                        step = {"op": "initial"}
                    elif day <= 21:
                        step = {"op": "activity", "activity": name, "units": units, "state": state}
                    else:
                        step = {"op": "advance", "state": state}
                    reply = run(dict(inputs, **step, day=day))
                    state = reply["state"]
                    history.append({
                        "condition": [reply["regions"][key]["condition"] for key in regions],
                        "slider": [reply["morphs"][key] for key in outputs]})
                curves[family][name] = {"names": outputs, "days": history}
            for a, b in (("archery", "block"), ("walk", "sneak")):
                left, right = (curves[family][key]["days"] for key in (a, b))
                assert all(abs(x["condition"][0] - y["condition"][0]) < 2e-12 for x, y in zip(left, right, strict=True))
                assert left[14]["condition"][1] > right[14]["condition"][1]
                assert left[14]["condition"][2] < right[14]["condition"][2]
    return curves


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("installer", "native", "editor"):
        parser.add_argument("--" + arg, type=Path, required=True)
    args = parser.parse_args()
    check = DEV.parent / "morphbench-plugin/src/test/node/training.cjs"
    data = json.dumps(traces(args.installer, args.native), allow_nan=False, separators=(",", ":"))
    subprocess.run(["node", str(check), str(args.editor.resolve(strict=True))], input=data.encode(), check=True)
