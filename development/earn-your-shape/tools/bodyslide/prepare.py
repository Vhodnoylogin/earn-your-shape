"""Build a local EYS mod directory from the owner's BodySlide projects."""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from xml.etree import ElementTree

# The portable MorphBench interpreter intentionally omits the script directory.
HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent)]
from profiles import authoring_profile, playable_profile
from project import TEMPLATES, local_file, variant
from regional.preview import SELECTION, reviewed
from regional.profiles import regional_profile

PROFILES = HERE.parents[1] / "src/main/resources/profiles"


def calibrated_profile(family, training):
    base = json.loads((PROFILES / f"{family}.json").read_bytes())
    result = authoring_profile(base, family)
    if training == "standard":
        return result
    if training != "regional":
        raise ValueError("Expected standard or regional training")
    # Use the same reviewed inputs as the installer. Split coefficients after
    # sculpt calibration, so equal training still reaches the calibrated peak.
    reviewed(PROFILES)
    active, reduced, _ = SELECTION[family]
    result = regional_profile(result, family, active, reduced)
    # Positive detail follows the individual muscle. A loss of mass still
    # depends on the whole region and its reserve, including at rest.
    details = {"EYS_BicepsPeak": ("arms", "biceps"), "EYS_TricepsSweep": ("arms", "triceps"),
               "EYS_LatSpread": ("back", "lats"), "EYS_CalfHead": ("legs", "calves"),
               "EYS_ForearmRidge": ("arms", "forearms")}
    for row in result["matrices"]["athletic"]["rows"]:
        if row["output"] in details:
            group, muscle = details[row["output"]]
            row["above"][muscle] = row["above"].pop(group)
    return result


def body_profile(family, training):
    return playable_profile(calibrated_profile(family, training))


def generate(host, roots, families, output, training="standard"):
    host = host.resolve(strict=True)
    roots = [p.resolve(strict=True) for p in roots]
    output = output.resolve()
    if (output.exists() or any(output.is_relative_to(p) for p in [host, *roots])
            or any(p.lower() in ("data", "mods", "overwrite") for p in output.parts)):
        raise ValueError("Choose a new destination outside the installations and active mod directories")
    if not (host / "app/morphbench").is_dir():
        raise ValueError("Expected the MorphBench root containing app and launcher")
    sys.path.insert(0, str(host / "app"))
    from morphbench.common.model import BodyModel
    from morphbench.config import Config

    files = []
    output.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=output.parent, prefix="eys-build-") as work:
        work = Path(work)
        cfg = Config(work / "settings.json")
        if cfg.pynifly_root().resolve() != host / "launcher/vendor/io_scene_nifly":
            raise ValueError("Use the matching MorphBench PyNifly installation")
        staging = work / "mod"
        for family in families:
            t = TEMPLATES[family]
            nif = local_file(roots, "ShapeData", t.folder, t.nif)
            model = BodyModel.from_nif(nif, cfg)
            if model.duplicate_shape_names:
                raise ValueError("Ambiguous source NIF shapes")
            edits = variant(roots, family, model)
            profile = body_profile(family, training)
            payload = {Path("CalienteTools/BodySlide") / path: data for path, data in edits.items()}
            payload[Path("SKSE/Plugins/LivingPhysique/profiles", f"{family}.json")] = (
                json.dumps(profile, indent=2, ensure_ascii=False, allow_nan=False) + "\n").encode()
            for path, data in payload.items():
                destination = staging / path
                destination.parent.mkdir(parents=True, exist_ok=True)
                with destination.open("xb") as stream:
                    stream.write(data)
                files.append(path.as_posix())
        staging.rename(output)
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True, type=Path, help="Installed MorphBench root")
    parser.add_argument("--body-slide", type=Path, required=True, action="append",
                        help="BodySlide project root. Repeat in priority order for split mods.")
    parser.add_argument("--family", required=True, choices=TEMPLATES, action="append",
                        help="One body family per option. CBBE and 3BA build to the same game path.")
    parser.add_argument("--output", required=True, type=Path, help="Fresh private directory")
    parser.add_argument("--training", choices=("standard", "regional"), default="standard",
                        help="Match the Training detail choice in the Earn Your Shape installer")
    args = parser.parse_args()
    if len(set(args.family)) != len(args.family) or {"3ba", "cbbe"} <= set(args.family):
        parser.error("Select at most one project per body path in this output")
    try:
        files = generate(args.host, args.body_slide, args.family, args.output, args.training)
    except (OSError, ValueError, ElementTree.ParseError, KeyError) as error:
        parser.error(str(error))
    print(json.dumps({"localOnly": True, "training": args.training, "files": files}, indent=2))


if __name__ == "__main__":
    main()
