"""Author a schema 2 overlay for the optional local BodySlide variant."""
from copy import deepcopy

from sculpt import DETAILS


def make_profile(base, family):
    if base["schema"] != 2 or base["id"] != family or not base["supported"]:
        raise ValueError("Expected the matching Earn Your Shape schema 2 profile")
    profile = deepcopy(base)
    outputs = {item["name"]: item for item in profile["outputs"]}
    if any(name.lower().startswith("eys_") for name in outputs):
        raise ValueError("This profile already has EYS detail channels")
    matrices = profile["matrices"]
    # The reshaped fields already supply extra volume at their centres. Keep
    # the original high-load caps on the biceps, inner thighs and armpits.
    # Tune the two sides separately, using the correct polarity for Arms.
    if family == "himbo":
        edits = (("ArmsBiceps", "arms", -.70, .20), ("ArmsDelts", "shoulders", -.60, 1.06),
                 ("PecsMass", "chest", -.72, 1.17), ("Lean", "reserve", .54, 0.))
    else:
        edits = (("Arms", "arms", .80, -1.25), ("MuscleAbs", "core", -.04, .48),
                 ("Belly", "reserve", -.43, .82), ("RibsProminance", "reserve", .48, 0.))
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
        profile["outputs"].append({"name": name, "minimum": min(low, high, 0.), "maximum": max(low, high, 0.)})
        row = {"output": name}
        if low:
            row["below"] = {region: low}
        if high:
            row["above"] = {region: high}
        matrices["nutrition" if region == "reserve" else "athletic"]["rows"].append(row)
    matrices["nutrition"]["rows"].append({"output": "EYS_AbdominalRelief", "above": {"reserve": -.58}})
    profile["description"] = (
        f"Earn Your Shape / {family} BodySlide variant. Rebuild with Build Morphs. "
        "Separate training, loss, ribs and waist fold channels. Use the matching local body.")
    return profile
