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
        "19ce8c492cf3d65fd7181018d66ecc6f23e95d7727f7f98a558f349efdeb565d",
    ),
    "cbbe": (
        {"Arms", "ForearmSize", "MuscleButt", "Back"},
        set(),
        "02559bd12ae3e435020b0bbf0b93654ad3deb8f2fc75aef0770df350afd9dd30",
    ),
    "3ba": (
        {"Arms", "MuscleArms", "ForearmSize", "BackWing_v2", "MuscleBack_v2", "CalfSize", "MuscleButt"},
        {"Arms", "MuscleArms"},
        "6ce43bc166c714c2dadd1fcd37863874d1f9fa81cde0f2579df0e04e8b4a4d9e",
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
