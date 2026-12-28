"""Translate LP athletic rows only. A recipe never supplies mesh data."""
from __future__ import annotations

from copy import deepcopy
import json
import math
from pathlib import Path


# A fraction of a *parent coefficient*, not a multiplier on the finished body.
# CBBE's two upper-arm controls overlap. Use only a small part of inverse
# Arms since it also affects the deltoid. Preserve each signed endpoint.
FEMALE = {
    "Arms": ("arms", {"biceps": .10}),
    "MuscleArms": ("arms", {"biceps": .17, "triceps": .33}),
    "ForearmSize": ("arms", {"forearms": .6}),
    "CalfSize": ("legs", {"calves": .55}),
    "MuscleButt": ("legs", {"glutes": .5}),
}
RECIPES = {
    "himbo": {
        "ArmsBiceps": ("arms", {"biceps": .6}),
        "ArmsBicepsBack": ("arms", {"triceps": .6}),
        "ArmsFore": ("arms", {"forearms": .6}),
        "TorsoBackSize": ("back", {"lats": .4}),
        "LegsCalfSize": ("legs", {"calves": .55}),
        "LegsGlutes": ("legs", {"glutes": .5}),
    },
    "cbbe": {**FEMALE, "Back": ("back", {"lats": .4})},
    "3ba": {
        **FEMALE,
        "BackWing_v2": ("back", {"lats": .55}),
        "MuscleBack_v2": ("back", {"lats": .4}),
    },
}
BASE = {"arms", "shoulders", "chest", "core", "back", "legs"}


def identity(name: str) -> str:
    # Match SKEE and lp::sameMorphIdentity without Unicode case folding.
    return name.translate(ASCII_LOWER)


ASCII_LOWER = str.maketrans("ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz")


def validate(profile: dict, family: str) -> dict:
    if profile["schema"] != 2 or profile["id"] != family or profile["supported"] is not True:
        raise ValueError(f"Expected a supported LP schema 2 profile for {family}")
    names = [identity(row["name"]) for row in profile["outputs"]]
    if len(names) != len(set(names)):
        raise ValueError(f"{family}: duplicate morph identity")
    matrix = profile["matrices"]["athletic"]
    rows = {identity(row["output"]): row for row in matrix["rows"]}
    if len(rows) != len(matrix["rows"]) or not rows.keys() <= set(names):
        raise ValueError(f"{family}: inconsistent athletic matrix")
    for row in rows.values():
        for branch in ("above", "below"):
            if row.get(branch, {}).keys() - BASE:
                raise ValueError(f"{family}: start from a profile without regional edits")
    for name, (parent, _) in RECIPES[family].items():
        row = rows.get(identity(name), {})
        if not row.get("above", {}).get(parent):
            raise ValueError(f"{family}: missing {parent} contribution to {name}")
    return rows


def regional_profile(profile: dict, family: str, approved: set[str]) -> dict:
    """Subdivide existing gains without changing other columns or output bounds."""
    if not approved or not approved <= RECIPES[family].keys():
        raise ValueError(f"{family}: no applicable regional profile")
    result = deepcopy(profile)
    rows = validate(result, family)
    for name in sorted(approved):
        row = rows[identity(name)]
        parent, parts = RECIPES[family][name]
        if name in {"Arms", "MuscleArms"} and not {"Arms", "MuscleArms"} <= approved:
            # With a single broad control neither side can be localized.
            half = math.fsum(parts.values()) / 2
            parts = {"biceps": half, "triceps": half}
        # Split growth only. Splitting loss can invert triangles in fitted
        # HIMBO robes and cuirasses after the actor rests below baseline.
        values = row["above"]
        original = values[parent]
        if type(original) not in (int, float) or not math.isfinite(original):
            raise ValueError(f"{family}: invalid growth coefficient for {name}")
        split = {part: original * share for part, share in parts.items()}
        values[parent] = original - math.fsum(split.values())
        values.update(split)
    result["description"] += " Regional training enabled for locally checked controls."
    return result


def encode(profile: dict) -> bytes:
    return (json.dumps(profile, indent=2, ensure_ascii=False, allow_nan=False) + "\n").encode("utf-8")


def reproduce(original: bytes, family: str, candidate: bytes) -> bytes:
    """Build from LP data. Do not package user-supplied metadata, meshes or offsets."""
    try:
        rows = json.loads(candidate)["matrices"]["athletic"]["rows"]
        approved = {row["output"] for row in rows if row.get("above", {}).keys() - BASE}
        expected = encode(regional_profile(json.loads(original), family, approved))
    except (KeyError, TypeError, ValueError, AttributeError) as error:
        raise ValueError(f"{family}: invalid profile candidate") from error
    if candidate != expected:
        raise ValueError(f"{family}: candidate differs from reproducible LP controls")
    return expected


def checked_overlay(directory: Path, stock: Path) -> dict[str, bytes]:
    """Share the exact LP-only selection between Skyrim and the editor."""
    folder = directory / "SKSE/Plugins/LivingPhysique/profiles"
    profiles = {}
    for family in sorted(RECIPES):
        path = folder / (family + ".json")
        if path.is_symlink():
            raise ValueError(f"{family}: expected an ordinary JSON file")
        if path.is_file():
            profiles[family] = reproduce((stock / path.name).read_bytes(), family, path.read_bytes())
    if not profiles:
        raise ValueError("No generated LP profiles found in the regional overlay")
    return profiles
