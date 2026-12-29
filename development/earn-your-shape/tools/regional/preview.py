"""Recreate the reviewed offline preview from LP sources alone. No wardrobe scan."""
from __future__ import annotations

import argparse
from hashlib import sha256
import json
from pathlib import Path

if __package__:
    from .profiles import checked_overlay, encode, export, regional_profile
else:
    from profiles import checked_overlay, encode, export, regional_profile

STOCK = Path(__file__).resolve().parents[2] / "src/main/resources/profiles"

# The growth selection comes from the 49-pair study in src/test/regional.
# The 0.4 profiles retain its gains and include updated low endpoints.
# Explicit names keep new recipes opt-in. No paths or measurements are needed.
SELECTION = {
    "himbo": (
        {"ArmsBiceps", "ArmsBicepsBack", "ArmsFore", "TorsoBackSize",
         "LegsCalfSize", "LegsGlutes", "ArmsDeltsUpper"},
        set(),
        "591a300628e415b238921d114c52d7522a8f5d44bca27094ee9c4f9fdfde5069",
    ),
    "cbbe": (
        {"Arms", "ForearmSize", "MuscleButt", "Back"},
        set(),
        "d6c2d8921d97e9944e60994805fff7b8eec21b37517eeb97e87dae6c0fd33fdd",
    ),
    "3ba": (
        {"Arms", "MuscleArms", "ForearmSize", "BackWing_v2", "MuscleBack_v2", "CalfSize", "MuscleButt"},
        {"Arms", "MuscleArms"},
        "058636a938783342ceb0c3bcad1dda8e6e4f38bf1e135f0efc78a8f64e865fd3",
    ),
}


def reviewed(stock: Path = STOCK):
    profiles = {}
    for family, (active, reduced, expected) in SELECTION.items():
        base = json.loads((stock / (family + ".json")).read_bytes())
        profile = regional_profile(base, family, active, reduced)
        if sha256(encode(profile)).hexdigest() != expected:
            raise ValueError(f"{family}: regional profile changed. Verify the endpoints and selection.")
        profiles[family] = profile
    return profiles


def variants(stock: Path, overlay: Path | None = None) -> dict[str, bytes]:
    """One set of authored profiles for the FOMOD and the offline editor."""
    if overlay is not None:
        return checked_overlay(overlay, stock)
    return {family: encode(profile) for family, profile in reviewed(stock).items()}


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--output", type=Path, required=True, help="New folder for the paired LP builds")
    try:
        export(reviewed(), ap.parse_args().output)
    except (OSError, ValueError, KeyError, TypeError) as err:
        ap.error(str(err))
    print("Reproduced three reviewed LP profiles. No local armor or body was checked.")
