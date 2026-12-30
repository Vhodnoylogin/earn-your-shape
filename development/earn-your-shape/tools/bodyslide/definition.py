"""Surface landmarks shared by the body and its integral garment."""
import numpy as np

from contours import band, ramp


def abdominal_wall(points, male):
    """Round the paired muscle bellies and taper the outer edge into the flank."""
    x, y, z = points.T
    u = np.abs(x)
    front = ramp(y, .5, 4.6)
    column = band(u, 2.25, 2.45) - .24 * band(u, 0., .96)
    # The upper pair follows the costal margin. Shallow channels separate
    # the bellies without cutting across the sides of the abdomen.
    rows = (band(z, 81.25 + .11 * u, 2.75) +
            band(z, 85.95 - .06 * u, 2.45) +
            band(z, 90.35 - .24 * u, 2.71))
    edge = 4.8 + .11 * (z - 85.)
    side = (band(u, edge + 1.35, 2.15) - .53 * band(u, edge, 1.3)) * band(z, 85., 7.2)
    relief = np.zeros_like(points)
    relief[:, 1] = front * ((.46 if male else .38) * column * rows + .22 * side)
    return relief


def shoulder_line(points, male):
    """Keep the neck join and the moving fold under the arm out of both fields."""
    x, y, z = points.T
    u = np.abs(x)
    cap = np.zeros_like(points)
    lateral = band(u, 16.5 if male else 15., 4.8) * band(z, 103., 5.6)
    lateral *= band(y, -2., 7.) * ramp(z, 99., 101.5)
    cap[:, 0] = np.sign(x) * .49 * lateral
    cap[:, 2] = .23 * lateral

    upper = np.zeros_like(points)
    slope = 111.7 - .54 * u
    attachment = band(u, 7.6, 6.9) * band(y, -3.35, 6.5)
    ridge = attachment * band(z, slope, 4.7) * (1. if male else .72)
    upper[:, 2] = .86 * ridge
    upper[:, 1] = -.51 * ridge * (1. - ramp(y, -6., .5))
    return cap, upper


def lower_body(points, male):
    """Separate the front sweep, posterior thigh and loss of overall volume.

    Fade above the kneecap. Stop before the HIMBO cut underneath the
    boxers and before the female hip crease. Gain stays off the inner seam.
    """
    x, y, z = points.T
    u, sign = np.abs(x), np.sign(x)
    centre = (8.85 if male else 8.35) - .08 * (z - 49.)
    offset = u - centre
    end = 56. if male else 63.
    blend = ramp(z, 38., 43.) * (1. - ramp(z, end - 5., end))
    blend *= ramp(u, 1.4, 4.5) * (1. - ramp(u, 15.5, 17.5))
    front = ramp(y, -2.3, 2.6)
    outer = band(offset, 3.5, 4.55) * band(z, 49.8, 10.6)
    inner = band(offset, -2.55, 3.4) * band(z, 43.5, 6.1)
    central = band(offset, .15, 2.6) * band(z, 51., 10.9)
    quad = np.zeros_like(points)
    quad[:, 0] = sign * blend * front * (.58 * outer - .18 * inner)
    quad[:, 1] = blend * front * (.34 * outer + .49 * inner + .46 * central)

    back = blend * (1. - ramp(y, -5.1, -1.4))
    belly = band(z, 50., 11.8) * (band(offset, 1.9, 4.2) + .72 * band(offset, -2., 3.8))
    hamstring = np.zeros_like(points)
    hamstring[:, 1] = -.64 * back * belly
    hamstring[:, 0] = sign * .23 * back * belly * ramp(offset, 0., 3.)

    taper = np.zeros_like(points)
    band_weight = blend * band(z, 49.6 if male else 52.3, 12.1 if male else 15.)
    taper[:, 0] = -.075 * sign * offset * band_weight
    taper[:, 1] = -.055 * (y + 1.) * band_weight
    return quad, hamstring, taper
