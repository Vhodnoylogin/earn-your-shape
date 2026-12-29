"""Check a local wardrobe and write only opt-in Living Physique JSON profiles."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))  # MorphBench uses an isolated Python installation.

from alignment import align
from meshes import Reader
from movement import qualify
from profiles import RECIPES, controls, export, regional_profile, validate
from wardrobe import screen


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f"Duplicate key {key!r}")
        result[key] = value
    return result


def read_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique)


def prepare(entry: dict, base: Path, source: Path, reader, native=None, plugin=None):
    if not isinstance(entry, dict) or entry.keys() - {"family", "body", "outfits", "firstPerson"}:
        raise ValueError("Expected family, body, outfits and optional firstPerson")
    family = entry["family"]
    if family not in RECIPES:
        raise ValueError(f"Unknown family {family!r}")
    if not isinstance(entry["outfits"], list) or not entry["outfits"]:
        raise ValueError(f"{family}: supply at least one outfit pair")
    profile = read_json(source / (family + ".json"))
    validate(profile, family)
    targets = {row["name"] for row in profile["outputs"]} | set(controls(family))

    def load(spec, label):
        return reader.read(spec, base, targets, f"{family}.{label}")

    body = load(entry["body"], "body")
    first = load(entry["firstPerson"], "firstPerson") if "firstPerson" in entry else None
    outfits = [load(spec, f"outfits[{i}]") for i, spec in enumerate(entry["outfits"])]
    pieces = [body, *outfits] + ([first] if first else [])
    adjusted = align(family, body, pieces)
    decisions = screen(family, body, outfits, first)
    approved = {name for name, item in decisions.items() if item["status"] == "regional"}
    summary = {"outfits": len(outfits), "firstPersonChecked": first is not None,
               "placedShapes": adjusted, "controls": decisions}
    if not approved & RECIPES[family].keys():
        raise ValueError(f"{family}: no garment-supported control. No files written. "
                         + json.dumps(summary, ensure_ascii=False))
    if not native:
        return regional_profile(profile, family, approved), summary
    result, passes = qualify(family, profile, approved, pieces, native, plugin, reader.rigs)
    if reader.rigs is not None:
        reader.rigs.clear()
    summary["movement"] = passes
    for attempt in passes:
        for name in attempt["reducedControls"]:
            decisions[name]["status"] = "regional quarter"
        for name in attempt["removedControls"]:
            decisions[name]["status"] = "geometry fallback"
    return result, summary


def make(plan_path: Path, source: Path, reader, native=None, plugin=None):
    plan = read_json(plan_path)
    if (not isinstance(plan, dict) or set(plan) != {"schema", "bodies"} or
            type(plan["schema"]) is not int or plan["schema"] != 1 or
            not isinstance(plan["bodies"], list) or not 1 <= len(plan["bodies"]) <= len(RECIPES)):
        raise ValueError("Expected plan schema 1 and one to three bodies")
    profiles, summary = {}, {}
    for entry in plan["bodies"]:
        profile, report = prepare(entry, plan_path.parent, source, reader, native, plugin)
        family = profile["id"]
        if family in profiles:
            raise ValueError(f"Duplicate family {family}")
        profiles[family] = profile
        summary[family] = report
    reader.verify_sources()
    return profiles, summary


def concise(report):
    """One readable summary per family, with plan indices for unsupported fits."""
    output = {}
    for family, record in report.items():
        controls = record["controls"]
        row = {
            "outfits": record["outfits"],
            "firstPersonChecked": record["firstPersonChecked"],
            "placedShapes": len(record["placedShapes"]),
            "regional": [k for k, value in controls.items() if value["status"] == "regional"],
            "quarter": [k for k, value in controls.items() if value["status"] == "regional quarter"],
            "unchanged": {
                k: {"reason": value["status"], "items": sorted({b["item"] for b in value["blockers"]})}
                for k, value in controls.items() if value["status"] not in {"regional", "regional quarter"}},
        }
        if "movement" in record:
            passes = record["movement"]
            final = passes[-1]
            items = final["items"].values()
            poses = [label for label, v in final["items"].items() if "weightedVertices" in v]
            # Keep plan indices for rejected poses, without exporting shape names or paths.
            adjustments = {}
            for attempt in passes[:-1]:
                for key in attempt["removedControls"] + attempt["reducedControls"]:
                    affected = adjustments.setdefault(key, set())
                    affected.update(label for label, v in attempt["items"].items() if key in v["unsafe"])
            if adjustments:
                row["limitedBy"] = {k: sorted(labels) for k, labels in sorted(adjustments.items())}
            row["movement"] = {"states": final["states"], "passes": len(passes),
                               "flexedPieces": len({label.rsplit(".elbow", 1)[0] for label in poses}),
                               "poseChecks": len(poses),
                               "stockFaceReversals": sum(v["stock"] for v in items),
                               "stockCrossings": sum(v["stockOutside"] for v in items),
                               "addedFaceReversals": sum(v["added"] for v in items),
                               "pairedGaps": sum(v["comparisons"] for v in items),
                               "newCrossings": sum(v["addedOutside"] for v in items)}
        output[family] = row
    return output


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--host", type=Path, required=True, help="MorphBench root with app and launcher")
    ap.add_argument("--plan", type=Path, required=True, help="Private JSON list of actual NIF/TRI inputs")
    ap.add_argument("--output", type=Path, help="New LP overlay folder. Omit for a read-only report.")
    ap.add_argument("--scratch", type=Path, help="Existing directory for temporary MorphBench settings")
    ap.add_argument("--summary", action="store_true", help="Print a compact wardrobe summary")
    ap.add_argument("--flexion", action="store_true", help="Also test five synthetic high-weight elbow/knee bends")
    ap.add_argument("--native", type=Path, help="LP workbench CLI for movement checks and profile export")
    ap.add_argument("--editor", type=Path, help="Also compare against the built MorphBench plugin (requires Node)")
    args = ap.parse_args()
    if (args.editor or args.output or args.flexion) and not args.native:
        ap.error("Use --native to verify actual LP movements before export or comparison")
    try:
        if args.scratch:
            scratch = args.scratch.resolve(strict=True)
            if any(part.casefold() in {"mods", "overwrite", "data", "meshes"} for part in scratch.parts):
                raise ValueError("Select scratch space outside the game and mod manager")
        with tempfile.TemporaryDirectory(prefix="lp-regional-", dir=args.scratch) as tmp:
            reader = Reader(args.host, Path(tmp), flexion=args.flexion)
            profiles, report = make(args.plan.resolve(strict=True), HERE.parents[1] / "src/main/resources/profiles",
                                    reader, args.native, args.editor)
        if args.output:
            export(profiles, args.output)
        print(json.dumps(concise(report) if args.summary else report, ensure_ascii=False, indent=2))
    except (ValueError, TypeError, OSError, KeyError, ImportError, subprocess.SubprocessError) as error:
        ap.error(str(error))


if __name__ == "__main__":
    main()
