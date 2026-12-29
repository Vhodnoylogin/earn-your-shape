"""Compare the actual regional FOMOD and editor catalog on identical workloads."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import sys
from zipfile import ZipFile

DEV = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(DEV / "tools/regional"))
from profiles import RECIPES, reproduce
from trajectories import kernel

RESOURCES = DEV / "src/main/resources"
ROOT = "30 Training/regional/SKSE/Plugins/LivingPhysique/profiles/"
COMMON = "00 Runtime/SKSE/Plugins/LivingPhysique/profiles/"
TRIALS = {"archery": 48, "block": 70, "walk": 700, "sneak": 250}


def compare(installer: Path, editor: Path, native: Path, inspector: Path | None = None):
    saves = 0
    prefix = "globalThis.LivingPhysiqueCatalog="
    script = (editor / "catalog.js").read_text(encoding="utf-8").strip()
    assert script.startswith(prefix) and script.endswith(";")
    catalog = json.loads(script[len(prefix):-1])
    source = json.loads((editor / "source.json").read_bytes())
    assert catalog["source"] == source
    assert source["regionalProfiles"].keys() == RECIPES.keys()
    reference = {p["id"]: catalog["regional"].get(p["id"], p) for p in catalog["profiles"] if p["supported"]}
    assert reference.keys() == {*RECIPES, "bhunp"}
    cmp = DEV / "src/test/python/live_modes/wasm_oracle.cjs"
    with ZipFile(installer) as z, kernel([str(native.resolve(strict=True))]) as cpp, \
            kernel(["node", str(cmp), str(editor.resolve(strict=True))]) as wasm:
        assert z.testzip() is None
        assert {p for p in z.namelist() if p.startswith(ROOT)} == {ROOT + name + ".json" for name in RECIPES}
        assert all(Path(p).suffix.lower() in {".txt", ".md", ".dll", ".esp", ".pex", ".json", ".xml"}
                   for p in z.namelist())
        for family, definition in reference.items():
            raw = z.read((ROOT if family in RECIPES else COMMON) + family + ".json")
            stock = (RESOURCES / "profiles" / (family + ".json")).read_bytes()
            if family in RECIPES:
                assert raw == reproduce(stock, family, raw)
                assert hashlib.sha256(raw).hexdigest() == source["regionalProfiles"][family]
            else:
                assert stock == raw
            assert json.loads(raw) == definition
        requests = differing = 0
        max_error = 0.0

        def pair(body, other=None):
            nonlocal requests, differing, max_error
            a, b = cpp(body), wasm(other or body)
            requests += 1
            # Independent libm implementations can differ in the low bits of
            # condition after exponential decay. Compare only that field with
            # the existing numeric tolerance. Keep every final morph exact.
            for key in ("day", "nutrition", "morphs"):
                assert a[key] == b[key], (body["profile"], body["op"], requests, key)
            assert a["regions"].keys() == b["regions"].keys()
            for name, v in a["regions"].items():
                w = b["regions"][name]
                assert v["lastActiveDay"] == w["lastActiveDay"] and v["dailyLoad"] == w["dailyLoad"]
                error = abs(v["condition"] - w["condition"])
                assert error <= 2e-12, (body["profile"], requests, name, error)
                max_error = max(error, max_error)
            assert a["state"][:28] == b["state"][:28]
            assert a["state"][172:188] == b["state"][172:188]
            if a["state"] != b["state"] and body["op"] == "activity":
                differing += 1
            return a, b

        result = {}
        for mode in ("off", "standalone", "survival"):
            settings = json.loads(z.read(f"10 Modes/{mode}/SKSE/Plugins/LivingPhysique/settings.json"))
            assert settings["nutrition"]["mode"] == mode
            if mode == "off":
                assert settings == catalog["settings"]
            for family in RECIPES:
                settings["femaleProfile"] = "3ba" if family == "himbo" else family
                request = {"schema": 1, "profile": family, "config": {
                    "profiles": list(reference.values()), "settings": settings}}
                sample = {"survival": {"available": True, "enabled": True, "hunger": .15}} if mode == "survival" else {}
                start = pair(dict(request, op="initial", day=0, **sample))
                assert start[0]["state"] == start[1]["state"]
                assert len(start[0]["state"]) == 336 and start[0]["state"][4] == 3
                training = {}
                for name, units in TRIALS.items():
                    current = start
                    for day in range(1, 15):
                        action = dict(request, op="activity", day=day, units=units, activity=name, **sample)
                        current = pair(*(dict(action, state=v["state"]) for v in current))
                    training[name] = current[0]
                    if inspector:
                        from check_save import check_saved
                        check_saved(inspector, current[0], invalid=saves == 0)
                        saves += 1
                    # Cross-load the opposite engine's final state. Require a
                    # byte-exact codec round trip, including its checksum.
                    swapped = current[::-1]
                    loaded = pair(*(dict(request, op="decode", state=v["state"], **sample) for v in swapped))
                    for before, after in zip(swapped, loaded, strict=True):
                        for key in ("state", "regions", "morphs", "nutrition"):
                            assert before[key] == after[key]
                if mode == "off":
                    result[family] = training
    for f, rows in result.items():
        def condition(event, area):
            return rows[event]["regions"][area]["condition"]

        for a, b, parent, first, second in [("archery", "block", "arms", "biceps", "triceps"),
                                           ("walk", "sneak", "legs", "calves", "glutes")]:
            assert math.isclose(condition(a, parent), condition(b, parent), abs_tol=1e-12)
            assert condition(a, first) > condition(b, first)
            assert condition(b, second) > condition(a, second)
            print(f, a, b, {name: [round(condition(label, name), 6) for label in (a, b)]
                            for name in (parent, first, second)})
        if f == "himbo":
            assert rows["archery"]["morphs"]["ArmsBiceps"] > rows["block"]["morphs"]["ArmsBiceps"]
            assert rows["archery"]["morphs"]["ArmsBicepsBack"] < rows["block"]["morphs"]["ArmsBicepsBack"]
            assert rows["walk"]["morphs"]["LegsCalfSize"] > rows["sneak"]["morphs"]["LegsCalfSize"]
        assert rows["walk"]["morphs"] != rows["sneak"]["morphs"]
        assert rows["archery"]["morphs"] != rows["block"]["morphs"]
    print("Three profiles and three installer modes,", requests, "pairs. Exact morphs, nutrition, cross-loads.")
    if inspector:
        print(f"SKSE envelopes containing LPDF 3 and LPST 3: {saves} matched, three invalid rejected.")
    print("Activity states with different bytes:", differing, "maximum condition error:", max_error)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    for name in ("installer", "editor", "native"):
        ap.add_argument("--" + name, required=True, type=Path)
    ap.add_argument("--inspector", type=Path, help="Also test regional state via a synthetic SKSE envelope")
    args = ap.parse_args()
    compare(args.installer, args.editor, args.native, args.inspector)
