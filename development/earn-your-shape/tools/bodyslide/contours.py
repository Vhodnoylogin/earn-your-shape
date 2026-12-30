"""Local NeverNude contours, in unposed Skyrim reference coordinates.

These fields contain no imported geometry or vertex indices. Use the same
functions on the body and the integral underwear. Suppress motion across the
head and hand joins before BodySlide quantizes or removes any vertices.
"""
from __future__ import annotations

import numpy as np


def ramp(values, low, high):
    t = np.clip((values - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def band(values, centre, radius):
    return 1 - ramp(np.abs(values - centre), 0, radius)


def join_mask(points, triangles):
    """Fade near the boundary rings of the reference neck, wrists and ankles.

    Weld UV duplicates first. The NeverNude torso also has openings covered
    by fabric, which must follow the fabric rather than being fixed in space.
    """
    vertices, ids = np.unique(np.asarray(points).round(3), axis=0, return_inverse=True)
    corners = ids.ravel()[np.asarray(triangles)]
    edges = np.vstack([corners[:, [i, (i + 1) % 3]] for i in range(3)])
    edge, counts = np.unique(np.sort(edges, axis=1), axis=0, return_counts=True)
    boundary = vertices[np.unique(edge[counts == 1])]
    x, _, z = boundary.T
    neck = boundary[z > 108]
    wrists = boundary[(np.abs(x) > 22) & (z < 81)]
    ankles = boundary[z < 13]
    if len(neck) != 26 or len(wrists) not in (20, 40) or len(ankles) != len(wrists):
        raise ValueError("Unrecognized body joins in the local BodySlide project")

    def fade(ring, radius):
        nearest = np.full(len(points), np.inf)
        for anchor in ring:
            nearest = np.minimum(nearest, np.linalg.norm(points - anchor, axis=1))
        return ramp(nearest, .025, radius)

    return fade(neck, 3.7) * fade(wrists, 2.35) * fade(ankles, 3.6)


def forearm(points, male):
    """Taper perpendicular to each forearm axis, without pulling the elbow."""
    local = np.abs(points[:, 0])
    wrist = np.array([26.9, .2, 77.])
    axis = np.array([20.24, -4.77, 89.97]) - wrist
    axis /= np.linalg.norm(axis)
    relative = points.copy()
    relative[:, 0] = local
    relative -= wrist
    along = relative @ axis
    radial = relative - along[:, None] * axis
    radius = np.linalg.norm(radial, axis=1)
    radial[:, 0] *= np.sign(points[:, 0])
    # HIMBO leaves the bulge towards the wrist. The two female projects
    # instead hold on to the volume just below the elbow.
    if male:
        # Keep a longer tendon next to the fixed wrist. Ease out before
        # the belly of the brachioradialis instead of leaving a second
        # hollow halfway to the elbow on the high-weight mesh.
        belt = ramp(along, .52, 4.67) * (1 - ramp(along, 6.18, 11.63))
        taper = (.164 + .011 * band(along, 6.2, 1.92)) * belt
    else:
        belt = ramp(along, .8, 6.1) * (1 - ramp(along, 13, 16.8))
        taper = (.062 + .070 * band(along, 12.7, 5.5)) * belt
    localize = (1 - ramp(radius, 4.8, 7.5)) * ramp(local, 14, 18)
    result = -radial * (taper * localize)[:, None]
    # Preserve more depth than width at the tendons.
    result[:, 1] *= .80
    # Growth follows the outer muscle belly close to the elbow. A larger
    # uniform diameter would make the tendon end almost as thick as the arm.
    outside = ramp(radial[:, 0] * np.sign(points[:, 0]), -.85, 2.2)
    ridge = localize * band(along, 11.1, 5.65) * (.11 + .89 * outside)
    ridge *= ramp(radius, .1, 1.8) * (1 - ramp(along, 13.7, 16.9))
    growth = radial * ((.17 if male else .12) * ridge)[:, None]
    return result, localize * band(along, 14, 5.5), growth


def contours(points, male):
    x, y, z = points.T
    u = np.abs(x)
    # Thin the trapezius and ease the transition to the fixed head ring.
    neck = band(u, 5.7 if male else 4.5, 6.0) * band(y, -1.5, 8.0) * band(z, 110, 6.7)
    strength = 1.24 if male else .79
    collar = np.zeros_like(points)
    collar[:, 0] = -.070 * x * neck * strength
    collar[:, 1] = -.044 * (y + 1.7) * neck * strength
    collar[:, 2] = -.59 * strength * band(u, 8.0, 6.) * band(y, -2, 8) * band(z, 109.3, 6)

    # Remove the lower shelf of the male pec without shrinking the ribcage.
    # Women's chest volume follows the reserve via stock sliders. Only shape
    # the upper chest here so the bra and the chest can move together.
    chest = np.zeros_like(points)
    front = ramp(y, .5, 4.)
    clavicle = (105.4 if male else 104.1) + .19 * (u - 4)
    groove = band(z, clavicle - 2., 2.6) * band(u, 5.7, 5.7)
    ridge = band(z, clavicle, 1.5) * band(u, 5.5, 5.)
    shelf = band(z, 97.4, 4.6) * band(u, 5.9, 6.1) if male else 0.
    chest[:, 1] = ramp(y, -.4, 2.9) * (.24 * ridge - .42 * groove - .61 * shelf)

    # Model one costal margin and the hollow beneath it, not another row
    # of abdominal blocks. Midline, pelvis and spine keep their anchors.
    abdomen = np.zeros_like(points)
    arch = 93.1 - .68 * u
    sides = band(u, 5.7, 6.1)
    bottom = band(z, arch - 3.2, 4.4)
    margin = band(z, arch, 2.1)
    hollow = band(z, 86, 7.8) * band(u, 2.8, 6.5)
    # A pair of restrained oblique ridges on the lateral thorax. Fade
    # them out before the sternum and before the armpit.
    ribs = (band(z, arch + 2.9, 1.4) + .7 * band(z, arch + 5.3, 1.4))
    ribs *= band(u, 7.5, 4.8) * band(z, 92, 5.6)
    abdomen[:, 1] = front * (.43 * sides * margin - .38 * sides * bottom - .75 * hollow + .19 * ribs)
    abdomen[:, 0] = np.sign(x) * ramp(y, -4.3, 2.) * (
        sides * (.23 * margin - .11 * bottom) + .16 * ribs)
    if not male:
        abdomen *= .93

    # The tibial crest, knee and foot join are intentionally excluded.
    calf = np.zeros_like(points)
    shin = band(z, 27.8, 10.4) * ramp(u, 3.5, 6.5)
    shin *= 1 - .73 * ramp(y, -3.8, -.2)
    calf[:, 0] = -.038 * (u - (10.75 if male else 10.55)) * np.sign(x) * shin
    calf[:, 1] = -.043 * (y + 4.3) * shin
    if not male:
        calf *= .62
    return {"EYS_NeckHollow": collar, "EYS_ChestPlane": chest,
            "EYS_CostalArch": abdomen, "EYS_CalfTaper": calf}
