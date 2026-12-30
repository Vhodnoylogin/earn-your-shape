"""Rest-space masks for the three BodySlide projects supported by Earn Your Shape."""
from __future__ import annotations

import numpy as np
from accents import accents
from definition import abdominal_wall, lower_body, shoulder_line
from contours import band, contours, forearm, join_mask, ramp

# Key = extra BodySlide name. Values drive the extra channel in the EYS profile.
# Existing BodySlide presets leave it at zero. Negative reserve is independent
# of detraining, and a surplus softens the extra abdominal definition.
DETAILS = {
    "EYS_BicepsPeak": ("arms", -.10, 1.),
    "EYS_ShoulderCap": ("shoulders", -.25, 1.),
    "EYS_QuadSweep": ("legs", -.32, 1.),
    "EYS_AbdominalRelief": ("core", 0., 1.),
    "EYS_RibContour": ("core", .24, 0.),
    "EYS_WaistFold": ("reserve", 0., 1.),
    "EYS_ForearmTaper": ("arms", .75, 0.),
    "EYS_NeckHollow": ("shoulders", .65, 0.),
    "EYS_ChestPlane": ("chest", .61, 0.),
    "EYS_CalfTaper": ("legs", .60, 0.),
    "EYS_TricepsSweep": ("arms", 0., 1.),
    "EYS_LatSpread": ("back", 0., 1.),
    "EYS_UpperChest": ("chest", 0., 1.),
    "EYS_CalfHead": ("legs", 0., 1.),
    "EYS_Scapula": ("back", .34, 0.),
    "EYS_FlankRoll": ("reserve", 0., 1.),
    "EYS_ForearmRidge": ("arms", 0., 1.),
    "EYS_UpperArmSoftness": ("reserve", 0., 1.),
    "EYS_Midriff": ("reserve", 0., 1.),
    "EYS_ThighTaper": ("legs", .63, 0.),
    "EYS_Hamstring": ("legs", 0., 1.),
    "EYS_Trapezius": ("shoulders", 0., 1.),
}

# Complementary contribution from low energy reserves. The two shares
# reach one only when both their respective sources reach the minimum.
DEPLETION = {"EYS_RibContour", "EYS_ForearmTaper", "EYS_NeckHollow",
             "EYS_ChestPlane", "EYS_CalfTaper", "EYS_Scapula", "EYS_ThighTaper"}


def channels(male: bool) -> tuple[str, ...]:
    if male:
        return ("ArmsBiceps", "ArmsDelts", "LegsThigh", "PecsMass",
                "Lean", "TorsoBellyChub", "TorsoWaistSize", "ArmsFore")
    return ("Arms", "MuscleArms", "Thighs", "MuscleAbs",
            "RibsProminance", "Belly", "ChubbyWaist", "ForearmSize")


def sculpt(points: np.ndarray, source: dict[str, np.ndarray], male: bool, body_faces=None):
    """Return changed stock fields, then independent optional accents.

    Use the unzapped coordinates of each shape, including the built-in underwear.
    Masks are equal at coincident positions. No vertex numbers are hardcoded.
    Positive Y faces forward and Z is height in these Skyrim reference meshes.
    """
    points = np.asarray(points, dtype=np.float64)
    x, y, z = points.T
    x = np.abs(x)
    arm, shoulder, thigh, trunk, lean, belly, waist, lower_arm = channels(male)
    taper, elbow, ridge = forearm(points, male)
    fade = join_mask(points, body_faces) if body_faces is not None else np.ones(len(points))
    # Distance to the approximate centre of each upper arm in the reference pose.
    upper = band(x + .35 * (z - 94), 18, 6) * band(z, 94, 9)
    axilla = band(x, 12., 4.) * band(y, -3.4, 5.8) * band(z, 98.5, 4.9)
    upper *= ramp(x, 12.5, 16.)
    cap = band(x, 14.5, 6) * band(z, 105, 6)
    quad = band(x, 10, 7.5) * band(z, 51, 12) * ramp(y, -6, 1)
    if male:
        # The HP body is cut away inside the boxers. At full load and high
        # reserve the proximal gain otherwise reaches the fabric at the cut.
        quad *= 1. - ramp(z, 51., 56.)
    front = ramp(y, .5, 5) * band(x, 0, 10)
    ribs = band(z, 89 - .28 * (x - 5), 6) * band(x, 6.5, 5.5) * ramp(y, -2, 4)
    flank = band(x, 8.5, 5) * band(z, 83, 7)
    lower = band(z, 80, 6) * front
    chest = band(z, 101, 6) * band(x, 5.5, 5) * ramp(y, 0, 4)
    abdomen = band(z, 85, 8) * front

    # A stock slider remains one linear field. Use the same spatial gain on
    # both sides of zero. The matrix sets the two independent end amplitudes.
    gains = {
        arm: .22 * upper - .12 * cap - (.52 if male else .22) * axilla,
        shoulder: .18 * cap - .12 * upper,
        thigh: .20 * quad,
        trunk: .14 * chest if male else .22 * abdomen,
        lean: .12 * flank + .16 * ribs - .32 * axilla if male else .28 * ribs,
        belly: .12 * lower if male else .28 * lower,
        waist: .10 * flank,
        lower_arm: (-.26 if male else -.08) * elbow,
    }
    changed = {name: source[name] * (1 + (fade * gain)[:, None])
               for name, gain in gains.items() if name in source and np.any(source[name] * gain[:, None])}

    def field(name, weight):
        if name not in source:
            return np.zeros_like(points, dtype=np.float64)
        return source[name] * weight[:, None]

    # The CBBE Arms slider is inverted. A positive EYS peak always means growth.
    biceps = field(arm, upper * (.30 if male else -.30) * ramp(y, -7, -2))
    biceps[:, 1] += (.61 if male else .39) * upper * ramp(y, -4.8, -.9)
    deltoid = field(shoulder, cap * .24)
    if not male:
        # MuscleArms has little travel at the top of the deltoid in CBBE.
        deltoid += field(arm, cap * -.23)
    cap_shape, traps = shoulder_line(points, male)
    deltoid += cap_shape
    sweep, rear, slim = lower_body(points, male)
    sweep += field(thigh, quad * .22)
    # Underfeeding hollows the flanks below the costal margin. A surplus
    # rounds the lower lip of a fold, with a softer crease immediately above.
    contour = field(waist, -.16 * flank)
    contour += field("TorsoRibsDefinition" if male else lean, .23 * ribs)
    crease = 81.5 + .045 * x * x
    fold = .34 * band(z, crease - 2.1, 2.6) - .20 * band(z, crease, 1.65)
    roll = np.zeros_like(points, dtype=np.float64)
    roll[:, 1] = fold * front
    roll += field(waist, .11 * flank * band(z, 81.5, 3))
    extra = {
        "EYS_BicepsPeak": biceps, "EYS_ShoulderCap": deltoid, "EYS_QuadSweep": sweep,
        "EYS_AbdominalRelief": abdominal_wall(points, male),
        "EYS_RibContour": contour, "EYS_WaistFold": roll,
        "EYS_Hamstring": rear, "EYS_ThighTaper": slim, "EYS_Trapezius": traps,
        "EYS_ForearmTaper": taper,
        "EYS_ForearmRidge": ridge,
    }
    detail = contours(points, male)
    extra["EYS_RibContour"] += detail.pop("EYS_CostalArch")
    extra.update(detail)
    extra.update(accents(points, male))
    extra = {key: value * fade[:, None] for key, value in extra.items()}
    return changed, {key: delta for key, delta in extra.items() if np.abs(delta).max() > .0002}
