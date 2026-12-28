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

from meshes import Reader
from movement import qualify
from profiles import RECIPES, encode, regional_profile, validate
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
    controls = {row["name"] for row in profile["outputs"]} | RECIPES[family].keys()

    def load(spec, label):
        return reader.read(spec, base, controls, f"{family}.{label}")

    body = load(entry["body"], "body")
    first = load(entry["firstPerson"], "firstPerson") if "firstPerson" in entry else None
    outfits = [load(spec, f"outfits[{i}]") for i, spec in enumerate(entry["outfits"])]
    decisions = screen(family, body, outfits, first)
    approved = {name for name, item in decisions.items() if item["status"] == "regional"}
    summary = {"outfits": len(outfits), "firstPersonChecked": first is not None, "controls": decisions}
    if not approved:
        raise ValueError(f"{family}: no garment-supported control. No files written. "
                         + json.dumps(summary, ensure_ascii=False))
    if not native:
        return regional_profile(profile, family, approved), summary
    pieces = [body, *outfits] + ([first] if first else [])
    result, passes = qualify(family, profile, approved, pieces, native, plugin)
    summary["movement"] = passes
    for attempt in passes:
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


def export(profiles: dict, directory: Path):
    """Publish the complete output at once. Never modify an existing mod."""
    if directory.exists() or directory.is_symlink():
        raise ValueError("Choose a new, unused output directory")
    if not directory.parent.is_dir() or any(part.casefold() in {"mods", "overwrite", "data", "meshes"}
                                            for part in directory.resolve().parts):
        raise ValueError("Choose a new directory below an existing folder outside the game or mod manager")
    if not profiles or not profiles.keys() <= RECIPES.keys():
        raise ValueError("Unknown output profile")
    with tempfile.TemporaryDirectory(prefix=".lp-stage-", dir=directory.parent) as tmp:
        stage = Path(tmp) / "output"
        folder = stage / "SKSE/Plugins/LivingPhysique/profiles"
        folder.mkdir(parents=True)
        for family, profile in profiles.items():
            (folder / (family + ".json")).write_bytes(encode(profile))
        stage.rename(directory)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--host", type=Path, required=True, help="MorphBench root with app and launcher")
    ap.add_argument("--plan", type=Path, required=True, help="Private JSON list of actual NIF/TRI inputs")
    ap.add_argument("--output", type=Path, help="New LP overlay folder. Omit for a read-only report.")
    ap.add_argument("--scratch", type=Path, help="Existing directory for temporary MorphBench settings")
    ap.add_argument("--native", type=Path, help="LP workbench CLI for movement checks and profile export")
    ap.add_argument("--editor", type=Path, help="Also compare against the built MorphBench plugin (requires Node)")
    args = ap.parse_args()
    if (args.editor or args.output) and not args.native:
        ap.error("Use --native to verify actual LP movements before export or comparison")
    try:
        if args.scratch:
            scratch = args.scratch.resolve(strict=True)
            if any(part.casefold() in {"mods", "overwrite", "data", "meshes"} for part in scratch.parts):
                raise ValueError("Select scratch space outside the game and mod manager")
        with tempfile.TemporaryDirectory(prefix="lp-regional-", dir=args.scratch) as tmp:
            reader = Reader(args.host, Path(tmp))
            profiles, report = make(args.plan.resolve(strict=True), HERE.parents[1] / "src/main/resources/profiles",
                                    reader, args.native, args.editor)
        if args.output:
            export(profiles, args.output)
        print(json.dumps(report, ensure_ascii=False, indent=2))
    except (ValueError, TypeError, OSError, KeyError, ImportError, subprocess.SubprocessError) as error:
        ap.error(str(error))


if __name__ == "__main__":
    main()
