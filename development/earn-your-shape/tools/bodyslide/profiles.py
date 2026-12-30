"""Author a schema 2 overlay for the optional local BodySlide variant.

The stronger profile exists only in the authoring tools. In a local build
the full OSD fields are available, while both sides of the EYS matrix use
80% of their calibrated travel. Never rescale the player's own preset.
"""
from copy import deepcopy

from sculpt import DEPLETION, DETAILS

GAME_SHARE = .8


def playable_profile(authoring):
    """Scale each linear contribution AND the final clamp, once.

    Scaling only a cap would flatten the high end. Scaling the seven
    inputs before signedSmoothstep would distort intermediate responses.
    The same factor applies to overlapping reserve and training terms.
    """
    profile = deepcopy(authoring)
    for target in profile["outputs"]:
        for key in ("minimum", "maximum"):
            target[key] = round(target[key] * GAME_SHARE, 12)
    for matrix in profile["matrices"].values():
        for row in matrix["rows"]:
            for side in ("below", "above"):
                for source, value in row.get(side, {}).items():
                    row[side][source] = round(value * GAME_SHARE, 12)
    profile["description"] += f" Game range {GAME_SHARE:.0%} of the authored limits."
    return profile


def make_profile(base, family):
    return playable_profile(authoring_profile(base, family))


def authoring_profile(base, family):
    if base["schema"] != 2 or base["id"] != family or not base["supported"]:
        raise ValueError("Expected the matching Earn Your Shape schema 2 profile")
    profile = deepcopy(base)
    outputs = {item["name"]: item for item in profile["outputs"]}
    if any(name.lower().startswith("eys_") for name in outputs):
        raise ValueError("This profile already has EYS detail channels")
    matrices = profile["matrices"]
    # Tune the two sides separately, using the correct polarity for Arms.
    if family == "himbo":
        # ArmsFore removes most volume near the elbow. The local taper
        # handles the distal half independently and leaves the hand fixed.
        edits = (("ArmsBiceps", "arms", -.28, .20), ("ArmsDelts", "shoulders", -.51, 1.),
                 ("ArmsFore", "arms", -.37, .50), ("PecsMass", "chest", -.39, 1.),
                 ("LegsThigh", "legs", -.73, 1.), ("LegsCalfSize", "legs", -.6, 1.),
                 ("TorsoBackSize", "back", -.6, 1.),
                 ("Lean", "reserve", .48, 0.))
        # At the back of the armpit overall mass adds to ArmsBiceps and
        # either Chubby or Lean. Keep most of the extra width below it.
        mass = next(r for r in matrices["athletic"]["rows"] if r["output"] == "TorsoMass")
        mass["above"] = {"core": .08, "back": .03, "chest": .02}
        outputs["TorsoMass"]["maximum"] = .13
        # At the depleted corner PecsLower and PecsFlatten compress the
        # same small front faces. Move the broad plane in EYS_ChestPlane
        # instead of pulling the underside so far up.
        for layer, source, value in (("athletic", "chest", -.21), ("nutrition", "reserve", -.13)):
            lower = next(r for r in matrices[layer]["rows"] if r["output"] == "PecsLower")
            lower["below"][source] = value
        outputs["PecsLower"]["minimum"] = -.34
    else:
        edits = (("Arms", "arms", .49, -1.), ("MuscleAbs", "core", -.04, .48),
                 ("ForearmSize", "arms", -.74, .59),
                 ("ChubbyArms", "reserve", -.32, .42),
                 ("Belly", "reserve", -.34, .82), ("RibsProminance", "reserve", .52, 0.))
    for name, region, low, high in edits:
        layer = matrices["nutrition" if region == "reserve" else "athletic"]
        row = next(r for r in layer["rows"] if r["output"] == name)
        for side, amount in (("above", high), ("below", low)):
            if amount:
                if set(row.get(side, {})) != {region}:
                    raise ValueError(f"Unexpected matrix row for {name}")
                row[side][region] = amount
        outputs[name].update(minimum=min(low, high, 0.), maximum=max(low, high, 0.))
    for name, (region, low, high) in DETAILS.items():
        upper = max(low, high, 0.)
        if name in DEPLETION:
            upper = 1.
            matrices["nutrition"]["rows"].append({"output": name, "below": {"reserve": round(1. - low, 6)}})
        profile["outputs"].append({"name": name, "minimum": min(low, high, 0.), "maximum": upper})
        row = {"output": name}
        if low:
            row["below"] = {region: low}
        if high:
            row["above"] = {region: high}
        matrices["nutrition" if region == "reserve" else "athletic"]["rows"].append(row)
    matrices["nutrition"]["rows"].append({"output": "EYS_AbdominalRelief", "above": {"reserve": -.84}})
    profile["description"] = (
        f"Earn Your Shape / {family} BodySlide variant. Rebuild with Build Morphs. "
        "Separate training, loss and reserve channels. Use the matching local body.")
    return profile
