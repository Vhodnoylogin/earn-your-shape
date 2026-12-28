"""Recreate the reviewed offline preview from LP sources alone. No wardrobe scan."""
from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import Path

from profiles import encode, export, regional_profile

STOCK = Path(__file__).resolve().parents[2] / "src/main/resources/profiles"

# Results of the 49-pair check in development/src/test/regional/README.md.
# Explicit names keep new recipes opt-in. No paths or measurements are needed.
SELECTION = {
    "himbo": (
        {"ArmsBiceps", "ArmsBicepsBack", "ArmsFore", "TorsoBackSize",
         "LegsCalfSize", "LegsGlutes", "ArmsDeltsUpper"},
        set(),
        "1e4f0199c4dd32585dd706de4594e37dc0e95d8308c244c83c403c9ebeba8d9e",
    ),
    "cbbe": (
        {"Arms", "ForearmSize", "MuscleButt", "Back"},
        set(),
        "8bfb5206025dfe216e9ac92c6588cdfe197ab53e42694c963725e41b128b3280",
    ),
    "3ba": (
        {"Arms", "MuscleArms", "ForearmSize", "BackWing_v2", "MuscleBack_v2", "CalfSize", "MuscleButt"},
        {"Arms", "MuscleArms"},
        "8376c23e5a56d938bb8e56125b34acee7f4e2ac3faea9eda8eaf53f66cd48be7",
    ),
}


def reviewed(stock: Path = STOCK):
    profiles = {}
    for family, (active, reduced, expected) in SELECTION.items():
        base = json.loads((stock / (family + ".json")).read_bytes())
        profile = regional_profile(base, family, active, reduced)
        if sha256(encode(profile)).hexdigest() != expected:
            raise ValueError(f"{family}: preview differs from the measured LP profile. Recheck the wardrobe.")
        profiles[family] = profile
    return profiles


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--output", type=Path, required=True, help="New folder for the paired LP builds")
    try:
        export(reviewed(), ap.parse_args().output)
    except (OSError, ValueError, KeyError, TypeError) as err:
        ap.error(str(err))
    print("Reproduced three reviewed LP profiles. No local armor or body was checked.")
