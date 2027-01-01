#!/usr/bin/env python3
"""Makes the flashlight she wears on her chest (ADR-0239): assets/Items/flashlight.gltf.

    python scripts/make_chest_flashlight.py

An angle-head flashlight as armies had them: an upright barrel, its head turned forward, and a clip on its back that
hangs it on a strap. Everything is made here: no file is read. Metres; it stands on its base and shines along +Z, the
light leaving from LENS, which the levels name. Needs numpy.
"""

import numpy as np

from make_defence_items import box, faceted, moved, turned, write

OLIVE = ("olive_enamel", [0.075, 0.085, 0.045], 0.0, 0.42, "metal")
BLACK = ("black_enamel", [0.018, 0.018, 0.019], 0.0, 0.38, "metal")
NICKEL = ("nickel", [0.62, 0.59, 0.53], 1.0, 0.28, "metal")
MIRROR = ("reflector", [0.90, 0.89, 0.86], 1.0, 0.08, "metal")
BULB = ("bulb", [0.95, 0.88, 0.70], 0.0, 0.15, "glass")

BARREL = 0.0185
HEAD_AT = 0.142
LENS = (0.0, HEAD_AT, 0.055)


def forward(shape):
    """A shape turned about the upright, laid along +Z at the head's height."""
    return moved(shape, (0, HEAD_AT, 0), 90)


def strip(points, wide):
    """A bent strip of metal through (y, z) points, thick and as wide as told."""
    points = np.asarray(points, float)
    thick = 0.0011
    along = np.gradient(points, axis=0)
    along /= np.linalg.norm(along, axis=1, keepdims=True)
    side = np.stack([-along[:, 1], along[:, 0]], 1) * thick / 2
    faces = []
    for i in range(len(points) - 1):
        a, b = points[i] + side[i], points[i + 1] + side[i + 1]
        c, d = points[i] - side[i], points[i + 1] - side[i + 1]
        left, right = -wide / 2, wide / 2
        faces.append([[left, *a], [left, *b], [right, *b], [right, *a]])
        faces.append([[right, *c], [right, *d], [left, *d], [left, *c]])
        faces.append([[right, *a], [right, *b], [right, *d], [right, *c]])
        faces.append([[left, *c], [left, *d], [left, *b], [left, *a]])
    return faceted(faces)


def flashlight():
    r = BARREL
    barrel = turned([(r, 0.020), (r, 0.118), (r + 0.0012, 0.120), (r + 0.0012, 0.124)], 48)
    ribs = [
        turned([(r, y), (r + 0.0011, y + 0.0007), (r + 0.0011, y + 0.0021), (r, y + 0.0028)], 48)
        for y in np.arange(0.030, 0.082, 0.0065)
    ]
    # The base unscrews for the batteries: grooved all around to be gripped.
    base = turned([(0.0, 0.0), (r + 0.0005, 0.0), (r + 0.0022, 0.0018), (r + 0.0022, 0.016), (r + 0.001, 0.020), (r, 0.020)], 48)
    grips = []
    for angle in np.linspace(0, 2 * np.pi, 28, endpoint=False):
        c, s = np.cos(angle), np.sin(angle)
        points, normals, indices = box((-0.0009, 0.0009), (0.003, 0.0145), (r + 0.0018, r + 0.0031))
        turn = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]])
        grips.append((points @ turn.T, normals @ turn.T, indices))
    # The elbow: a round shoulder on the barrel, and the head lying forward out of it.
    around = np.linspace(0, np.pi / 2, 9)
    shoulder = turned([(r + 0.0012, 0.124), *[((r + 0.0012) * np.cos(a), 0.124 + 0.034 * np.sin(a)) for a in around]], 48)
    back = [(0.0205 * np.sin(a), -0.016 - 0.007 * np.cos(a)) for a in around]
    head = forward(turned([*back, (0.0205, 0.018), (0.0245, 0.030), (0.0245, 0.040)], 48))
    bezel = forward(
        turned([(0.0245, 0.036), (0.0272, 0.037), (0.0272, 0.050), (0.0262, 0.052), (0.0232, 0.052), (0.0232, 0.047)], 48)
    )
    beads = [forward(turned([(0.0272, z), (0.0280, z + 0.001), (0.0272, z + 0.002)], 48)) for z in (0.0395, 0.0435)]
    # Seen from the front: the inside of the bowl, deep to the bulb.
    depth = np.linspace(0, 1, 10)
    bowl = forward(turned([(0.0232 * np.sqrt(d) + 0.002 * (1 - d), 0.047 - 0.026 * (1 - d)) for d in depth[::-1]], 48))
    bulb = forward(turned([(0.0032 * np.cos(a), 0.031 + 0.0045 * np.sin(a)) for a in around], 16))
    collar = forward(turned([(0.0045, 0.021), (0.0045, 0.027), (0.0032, 0.0285), (0.0032, 0.031)], 16))
    # The clip on its back, sprung in at its end.
    clip = strip(
        [(0.112, -r + 0.0005), (0.114, -r - 0.004), (0.110, -r - 0.0065), (0.080, -r - 0.0062), (0.052, -r - 0.0030),
         (0.046, -r - 0.0028), (0.040, -r - 0.0060)],
        0.015,
    )
    rivets = [moved(turned([(0.0021, 0.0), (0.0021, 0.0010), (0.0, 0.0016)], 12), (x, 0.106, -r - 0.0068), -90) for x in (-0.004, 0.004)]
    # The slide switch and the red button over it, at the side of her thumb.
    plate = box((r - 0.002, r + 0.0010), (0.084, 0.112), (-0.0065, 0.0065))
    slide = box((r, r + 0.0036), (0.096, 0.104), (-0.0040, 0.0040))
    ridges = [box((r + 0.0036, r + 0.0043), (y, y + 0.0010), (-0.0040, 0.0040)) for y in (0.0970, 0.0995, 0.1020)]
    write(
        "flashlight",
        [
            (OLIVE, [barrel, *ribs, shoulder, head]),
            (BLACK, [base, *grips, slide, *ridges]),
            (NICKEL, [bezel, *beads, clip, *rivets, plate, collar]),
            (MIRROR, [bowl]),
            (BULB, [bulb]),
        ],
    )


if __name__ == "__main__":
    flashlight()
