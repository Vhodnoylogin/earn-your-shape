"""Local fields for the extremes of the NeverNude reference projects.

All points are in model space before the BodySlide zap. Use the same
continuous masks on the torso and on the built-in garment.
"""
from __future__ import annotations

import numpy as np

from contours import band, ramp


def accents(points, male):
    x, y, z = points.T
    u, side = np.abs(x), np.sign(x)
    # Posterior upper arm. Widen the long head above the elbow, leaving
    # the joint free. Restrict it to the arm side of the axilla.
    centre = 18.3 - .37 * (z - 95.)
    arm = band(u, centre, 4.25) * band(z, 95., 6.6) * ramp(u, 13., 16.2)
    rear = (1 - ramp(y, -7., -3.4)) * arm
    triceps = np.zeros_like(points)
    triceps[:, 1] = -.54 * rear
    triceps[:, 0] = side * .21 * rear * ramp(u - centre, -1., 1.7)

    # Subcutaneous volume follows gravity on the underside of the upper
    # arm. Fade before the elbow and clear the edge of the rib cage.
    soft = np.zeros_like(points)
    underside = band(z, 94.4, 7.6) * band(u, centre, 6.3) * ramp(u, 13.6, 15.5)
    underside *= (1. - ramp(y, -3.5, 2.2)) * (1. if male else .68)
    soft[:, 0] = side * .36 * np.tanh((u - centre) * .78) * underside
    soft[:, 1] = -.72 * (1. - ramp(y, -7.2, -3.6)) * underside
    soft[:, 2] = -.28 * underside

    # The latissimus spreads below the shoulder blade. The upper edge
    # deliberately stops before the crease that bends with the arm.
    lat = band(u, 9.7 if male else 8.6, 5.1) * band(z, 92.1, 7.9)
    lat *= (1 - ramp(y, -4.6, 1.6)) * (1 - ramp(z, 94.5, 97.8))
    back = np.zeros_like(points)
    back[:, 0] = side * .81 * lat
    back[:, 1] = -.38 * lat

    # Upper chest from sternum to shoulder, above the bra cup. Neither
    # radial expansion around a joint nor an increase in bust volume.
    slope = (101.4 if male else 103.8) + .29 * (u - 5.4)
    upper = band(u, 5.8, 5.7) * band(z, slope, 4.5 if male else 3.3) * ramp(y, -.4, 3.2)
    chest = np.zeros_like(points)
    chest[:, 1] = (.53 if male else .27) * upper
    chest[:, 2] = .14 * upper

    # The inner head sits slightly lower than the outer head. Both fade
    # towards the Achilles tendon and leave the shin and knee alone.
    offset = u - (10.8 if male else 10.55)
    inner = band(offset, -1.48, 3.7) * band(z, 26.6, 9.6)
    outer = band(offset, 1.58, 3.3) * band(z, 29.3, 8.6)
    calf = np.zeros_like(points)
    factor = (1. if male else .72) * (1. - ramp(y, -7.3, -2.))
    calf[:, 0] = side * factor * (.34 * outer - .38 * inner)
    calf[:, 1] = -factor * (.68 * inner + .58 * outer)

    # Low reserves reveal the inside of each shoulder blade. Keep a
    # shallow hollow beside the ridge, with the spine itself anchored.
    blade = band(z, 99., 7.1) * (1. - ramp(y, -6.7, -3.6))
    blade *= ramp(u, .8, 2.5) * (1. - ramp(u, 8.8, 11.4))
    spine = 4. + .26 * (z - 97.)
    scapula = np.zeros_like(points)
    scapula[:, 1] = blade * (.26 * band(u, spine + 2.1, 3.6) - .24 * band(u, spine, 1.85))

    # Wrap the lower waist fold around the flanks. The front is already
    # owned by EYS_WaistFold, and the free arm must stay outside the mask.
    waist = band(u, 8.8, 5.4) * band(y, -1.4, 9.5)
    belt = 82.8 - .19 * y
    roll = waist * (.59 * band(z, belt - 2.3, 3.7) - .19 * band(z, belt + .7, 2.1))
    flank = np.zeros_like(points)
    flank[:, 0] = side * roll
    flank[:, 1] = .48 * (ramp(y, -5., 2.) - .7) * roll

    # Broader volume beneath the two creases. Preserve the top of the
    # pelvis and fade to zero before reaching the chest or the forearms.
    layer = band(z, 84.1, 11.5) * (1. - ramp(u, 11., 14.))
    middle = np.zeros_like(points)
    middle[:, 0] = side * (1.12 if male else .96) * layer * ramp(u, 1.8, 8.3)
    middle[:, 1] = layer * ((1.48 if male else 1.21) * ramp(y, .7, 5.5)
                            - .57 * (1. - ramp(y, -7., -1.)))
    middle[:, 2] = -.30 * layer * ramp(y, 1., 6.)
    return {"EYS_TricepsSweep": triceps, "EYS_LatSpread": back, "EYS_UpperChest": chest,
            "EYS_CalfHead": calf, "EYS_Scapula": scapula, "EYS_FlankRoll": flank,
            "EYS_UpperArmSoftness": soft, "EYS_Midriff": middle}
