"""Rest-space masks for the three BodySlide projects supported by Earn Your Shape."""
from __future__ import annotations

import numpy as np

# Key = extra BodySlide name. Values drive the extra channel in the EYS profile.
# Existing BodySlide presets leave it at zero. Negative reserve is independent
# of detraining, and a surplus softens the extra abdominal definition.
DETAILS = {
    "EYS_BicepsPeak": ("arms", -.36, .85),
    "EYS_ShoulderCap": ("shoulders", -.25, .80),
    "EYS_QuadSweep": ("legs", -.32, .75),
    "EYS_AbdominalRelief": ("core", 0., .72),
    "EYS_RibContour": ("reserve", .80, 0.),
    "EYS_WaistFold": ("reserve", 0., .85),
}


def channels(male: bool) -> tuple[str, ...]:
    if male:
        return ("ArmsBiceps", "ArmsDelts", "LegsThigh", "PecsMass",
                "Lean", "TorsoBellyChub", "TorsoWaistSize")
    return ("Arms", "MuscleArms", "Thighs", "MuscleAbs",
            "RibsProminance", "Belly", "ChubbyWaist")


def ramp(values, low, high):
    t = np.clip((values - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def band(values, centre, radius):
    return 1 - ramp(np.abs(values - centre), 0, radius)


def sculpt(points: np.ndarray, source: dict[str, np.ndarray], male: bool):
    """Return changed stock fields, then independent optional accents.

    Use the unzapped coordinates of each shape, including the built-in underwear.
    Masks are equal at coincident positions. No vertex numbers are hardcoded.
    Positive Y faces forward and Z is height in these Skyrim reference meshes.
    """
    x, y, z = np.asarray(points, dtype=np.float64).T
    x = np.abs(x)
    arm, shoulder, thigh, trunk, lean, belly, waist = channels(male)
    # Distance to the approximate centre of each upper arm in the reference pose.
    upper = band(x + .35 * (z - 94), 18, 6) * band(z, 94, 9)
    cap = band(x, 14.5, 6) * band(z, 105, 6)
    quad = band(x, 10, 7.5) * band(z, 51, 12) * ramp(y, -6, 1)
    front = ramp(y, .5, 5) * band(x, 0, 10)
    ribs = band(z, 89 - .28 * (x - 5), 6) * band(x, 6.5, 5.5) * ramp(y, -2, 4)
    flank = band(x, 8.5, 5) * band(z, 83, 7)
    lower = band(z, 80, 6) * front
    chest = band(z, 101, 6) * band(x, 5.5, 5) * ramp(y, 0, 4)
    abdomen = band(z, 85, 8) * front

    # A stock slider remains one linear field. Use the same spatial gain on
    # both sides of zero. The matrix sets the two independent end amplitudes.
    gains = {
        arm: .22 * upper - .12 * cap,
        shoulder: .18 * cap - .12 * upper,
        thigh: .20 * quad,
        trunk: .14 * chest if male else .22 * abdomen,
        lean: .12 * flank + .16 * ribs if male else .28 * ribs,
        belly: .12 * lower if male else .28 * lower,
        waist: .10 * flank,
    }
    changed = {name: source[name] * (1 + gain[:, None])
               for name, gain in gains.items() if name in source and np.any(source[name] * gain[:, None])}

    def field(name, weight):
        if name not in source:
            return np.zeros_like(points, dtype=np.float64)
        return source[name] * weight[:, None]

    # The CBBE Arms slider is inverted. A positive EYS peak always means growth.
    biceps = field(arm, upper * (.30 if male else -.30) * ramp(y, -7, -2))
    deltoid = field(shoulder, cap * .24)
    if not male:
        # MuscleArms has little travel at the top of the deltoid in CBBE.
        deltoid += field(arm, cap * -.23)
    sweep = field(thigh, quad * .22)
    # Keep the midline and the transverse tendinous intersections shallower
    # than the muscle bellies. Taper both ends before the rib cage and pelvis.
    columns = band(x, 2.35, 2.85) - .32 * band(x, 0, 1.25)
    rows = sum(band(z, height, 2.5) for height in (81.3, 85.5, 89.5))
    relief = np.zeros_like(points, dtype=np.float64)
    relief[:, 1] = .30 * front * columns * rows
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
        "EYS_AbdominalRelief": relief, "EYS_RibContour": contour, "EYS_WaistFold": roll,
    }
    return changed, {key: delta for key, delta in extra.items() if np.abs(delta).max() > .0002}
