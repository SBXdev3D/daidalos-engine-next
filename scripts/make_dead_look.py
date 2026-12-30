#!/usr/bin/env python3
"""Makes the manor's dead look dead (ADR-0226): writes their models and textures anew.

    python scripts/make_dead_look.py [--size 2048] [--tool path/to/texture-tool] [character ...]

From MakeHuman's living people it makes a sunken face, lips drawn back, teeth, gums and a tongue, a jaw that is a bone,
milky eyes, shrivelled hands and torn, bloody clothes, with the textures' colour, relief, roughness and occlusion.
Shapes and marks are said in metres on the butler's body; everyone else has the same texture layout.

It starts each time from the people as they were at SOURCE, taken from Git, so that it can be run again. Run
make_dead_clips.py after it. Needs numpy, scipy and Pillow, and the texture tool built (apps/texture-tool).
"""

import argparse
import json
import multiprocessing
import subprocess
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage as nd
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

import hair_bones

ROOT = Path(__file__).resolve().parent.parent
CHARACTERS = "assets/Manor/Characters"
SOURCE = "d295f3d5f9357348dbdab13927677db823d54922"  # Version 0.24.0.
DARK = [0.50, 0.44, 0.39]  # What a dead man's pallor is multiplied by, on dark skin.
SHOULDER = ((-0.200, 1.440, -0.030), (-0.260, 1.375, -0.020), 0.034, False)
# Whose textures are whose, and how each has decayed. All places are the butler's, in metres.
#   bare: the parts of the body that the clothes leave bare; "hands" are always.
#   sunken: how far the face has fallen in; swollen: how far it is blown up, in millimetres.
#   wounds: where the skin is torn, how large, how surely. tears: where the cloth is: from, to, how wide, by claws or not.
#   locks: hair grown anew from the scalp, in matted locks (ADR-0230): how many, from the shortest to the longest in
#   metres, its colour, the side of the parting, which way is down, or combed for short hair, and where the
#   scalp is bare: the place and how wide. chains: how many chains of bones move them (ADR-0231), and at which of their
#   points each bone begins. braid: the place under which the living one's hair is a braid, which stays as it was made
#   and hangs from bones of its own; most of the locks are drawn back to it.
#   cheek: torn open to the teeth. blind: the eye that is gone, by its side. dyed: the colour over the braid.
# What short hair has in common: it lies on the scalp, combed one way, and no bones move it.
SHORT = {"parting": 0.0, "steps": 5, "wide": 0.62, "short": True}
WHO = {
    "butler": {
        "skin": "old_lightskinned_male_diffuse",
        "cloth": "male_elegantsuit01",
        "shoes": "shoes06",
        "hair": "short04",
        "wounds": [
            ((-0.052, 1.612, -0.100), (0.016, 0.018, 0.020), 1.0),
            ((0.028, 1.692, -0.135), (0.017, 0.010, 0.02), 0.9),
            ((0.030, 1.548, -0.125), (0.012, 0.008, 0.015), 0.85),
            ((-0.020, 1.500, -0.085), (0.017, 0.012, 0.02), 1.0),
            ((-0.006, 1.603, -0.170), (0.0065, 0.006, 0.010), 0.95),
        ],
        "tears": [
            ((0.060, 1.385, -0.130), (0.165, 1.150, -0.110), 0.0115, True),
            ((-0.140, 1.365, 0.095), (0.110, 1.120, 0.105), 0.0125, True),
            SHOULDER,
            ((0.340, 1.250, 0.000), (0.400, 1.190, 0.030), 0.028, False),
            ((-0.120, 0.590, -0.110), (-0.165, 0.500, -0.110), 0.038, False),
            ((0.075, 0.830, -0.130), (0.165, 0.660, -0.110), 0.0125, True),
            ((0.170, 0.330, -0.030), (0.185, 0.230, 0.000), 0.030, False),
            ((-0.090, 1.130, -0.150), (-0.160, 1.060, -0.120), 0.024, False),
            ((-0.400, 1.165, -0.110), (-0.450, 1.120, -0.120), 0.024, False),
        ],
        "suit": True,
        "locks": {
            **SHORT,
            "count": 420,
            "long": (0.045, 0.085),
            "colour": [0.062, 0.060, 0.058],
            "parting": 0.028,
            "hangs": [0.0, -0.45, 1.0],
            "bare": [((-0.046, 1.735, -0.050), 0.030), ((0.030, 1.742, 0.020), 0.026)],
        },
    },
    "cook": {
        "skin": "middleage_lightskinned_male_diffuse",
        "cloth": "male_casualsuit03",
        "shoes": "shoes01",
        "hair": "short02",
        "bare": ("torso",),
        "sunken": 0.15,
        "swollen": 11.0,
        "tone": [0.95, 0.96, 0.92],
        "veins": 1.5,
        "locks": {
            **SHORT,
            "count": 400,
            "long": (0.035, 0.070),
            "colour": [0.150, 0.108, 0.078],
            "hangs": [0.25, -0.70, -0.55],
            "bare": [((0.042, 1.728, -0.075), 0.040), ((-0.040, 1.730, 0.015), 0.034), ((0.066, 1.690, -0.02), 0.024)],
        },
        "wounds": [
            ((0.046, 1.690, -0.115), (0.020, 0.015, 0.022), 1.0),
            ((0.058, 1.566, -0.085), (0.015, 0.019, 0.022), 0.95),
            ((-0.034, 1.553, -0.120), (0.012, 0.010, 0.016), 0.9),
            ((0.025, 1.500, -0.085), (0.020, 0.012, 0.02), 1.0),
        ],
        "tears": [
            ((-0.070, 1.260, -0.150), (-0.100, 1.130, -0.150), 0.042, False),
            ((0.110, 1.370, -0.110), (0.150, 1.240, -0.120), 0.0125, True),
            ((0.120, 1.330, 0.100), (-0.060, 1.180, 0.110), 0.0125, True),
            ((-0.330, 1.260, 0.000), (-0.390, 1.200, 0.020), 0.030, False),
            ((0.130, 0.540, -0.110), (0.160, 0.470, -0.100), 0.034, False),
            ((-0.090, 0.780, -0.130), (-0.150, 0.690, -0.110), 0.020, False),
        ],
    },
    "groundskeeper": {
        "skin": "middleage_darkskinned_male_diffuse",
        "cloth": "male_worksuit01",
        "shoes": "shoes03",
        "hair": "short03",
        "bare": ("torso", "upperarm"),
        "tone": DARK,
        "cheek": -1,
        "locks": {
            **SHORT,
            "count": 360,
            "long": (0.025, 0.055),
            "colour": [0.120, 0.112, 0.102],
            "hangs": [0.0, -0.75, 0.40],
            "bare": [((0.0, 1.755, -0.045), 0.062), ((-0.050, 1.715, -0.080), 0.034), ((0.045, 1.720, 0.030), 0.024)],
        },
        "wounds": [
            ((-0.038, 1.577, -0.121), (0.026, 0.018, 0.028), 1.15),
            ((-0.040, 1.700, -0.120), (0.014, 0.011, 0.02), 0.95),
            ((0.052, 1.625, -0.100), (0.012, 0.010, 0.018), 0.85),
            ((-0.310, 1.270, -0.010), (0.045, 0.040, 0.05), 1.0),
            ((0.400, 1.180, -0.060), (0.045, 0.045, 0.05), 0.95),
            ((0.050, 1.490, -0.070), (0.018, 0.022, 0.03), 0.9),
        ],
        "tears": [
            ((-0.060, 1.330, -0.130), (0.080, 1.130, -0.150), 0.0135, True),
            ((0.090, 1.370, 0.100), (0.040, 1.250, 0.110), 0.040, False),
            ((0.120, 0.600, -0.110), (0.165, 0.480, -0.110), 0.042, False),
            ((-0.080, 0.860, -0.130), (-0.160, 0.700, -0.110), 0.0125, True),
            ((-0.165, 0.300, -0.030), (-0.180, 0.220, 0.000), 0.032, False),
        ],
    },
    "guest": {
        "skin": "middleage_lightskinned_female_diffuse2",
        "cloth": "female_casualsuit02",
        "shoes": "shoes04",
        "hair": "braid01",
        "bare": ("torso", "upperarm", "thigh", "shin"),
        "blind": -1,
        "tone": [1.0, 0.95, 0.93],
        "locks": {
            "count": 330,
            "long": (0.10, 0.26),
            "wide": 0.8,
            "colour": [0.060, 0.046, 0.037],
            "parting": 0.004,
            "hangs": [0.0, -0.98, -0.15],
            "braid": 1.65,
            "chains": (8, (2, 4, 6, 8, 10, 11)),
            "bare": [((0.046, 1.730, -0.060), 0.036), ((-0.044, 1.722, 0.022), 0.032)],
        },
        "wounds": [
            ((-0.032, 1.648, -0.128), (0.021, 0.018, 0.026), 1.0),
            ((-0.046, 1.612, -0.115), (0.012, 0.018, 0.02), 0.9),
            ((0.030, 1.545, -0.120), (0.013, 0.009, 0.016), 0.85),
            ((0.300, 1.290, -0.010), (0.040, 0.036, 0.05), 1.0),
            ((-0.420, 1.165, -0.070), (0.040, 0.040, 0.05), 0.95),
            ((-0.120, 0.640, -0.080), (0.040, 0.075, 0.06), 1.0),
            ((0.150, 0.330, -0.020), (0.035, 0.065, 0.05), 1.0),
        ],
        "tears": [
            ((0.020, 1.290, -0.140), (0.130, 1.130, -0.130), 0.0125, True),
            ((-0.110, 1.170, -0.130), (-0.130, 1.090, -0.110), 0.036, False),
            ((-0.100, 1.350, 0.100), (0.090, 1.180, 0.110), 0.0125, True),
            ((0.110, 0.900, -0.120), (0.150, 0.830, -0.090), 0.026, False),
        ],
    },
    "maid": {
        "skin": "young_lightskinned_female_diffuse",
        "cloth": "female_elegantsuit01",
        "shoes": "shoes05",
        "hair": "bob01",
        "bare": ("torso", "thigh", "shin"),
        "sunken": 1.2,
        "veins": 1.6,
        "tone": [0.96, 0.97, 1.06],
        "locks": {
            "count": 330,
            "long": (0.12, 0.215),
            "colour": [0.078, 0.066, 0.062],
            "parting": 0.022,
            "hangs": [0.05, -0.98, -0.12],
            "chains": (22, (2, 4, 6, 8, 10, 11)),
            "bare": [((-0.046, 1.732, -0.040), 0.040), ((0.052, 1.712, 0.010), 0.030)],
        },
        "wounds": [
            ((0.052, 1.592, -0.100), (0.014, 0.024, 0.022), 1.0),
            ((-0.030, 1.552, -0.125), (0.012, 0.010, 0.016), 0.85),
            ((0.022, 1.505, -0.085), (0.024, 0.014, 0.02), 1.05),
            ((-0.140, 0.420, -0.030), (0.035, 0.075, 0.05), 1.0),
            ((0.130, 0.600, -0.090), (0.040, 0.050, 0.05), 0.95),
        ],
        "tears": [
            ((-0.050, 1.370, -0.130), (-0.140, 1.190, -0.130), 0.0125, True),
            SHOULDER,
            ((0.080, 1.160, -0.140), (0.120, 1.060, -0.130), 0.034, False),
            ((0.060, 1.350, 0.100), (-0.090, 1.200, 0.110), 0.036, False),
            ((-0.060, 0.900, -0.140), (-0.120, 0.760, -0.130), 0.030, False),
            ((0.380, 1.200, 0.000), (0.420, 1.160, 0.000), 0.024, False),
        ],
    },
    "nurse": {
        "skin": "middleage_darkskinned_female_diffuse",
        "cloth": "female_sportsuit01",
        "shoes": "shoes02",
        "hair": "long01",
        "bare": ("torso", "upperarm"),
        "tone": [0.54, 0.44, 0.38],
        "locks": {
            "count": 320,
            "long": (0.20, 0.42),
            "colour": [0.055, 0.044, 0.036],
            "chains": (22, (2, 3, 5, 7, 8, 10, 11)),
            "parting": -0.012,
            "hangs": [-0.10, -0.97, -0.15],
            "bare": [((-0.050, 1.728, -0.070), 0.044), ((0.048, 1.722, 0.018), 0.036), ((0.050, 1.735, -0.075), 0.020)],
        },
        "wounds": [
            ((-0.030, 1.700, -0.130), (0.026, 0.018, 0.025), 1.05),
            ((0.050, 1.605, -0.105), (0.013, 0.013, 0.02), 0.9),
            ((-0.045, 1.560, -0.100), (0.014, 0.010, 0.02), 0.9),
            ((0.330, 1.250, -0.020), (0.050, 0.045, 0.05), 1.0),
            ((-0.280, 1.310, 0.000), (0.035, 0.030, 0.05), 0.95),
            ((0.010, 1.440, -0.100), (0.040, 0.022, 0.04), 1.0),
        ],
        "tears": [
            ((0.110, 1.330, -0.130), (0.000, 1.140, -0.150), 0.0125, True),
            ((-0.110, 1.140, -0.130), (-0.140, 1.060, -0.110), 0.036, False),
            ((-0.060, 1.330, 0.100), (0.070, 1.200, 0.110), 0.040, False),
            ((-0.125, 0.560, -0.110), (-0.160, 0.470, -0.100), 0.036, False),
            ((0.085, 0.820, -0.130), (0.160, 0.670, -0.110), 0.0125, True),
        ],
    },
}


def anothers(who, what, side=-1):
    """Another's wounds or tears, on the other side, or on the same."""
    flip = lambda p: (side * p[0], p[1], p[2])
    if what == "wounds":
        return [(flip(at), size, k) for at, size, k in WHO[who][what]]
    return [(flip(a), flip(b), wide, claws) for a, b, wide, claws in WHO[who][what]]


# The second look of each, on the same body: another face, other clothes and hair. The hands, the bare skin, the shoes
# and the mouth are painted once. What is None here is left out. "dye" is over the clothes, "seed" is the noise's.
SECOND = {
    "butler_b": {
        "wounds": ("cook", "wounds"),
        "tears": ("groundskeeper", "tears"),
        "dye": [1.30, 1.05, 0.80],
        "locks": {
            **SHORT,
            "count": 330,
            "long": (0.030, 0.075),
            "colour": [0.215, 0.205, 0.190],
            "hangs": [-0.35, -0.75, 0.30],
            "bare": [((0.010, 1.752, -0.050), 0.050), ((0.055, 1.705, 0.015), 0.034), ((-0.050, 1.725, 0.020), 0.030)],
        },
        "sunken": 1.15,
    },
    "cook_b": {
        "wounds": ("nurse", "wounds"),
        "tears": ("butler", "tears"),
        "dye": [0.80, 0.95, 0.80],
        "locks": {
            **SHORT,
            "count": 380,
            "long": (0.025, 0.055),
            "colour": [0.052, 0.050, 0.050],
            "hangs": [-0.20, -0.60, 0.60],
            "bare": [((-0.040, 1.735, -0.050), 0.044), ((0.045, 1.730, 0.020), 0.036)],
        },
        "swollen": 3.0,
        "sunken": 0.8,
    },
    "groundskeeper_b": {
        "wounds": ("butler", "wounds"),
        "tears": ("nurse", "tears"),
        "dye": [0.92, 0.78, 0.58],
        "locks": {
            **SHORT,
            "count": 300,
            "long": (0.030, 0.080),
            "colour": [0.205, 0.198, 0.190],
            "hangs": [0.20, -0.90, 0.20],
            "bare": [((0.0, 1.752, -0.030), 0.070), ((0.040, 1.720, -0.080), 0.040), ((-0.050, 1.70, 0.020), 0.026)],
        },
        "cheek": None,
    },
    "guest_b": {
        "wounds": ("maid", "wounds"),
        "tears": ("cook", "tears"),
        "dye": [1.15, 0.75, 0.60],
        "dyed": [1.60, 1.35, 0.95],
        "locks": {
            "count": 300,
            "long": (0.10, 0.28),
            "wide": 0.8,
            "colour": [0.118, 0.086, 0.054],
            "parting": -0.010,
            "hangs": [0.0, -0.98, -0.15],
            "braid": 1.65,
            "chains": (8, (2, 4, 6, 8, 10, 11)),
            "bare": [((-0.048, 1.728, -0.070), 0.042), ((0.050, 1.715, 0.020), 0.034)],
        },
        "blind": None,
        "sunken": 1.15,
    },
    "maid_b": {
        "wounds": ("groundskeeper", "wounds", 1),
        "tears": ("guest", "tears"),
        "dye": [0.80, 0.90, 1.05],
        "locks": {
            "count": 290,
            "long": (0.10, 0.235),
            "colour": [0.170, 0.118, 0.074],
            "parting": -0.018,
            "hangs": [-0.05, -0.98, -0.12],
            "chains": (22, (2, 4, 6, 8, 10, 11)),
            "bare": [((0.048, 1.730, -0.050), 0.046), ((-0.040, 1.735, 0.020), 0.034), ((0.0, 1.750, -0.060), 0.022)],
        },
        "sunken": 0.8,
        "veins": 1.0,
        "cheek": -1,
    },
    "nurse_b": {
        "wounds": ("guest", "wounds"),
        "tears": ("maid", "tears"),
        "dye": [0.75, 1.00, 0.85],
        "locks": {
            "count": 230,
            "long": (0.16, 0.36),
            "colour": [0.150, 0.140, 0.128],
            "chains": (22, (2, 3, 5, 7, 8, 10, 11)),
            "parting": 0.015,
            "hangs": [0.05, -0.98, -0.12],
            "bare": [
                ((0.050, 1.728, -0.070), 0.050),
                ((-0.020, 1.738, 0.022), 0.040),
                ((-0.060, 1.700, -0.030), 0.030),
            ],
        },
        "blind": 1,
    },
}
for name, new in SECOND.items():
    new = {k: anothers(*v) if k in ("wounds", "tears") else v for k, v in new.items()}
    WHO[name] = {k: v for k, v in {**WHO[name[:-2]], **new, "seed": 100}.items() if v is not None}
# The third: the second's head, the first's clothes in another colour, and no hair, or the first's hair.
THIRD = {
    "butler": ([0.95, 0.80, 0.62], True),
    "cook": ([0.62, 0.78, 1.0], True),
    "groundskeeper": ([0.72, 0.80, 0.60], True),
    "guest": ([1.0, 0.72, 0.62], False),
    "maid": ([1.0, 0.82, 0.62], False),
    "nurse": ([0.95, 0.70, 0.75], False),
}
SHARED = ("hands", "skin", "shoes", "mouth", "dead_eye")

CLIPS_BY = "make_dead_clips.py"
MM = 0.001


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    t = np.asarray(t)
    if t.ndim and np.ndim(b) and np.shape(b)[-1] == 3 and t.shape[-1:] != (1,):
        t = t[..., None]
    return a + (np.asarray(b) - a) * t


# --- Noise in space, so that no seam of the texture shows ----------------------------------------------------------


def hashed(i, seed):
    i = i.astype(np.uint32)
    h = i[..., 0] * np.uint32(73856093) ^ i[..., 1] * np.uint32(19349663) ^ i[..., 2] * np.uint32(83492791)
    h ^= np.uint32((seed * 2654435761) & 0xFFFFFFFF)
    for shift, by in ((16, 0x7FEB352D), (15, 0x846CA68B)):
        h = (h ^ (h >> np.uint32(shift))) * np.uint32(by)
    return h ^ (h >> np.uint32(16))


def noise(p, scale, seed=0):
    """Gradient noise, about -1 to 1; scale in millimetres a cell, one or three."""
    q = (np.asarray(p) / (np.asarray(scale, float) * MM)).astype(np.float32)
    cell = np.floor(q)
    f = q - cell
    cell = cell.astype(np.int32)
    w = f * f * f * (f * (f * 6 - 15) + 10)
    total = np.zeros(q.shape[:-1], np.float32)
    for c in range(8):
        o = np.array([c & 1, c >> 1 & 1, c >> 2 & 1])
        h = hashed(cell + o, seed)
        g = np.stack([(h >> np.uint32(s) & np.uint32(1023)).astype(np.float32) / 511.5 - 1 for s in (0, 10, 20)], -1)
        total += ((f - o) * g).sum(-1) * np.prod(np.where(o, w, 1 - w), -1)
    return total * 1.6


def fractal(p, scale, octaves=4, seed=0, gain=0.5):
    total, amp, norm = 0, 1.0, 0
    for k in range(octaves):
        total = total + amp * noise(p, np.asarray(scale, float) / 2**k, seed + k * 17)
        norm += amp
        amp *= gain
    return total / norm * 1.4


def ridges(p, scale, octaves=2, seed=0):
    """1 on a net of lines."""
    return 1 - np.clip(np.abs(fractal(p, scale, octaves, seed)) * 3, 0, 1)


def cells(p, size, seed, box):
    """How far a point is from the edge between two cells of dried skin, over the cells' size."""
    lo, hi = box[0] - size * MM, box[1] + size * MM
    n = np.ceil((hi - lo) / (size * MM)).astype(int)
    if n.prod() > 5e6:  # A whole body: the same 15 cm again and again, mirrored so that no edge shows.
        p = lo + np.abs((p - lo + 0.15) % 0.30 - 0.15)
        n = np.minimum(n, int(np.ceil(0.15 / (size * MM))) + 1)
    grid = np.stack(np.meshgrid(*[np.arange(k) for k in n], indexing="ij"), -1).reshape(-1, 3)
    points = lo + (grid + np.random.default_rng(seed).random(grid.shape)) * size * MM
    d, _ = cKDTree(points).query(p, k=2)
    return (d[:, 1] - d[:, 0]) / (size * MM)


# --- The head, as the butler's: everything below is said in his metres, and carried to others by the texture layout --


class Mesh:
    def __init__(self, pos, nrm, uv, jt, wt, tri):
        self.pos, self.nrm, self.uv, self.jt, self.wt, self.tri = pos, nrm, uv, jt, wt, tri

    def weld(self):
        _, w = np.unique(np.round(self.pos, 6), axis=0, return_inverse=True)
        return w.ravel()

    def normals(self, w):
        a, b, c = (self.pos[self.tri[:, k]] for k in range(3))
        f = np.cross(b - a, c - a)
        n = np.zeros((w.max() + 1, 3))
        for k in range(3):
            np.add.at(n, w[self.tri[:, k]], f)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        return n[w]


def subdivide(m, extra, wanted):
    """Splits the edges that are wanted; the new points lie on the curve that the normals tell (Phong)."""
    t = m.tri
    e = np.sort(np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]]), 1)
    u, inv = np.unique(e, axis=0, return_inverse=True)
    inv = inv.ravel().reshape(3, -1).T
    w = m.weld()
    split = wanted(u[:, 0], u[:, 1])
    # Both sides of a texture seam split the same edge.
    key = np.sort(w[u], 1)
    k = key[:, 0].astype(np.int64) * (w.max() + 1) + key[:, 1]
    split = np.isin(k, k[split])
    at = np.full(len(u), -1)
    at[split] = len(m.pos) + np.arange(split.sum())
    a, b = u[split].T
    mid = (m.pos[a] + m.pos[b]) / 2
    off = lambda i: ((mid - m.pos[i]) * m.nrm[i]).sum(1, keepdims=True) * m.nrm[i]
    p = mid - 0.6 * (off(a) + off(b)) / 2
    n = m.nrm[a] + m.nrm[b]
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    J = max(m.wt.shape[1], 4)
    dense = np.zeros((split.sum(), 256))
    for i in (a, b):
        for c in range(J):
            np.add.at(dense, (np.arange(len(i)), m.jt[i, c]), m.wt[i, c] / 2)
    jt = np.argsort(-dense, 1)[:, :4]
    wt = np.take_along_axis(dense, jt, 1)
    wt /= wt.sum(1, keepdims=True)
    out, whose = [], []
    for one, (tri, ed) in enumerate(zip(t.tolist(), at[inv].tolist())):
        n_split = sum(x >= 0 for x in ed)
        whose += [one] * (n_split + 1)
        if n_split == 0:
            out.append(tri)
        elif n_split == 3:
            (i, j, k_), (x, y, z) = tri, ed
            out += [[i, x, z], [x, j, y], [z, y, k_], [x, y, z]]
        elif n_split == 1:
            s = next(q for q in range(3) if ed[q] >= 0)
            i, j, k_ = tri[s], tri[(s + 1) % 3], tri[(s + 2) % 3]
            out += [[i, ed[s], k_], [ed[s], j, k_]]
        else:
            s = next(q for q in range(3) if ed[q] < 0)  # The edge i-j is whole.
            i, j, k_ = tri[s], tri[(s + 1) % 3], tri[(s + 2) % 3]
            y, z = ed[(s + 1) % 3], ed[(s + 2) % 3]
            out += [[i, j, y], [i, y, z], [z, y, k_]]
    more = {name: np.concatenate([v, (v[a] + v[b]) / 2]) for name, v in extra.items()}
    r = Mesh(
        np.r_[m.pos, p],
        np.r_[m.nrm, n],
        np.r_[m.uv, (m.uv[a] + m.uv[b]) / 2],
        np.r_[m.jt, jt],
        np.r_[m.wt, wt],
        np.array(out),
    )
    r.whose = np.array(whose)  # The triangle that each was a piece of.
    return r, more


def blob(p, at, r, sym=True):
    """A soft ball, 1 in its middle, and its twin on the other side of the face."""
    f = lambda c: np.exp(-(((p - c) / np.asarray(r)) ** 2).sum(-1))
    at = np.asarray(at, float)
    return f(at) + f(at * [-1, 1, 1]) if sym else f(at)


def along(p, a, b, r, sym=True):
    a, b = np.asarray(a, float), np.asarray(b, float)

    def f(a, b):
        t = np.clip(((p - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1)
        return np.exp(-(((p - a - t[..., None] * (b - a)) / r) ** 2).sum(-1))

    return np.maximum(f(a, b), f(a * [-1, 1, 1], b * [-1, 1, 1])) if sym else f(a, b)


# --- Arms and legs ---------------------------------------------------------------------------------------------------


def dense(m):
    """The weights with a column for each bone."""
    made = np.zeros((len(m.pos), 256))
    for c in range(m.jt.shape[1]):
        np.add.at(made, (np.arange(len(m.pos)), m.jt[:, c]), m.wt[:, c])
    return made


def four(m, made):
    """The four bones that count the most."""
    m.jt = np.argsort(-made, 1)[:, :4]
    m.wt = np.take_along_axis(made, m.jt, 1)
    m.wt = m.wt / m.wt.sum(1, keepdims=True)


def filled(m, beside):
    """The mesh with the bites in its edge closed: where the edge turns into the mesh, which went on under a cloth."""
    pos = np.concatenate([m.pos, beside.pos])
    _, first, w = np.unique(pos.round(5), axis=0, return_index=True, return_inverse=True)
    w, at = w.ravel(), pos[first]
    tri = w[np.concatenate([m.tri, beside.tri + len(m.pos)])]
    mine = {w[i]: i for i in range(len(m.pos))}
    added = []
    for _ in range(60):
        edge = {}
        for a, b in np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]]).tolist():
            edge.pop((b, a), None) or edge.setdefault((a, b), True)
        after = {}
        for a, b in edge:
            after.setdefault(a, []).append(b)
        best = None
        for a, b in edge:
            if len(after.get(b, ())) != 1:
                continue
            c = after[b][0]
            if c == a or not {a, b, c} <= mine.keys():
                continue
            turns = 0.0  # How far round the corner the mesh already goes.
            for t in tri[(tri == b).any(1)]:
                p, q = (at[x] - at[b] for x in t if x != b)
                turns += np.degrees(np.arccos(np.clip(p @ q / np.linalg.norm(p) / np.linalg.norm(q), -1, 1)))
            long = np.linalg.norm(at[a] - at[c])
            if turns > 205 and long < 0.060 and (best is None or long < best[0]):
                best = long, (b, a, c)
        if best is None:
            break
        b, a, c = best[1]
        added.append([mine[b], mine[a], mine[c]])
        tri = np.concatenate([tri, [[b, a, c]]])
    if added:
        m.tri = np.concatenate([m.tri, added])
    return len(added)


class Limb:
    """An arm or a leg: from its two bones, where each point lies along it and round it, on the butler's scale."""

    def __init__(self, upper, hinge, end, side, scale):
        self.upper, self.hinge, self.scale = upper, hinge, scale
        self.above, self.below = (x / np.linalg.norm(x) for x in (hinge - upper, end - hinge))
        self.long = np.linalg.norm(end - hinge) / scale
        chord = (end - upper) / np.linalg.norm(end - upper)
        out = hinge - upper - (hinge - upper) @ chord * chord  # The elbow's tip, the kneecap's way.
        self.out = out / np.linalg.norm(out)
        self.side = side - side @ chord * chord - side @ self.out * self.out
        self.side /= np.linalg.norm(self.side)

    def place(self, p):
        """Metres from the hinge along the bones, degrees round them from the tip towards the side, metres from them."""
        q = (p - self.hinge) / self.scale
        low = q @ (self.above + self.below) > 0
        along_ = np.where(low, q @ self.below, q @ self.above)
        off = q - along_[:, None] * np.where(low[:, None], self.below, self.above)
        return along_, np.degrees(np.arctan2(off @ self.side, off @ self.out)), np.linalg.norm(off, axis=1)


def knob(place, at, long, round_, wide, high):
    """A bump, or a hollow, on a limb: high in millimetres; "at" is a place, or from where to where."""
    s, angle, _ = place
    away = np.abs((angle - round_ + 180) % 360 - 180)
    if isinstance(at, tuple):
        s = s - np.clip(s, *at)
    else:
        s = s - at
    return high * np.exp(-((s / long) ** 2) - (away / wide) ** 2)


def arm(place, long):
    """A thin dead arm's: round 0 is the elbow's tip, 90 the thumb's side."""
    wrist = long - 0.020
    marks = [
        (-0.13, 0.050, 180, 34, 2.0), (-0.125, 0.060, 90, 22, -3.2), (-0.125, 0.060, -90, 22, -3.2),
        (-0.070, 0.028, 0, 20, -2.4), (-0.110, 0.045, 28, 22, 1.8), (-0.110, 0.045, -28, 22, 1.8),
        (-0.003, 0.013, 0, 27, 5.0), (-0.004, 0.015, 50, 16, -3.2), (-0.004, 0.015, -50, 16, -3.2),
        (-0.012, 0.013, 88, 18, 3.0), (-0.012, 0.013, -88, 18, 3.6), (0.002, 0.020, 180, 34, -3.5),
        (-0.016, 0.022, 176, 11, 2.4), (0.045, 0.030, 105, 28, 2.4),
        ((0.03, wrist - 0.02), 0.02, -6, 12, 1.7), ((0.04, wrist - 0.03), 0.02, 32, 16, -2.6),
        ((0.04, wrist - 0.03), 0.02, -42, 17, -2.4), ((0.09, wrist - 0.03), 0.03, 180, 22, -2.2),
        ((wrist - 0.055, wrist), 0.012, 172, 8, 1.6), ((wrist - 0.055, wrist), 0.012, 196, 7, 1.3),
        (wrist, 0.010, -28, 20, 3.2), (wrist, 0.011, 92, 18, 1.8),
    ]  # fmt: skip
    return sum(knob(place, *mark) for mark in marks) - 1.0 * step(-0.20, -0.10, place[0])


def leg(place, long):
    """A leg's: round 0 is the kneecap, 90 the outer side."""
    marks = [
        ((-0.26, -0.09), 0.04, 34, 14, -2.8), ((-0.26, -0.09), 0.04, -34, 14, -2.8), (-0.048, 0.028, -46, 22, 4.2),
        (-0.075, 0.032, 46, 20, 3.0), (-0.042, 0.013, 0, 24, -2.6), (-0.007, 0.020, 0, 23, 5.2),
        (0.000, 0.027, 42, 14, -4.4), (0.000, 0.027, -42, 14, -4.4), (0.000, 0.022, 84, 20, 2.6),
        (0.000, 0.022, -84, 20, 3.2), (0.030, 0.020, 0, 10, 1.8), (0.056, 0.012, 0, 13, 3.2),
        (0.000, 0.030, 180, 26, -4.6), ((-0.06, 0.005), 0.018, 138, 11, 3.2), ((-0.06, 0.005), 0.018, 222, 11, 3.2),
        ((0.075, long - 0.07), 0.025, -8, 9, 2.4), ((0.075, long - 0.09), 0.025, 20, 13, -2.6),
        ((0.075, long - 0.09), 0.025, -34, 15, -1.8), (0.110, 0.052, 158, 24, 4.6), (0.120, 0.052, 204, 24, 5.0),
        (0.125, 0.050, 181, 8, -2.2), ((0.21, long - 0.05), 0.03, 150, 16, -2.4),
        ((0.21, long - 0.05), 0.03, 210, 16, -2.4), ((0.24, long), 0.03, 180, 11, 2.6),
        (long - 0.004, 0.014, 88, 20, 4.0), (long - 0.012, 0.014, -88, 20, 4.4),
    ]  # fmt: skip
    return sum(knob(place, *mark) for mark in marks)


def bent(limb, m, upper, lower, tip, inside):
    """Weights that turn as a joint does: "tip" and "inside" say from where to where the lower bone takes over."""
    s, angle, away = limb.place(m.pos)
    near = step(0.12, 0.09, np.abs(s)) * step(0.16, 0.13, away)
    made = dense(m)
    both = made[:, upper] + made[:, lower]
    k = (0.5 + 0.5 * np.cos(np.radians(angle))) ** 1.0
    a, b = (inside[i] * (1 - k) + tip[i] * k for i in (0, 1))
    want = both * np.where(b > a, step(0, 1, (s - a) / np.maximum(b - a, 1e-6)), 0)
    want = made[:, lower] * (1 - near) + want * near
    made[:, lower], made[:, upper] = want, both - want
    four(m, made)


# --- The head's shape -------------------------------------------------------------------------------------------------


LIP_Y = 1.5745
CHEEK = np.array([0.038, 1.577, -0.121])  # On his left: where one may be torn open to the teeth.
HINGE = np.array([0.0, 1.604, -0.030])  # Where the jaw turns, before the ear.


def sculpt(p, n, how):
    """The hollow face: how far each point goes in or out along its normal, in metres, and where it is pulled."""
    d = np.zeros(len(p))
    d -= 7.0 * blob(p, (0.070, 1.672, -0.066), (0.020, 0.024, 0.026))  # Temples.
    d -= 14.0 * blob(p, (0.054, 1.597, -0.094), (0.019, 0.017, 0.026))  # Cheeks.
    d -= 4.0 * blob(p, (0.060, 1.580, -0.060), (0.020, 0.016, 0.026))
    d += 3.6 * along(p, (0.040, 1.626, -0.128), (0.066, 1.634, -0.070), 0.0085)  # Cheekbones.
    d += 3.4 * along(p, (0.012, 1.667, -0.148), (0.048, 1.668, -0.122), 0.0075)  # The brow's bone.
    d -= 2.6 * along(p, (0.018, 1.633, -0.138), (0.044, 1.634, -0.125), 0.0055)  # Under the eye.
    d -= 2.0 * along(p, (0.018, 1.658, -0.142), (0.044, 1.659, -0.126), 0.0045)  # Over it.
    d -= 2.5 * blob(p, (0.012, 1.640, -0.142), (0.007, 0.010, 0.012))  # Beside the nose.
    d -= 3.0 * along(p, (0.018, 1.606, -0.150), (0.031, 1.580, -0.132), 0.0055)  # From the nose to the mouth.
    d -= 3.0 * blob(p, (0.024, 1.551, -0.132), (0.010, 0.010, 0.012))  # Beside the chin.
    d += 1.6 * along(p, (0.020, 1.537, -0.125), (0.058, 1.562, -0.050), 0.007)  # The jaw's edge.
    d -= 4.0 * along(p, (0.015, 1.528, -0.095), (0.048, 1.548, -0.035), 0.008)  # Under it.
    d += 4.0 * along(p, (0.056, 1.560, -0.005), (0.016, 1.480, -0.085), 0.0065)  # The neck's cords.
    d -= 4.0 * along(p, (0.020, 1.525, -0.070), (0.004, 1.480, -0.075), 0.008)
    d -= 2.0 * blob(p, (0.0, 1.700, -0.135), (0.030, 0.014, 0.020), False)  # The forehead.
    d *= how.get("sunken", 1.0)
    puffed = blob(p, (0.050, 1.592, -0.095), (0.030, 0.030, 0.040)) + 0.8 * blob(
        p, (0.030, 1.540, -0.095), (0.035, 0.022, 0.04)
    )
    puffed += 0.6 * blob(p, (0.034, 1.667, -0.132), (0.020, 0.010, 0.02)) + 0.5 * blob(
        p, (0.040, 1.510, -0.050), (0.03, 0.03, 0.05)
    )
    d += how.get("swollen", 0.0) * np.minimum(puffed, 1.2)
    # Under the collar nothing comes out, and under the hair the scalp lies a little lower.
    d = np.where(d > 0, d * step(1.500, 1.525, p[:, 1]), d)
    d -= 1.6 * np.maximum(step(1.700, 1.715, p[:, 1]), step(-0.075, -0.055, p[:, 2]) * step(1.655, 1.680, p[:, 1]))
    d -= 1.5 * step(1.512, 1.500, p[:, 1])
    out = n * (d * MM)[:, None]
    # The nose is drawn in at its sides, and sharp.
    nose = blob(p, (0.0, 1.612, -0.160), (0.020, 0.022, 0.018), False)
    out[:, 0] -= p[:, 0] * 0.22 * nose
    out += eyes_back(p)
    return out


BACK = 6.5 * MM  # How far the eyes have sunk.


def eyes_back(p):
    """The sockets are deep: the lids and what is round them go back, and the eyes with them."""
    k = np.minimum(blob(p, (0.030, 1.647, -0.132), (0.019, 0.0135, 0.022)) * 1.15, 1.0)
    return np.stack([np.zeros(len(p)), np.zeros(len(p)), BACK * k], 1)


def lips(m, canon, canon_uv, skin, cavity):
    """Drawn back from the teeth: the skin round the mouth goes up and down, and the mouth's lining follows."""
    x, y, z = canon.T
    wide = np.sqrt(np.clip(1 - (x / 0.0285) ** 2, 0, 1))
    upper = canon_uv[:, 0] < 0.9085
    front = step(-0.105, -0.122, z)
    far = np.abs(y - LIP_Y)
    ragged = 1 + 0.25 * noise(canon * [1, 0, 0], 9, 5)
    up = np.where(upper, 8.0 * np.exp(-((far / 0.0125) ** 2)), -7.5 * np.exp(-((far / 0.0135) ** 2)))
    move = np.zeros_like(canon)
    move[:, 1] = up * MM * wide * front * ragged
    # Thin and drawn in, over the gums.
    rim = np.exp(-((far / 0.006) ** 2)) * wide * front
    move[:, 2] += 2.6 * MM * rim
    # The lining: what its edge does, spread over it.
    w = m.weld()
    count = w.max() + 1
    fixed = np.zeros(count, bool)
    value = np.zeros((count, 3))
    fixed[w[skin]] = True
    value[w[skin]] = move[skin]
    deep = cavity & (z > -0.095)
    fixed[w[deep]] = True
    a, b = np.r_[m.tri[:, 0], m.tri[:, 1], m.tri[:, 2]], np.r_[m.tri[:, 1], m.tri[:, 2], m.tri[:, 0]]
    a, b = w[a], w[b]
    for _ in range(400):
        s = np.zeros((count, 3))
        c = np.zeros(count)
        np.add.at(s, a, value[b])
        np.add.at(c, a, 1)
        new = s / np.maximum(c, 1)[:, None]
        value = np.where(fixed[:, None], value, new)
    return np.where(cavity[:, None], value[w], move)


# --- The new layout of the head's texture ---------------------------------------------------------------------------


def warp(x, lo, hi, a, b, more):
    """0 to 1 over lo..hi, with "more" times the room between a and b."""
    s = np.linspace(lo, hi, 4001)
    k = 1 + (more - 1) * step(a - 0.05, a, s) * (1 - step(b, b + 0.05, s))
    c = np.r_[0, np.cumsum((k[1:] + k[:-1]) / 2)]
    return np.interp(x, s, c / c[-1])


def layout(uv, island):
    """The face upright and large; the neck's ring, the mouth's lining and the sockets under it."""
    out = np.zeros_like(uv)
    s = island == "skin"
    out[s, 0] = 0.004 + 0.992 * warp(uv[s, 1], 0.180, 0.853, 0.425, 0.607, 3.4)
    out[s, 1] = 0.004 + 0.766 * warp(uv[s, 0], 0.639, 0.996, 0.800, 0.945, 2.2)
    boxes = {
        "neck": (0.004, 0.790, 0.40, 0.206),
        "cavity": (0.42, 0.790, 0.30, 0.206),
        "socket_l": (0.735, 0.790, 0.125, 0.206),
        "socket_r": (0.870, 0.790, 0.125, 0.206),
    }
    for name, (x, y, w, h) in boxes.items():
        k = island == name
        lo, hi = uv[k].min(0), uv[k].max(0)
        out[k] = np.array([x, y]) + (uv[k] - lo) / (hi - lo) * [w, h]
    return out


def islands(uv):
    u, v = uv.T
    name = np.full(len(uv), "skin", dtype="<U8")
    name[u < 0.082] = "socket_l"
    name[(u >= 0.082) & (u < 0.155)] = "socket_r"
    name[(u > 0.2) & (u < 0.5)] = "neck"
    name[(v > 0.857) & (u > 0.7)] = "cavity"
    return name


def raster(uv, tri, values, size):
    """The values at each texel of a texture (width, height), and which texels a triangle covers."""
    out = np.zeros((size[1], size[0], values.shape[1]), np.float32)
    hit = np.zeros((size[1], size[0]), bool)
    p = uv * size - 0.5
    for t in tri:
        a, b, c = p[t]
        lo = np.maximum(np.floor(np.minimum(np.minimum(a, b), c)).astype(int), 0)
        hi = np.minimum(np.ceil(np.maximum(np.maximum(a, b), c)).astype(int) + 1, size)
        det = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
        if abs(det) < 1e-12:
            continue
        x, y = np.meshgrid(np.arange(lo[0], hi[0]), np.arange(lo[1], hi[1]))
        w1 = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / det
        w2 = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / det
        w0 = 1 - w1 - w2
        k = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
        out[y[k], x[k]] = np.stack([w0[k], w1[k], w2[k]], 1) @ values[t]
        hit[y[k], x[k]] = True
    return out, hit


def spread(image, hit):
    """What lies past an island's edge is what lies on it, so that filtering takes nothing else in."""
    at = nd.distance_transform_edt(~hit, return_distances=False, return_indices=True)
    return image[at[0], at[1]]


def sample(image, uv):
    h, w = image.shape[:2]
    y, x = uv[:, 1] * h - 0.5, uv[:, 0] * w - 0.5
    return np.stack([nd.map_coordinates(image[..., c], [y, x], order=1, mode="nearest") for c in range(3)], 1)


def normal_map(height, place, hit):
    """From heights in millimetres, on the surface the texture lies on."""
    h = spread(height[..., None], hit)[..., 0] * MM
    P = spread(place, hit)
    du = (np.roll(P, -1, 1) - np.roll(P, 1, 1)) / 2
    dv = (np.roll(P, -1, 0) - np.roll(P, 1, 0)) / 2
    lu, lv = np.linalg.norm(du, axis=-1), np.linalg.norm(dv, axis=-1)
    ok = (lu > 1e-7) & (lv > 1e-7) & (lu < 0.004) & (lv < 0.004)
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / 2 / np.where(ok, lu, 1)
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / 2 / np.where(ok, lv, 1)
    dx, dy = np.where(ok, dx, 0), np.where(ok, dy, 0)
    n = np.stack([-dx, dy, np.ones_like(dx)], -1)  # Green is up the image.
    n[..., :2] = np.clip(n[..., :2], -2.5, 2.5)
    return n / np.linalg.norm(n, axis=-1, keepdims=True)


# --- What the skin is like ------------------------------------------------------------------------------------------


def wounds(p, places, seed):
    """0 to 1: torn skin, with the ragged edge that noise gives, wider on a large wound."""
    w = sum(k * blob(p, c, r, False) for c, r, k in places)
    return w + 0.30 * fractal(p, 11, 4, seed)


def paint_skin(P, base, base_soft, island, seed, box, how):
    """P: the texels' places. Colour, height in millimetres, roughness and how much light gets in."""
    x, y, z = P.T
    n = len(P)
    big, mid = fractal(P, 38, 3, seed), fractal(P, 13, 4, seed + 1)
    fine, tiny = fractal(P, 3.5, 3, seed + 2), noise(P, 0.7, seed + 3)

    height = np.zeros(n)
    rough = np.full(n, 0.62)

    # Colour: the photograph's own detail, over a dead man's skin.
    grey = base.mean(1, keepdims=True)
    detail = np.clip(base / np.maximum(base_soft, 0.05), 0.45, 1.6)
    c = np.tile(np.array([0.600, 0.560, 0.455]), (n, 1))
    c = mix(c, [0.455, 0.470, 0.375], step(-0.25, 0.7, big))
    c = mix(c, [0.470, 0.335, 0.320], 0.75 * step(0.10, 0.75, mid))
    c = mix(c, [0.660, 0.600, 0.430], 0.6 * step(0.05, 0.7, fractal(P, 20, 3, seed + 9)))
    low = step(1.60, 1.50, y) * step(1.30, 1.45, y) + 0.8 * step(0.75, 0.25, y)  # The blood has sunk.
    c = mix(c, [0.330, 0.215, 0.235], low * 0.55 * step(-0.5, 0.5, mid + 0.4 * big))
    c = c * detail**1.15 * (0.93 + 0.09 * fine[:, None])
    tone = how.get("tone", [1.0, 1.0, 1.0])
    c *= tone
    if np.mean(tone) < 0.7:  # Dark skin goes grey, as ash.
        ashen = [0.335, 0.325, 0.285] * np.clip(detail, 0.8, 1.2)
        c = mix(c, ashen, 0.75 * step(-0.30, 0.45, fractal(P, 24, 4, seed + 11) + 0.25 * fine))
    # The scalp's stubble, from the photograph.
    scalp = step(0.34, 0.24, grey[:, 0]) * step(1.63, 1.66, y)
    c = mix(c, base * 0.9, scalp * 0.5)

    # The hollows are dark, the bones are pale.
    socket = np.minimum(blob(P, (0.031, 1.646, -0.128), (0.022, 0.0175, 0.026)), 1)
    c = mix(c, [0.145, 0.070, 0.072], 0.94 * step(0.10, 0.85, socket + 0.12 * mid))
    hollow = np.minimum(blob(P, (0.054, 1.596, -0.092), (0.021, 0.018, 0.028)), 1)
    c = mix(c, [0.270, 0.205, 0.180], 0.60 * hollow)
    c = mix(c, [0.300, 0.230, 0.200], 0.45 * np.minimum(blob(P, (0.072, 1.672, -0.06), (0.018, 0.02, 0.025)), 1))
    bone = along(P, (0.040, 1.628, -0.128), (0.066, 1.634, -0.070), 0.008) + along(
        P, (0.012, 1.669, -0.148), (0.048, 1.670, -0.122), 0.007
    )
    c = mix(c, [0.690, 0.610, 0.470], 0.40 * np.minimum(bone, 1))

    # Relief: wrinkles the way the skin folds, dried skin's cracks, pores.
    face = step(-0.055, -0.09, z)
    head = step(1.655, 1.672, y) * face
    fold = ridges(P + 0.004 * np.stack([mid] * 3, 1), (45, 5.5, 45), 2, seed + 20)
    height -= 0.55 * fold**3 * head
    crow = np.minimum(blob(P, (0.050, 1.646, -0.112), (0.014, 0.018, 0.02)), 1)
    height -= 0.40 * ridges(P, (16, 3.2, 16), 2, seed + 21) ** 3 * np.maximum(crow, socket * 0.8)
    round_mouth = np.exp(-(((np.abs(y - LIP_Y)) / 0.017) ** 2)) * np.exp(-((x / 0.030) ** 4)) * face
    lines = ridges(P, (2.6, 22, 22), 2, seed + 22) ** 2
    height -= 0.55 * lines * round_mouth
    c *= (1 - 0.30 * lines * round_mouth)[:, None]
    height -= 0.35 * ridges(P, (6, 30, 6), 2, seed + 23) ** 2 * step(1.55, 1.53, y)
    leather = cells(P, 2.3, seed + 4, box)
    crack = step(0.16, 0.0, leather)
    dry = step(-0.35, 0.45, fractal(P, 17, 3, seed + 5)) * (1 - scalp * 0.6)
    height -= 0.16 * crack * dry
    c *= (1 - 0.20 * crack * dry)[:, None]
    height += 0.10 * fine + 0.035 * tiny
    height -= 0.05 * step(0.25, 0.7, noise(P, 0.9, seed + 6))
    rough = rough + 0.10 * dry * crack - 0.10 * step(0.1, 0.6, big)

    # Veins, dark under the thin skin and a little raised.
    warped = P + 0.006 * np.stack([noise(P, 14, seed + s) for s in (30, 31, 32)], 1)
    vein = step(0.86, 0.99, ridges(warped, 21, 1, seed + 33)) + 0.7 * step(
        0.90, 0.995, ridges(warped, 11, 1, seed + 34)
    )
    vein = np.minimum(vein * how.get("veins", 1.0), 1) * step(-0.25, 0.35, fractal(P, 30, 2, seed + 35)) * (1 - scalp)
    height += 0.30 * vein
    c = mix(c, [0.225, 0.175, 0.260], 0.62 * vein)

    # Peeling: the upper skin gone in flakes, a step down and redder.
    peel = step(0.50, 0.58, fractal(P, 15, 5, seed + 40) + 0.22 * low * (y > 1.4) - 0.06 * (island == 5)) * (1 - scalp)
    height -= 0.28 * peel
    c = mix(c, [0.330, 0.185, 0.140], 0.60 * peel)

    # The lips: black, dried and split.
    lip = (
        np.exp(-((np.abs(y - LIP_Y) / 0.0062) ** 4))
        * np.clip(1 - (x / 0.030) ** 2, 0, 1) ** 0.5
        * step(-0.115, -0.128, z)
    )
    lip = np.clip(lip * (1.0 + 0.35 * mid), 0, 1)
    c = mix(c, [0.135, 0.060, 0.058], 0.90 * lip)
    split = ridges(P, (1.9, 14, 14), 1, seed + 41) ** 2
    height -= 0.45 * split * lip
    rough = mix(rough, 0.48, lip)

    if "locks" in how and (y > 1.55).any():
        c, height = paint_scalp(P, c, height, how["locks"], seed + 95)

    # Wounds: the skin's torn edge stands up, what is under it is wet.
    w = wounds(P, how["wounds"], seed + 50)
    torn, rim = step(0.52, 0.58, w), step(0.40, 0.52, w) * (1 - step(0.52, 0.58, w))
    fibre = fractal(P, (2.2, 9, 5), 3, seed + 51)
    height += 0.45 * rim - 1.55 * torn * (0.8 + 0.35 * step(0.6, 1.0, w)) + 0.45 * torn * fibre
    meat = mix(np.tile(np.array([0.330, 0.045, 0.038]), (n, 1)), [0.130, 0.012, 0.014], step(-0.3, 0.5, fibre))
    meat = mix(meat, [0.560, 0.390, 0.210], 0.65 * step(0.35, 0.8, fractal(P, 5, 3, seed + 52)))
    c = mix(c, [0.215, 0.060, 0.055], 0.85 * step(0.30, 0.50, w) * (1 - torn))
    c = mix(c, meat, torn)
    rough = mix(mix(rough, 0.55, rim), 0.27 + 0.10 * np.clip(fibre, 0, 1), torn)

    # Blood that ran down and dried: under the wounds, from the mouth, over the chin and the neck.
    run = np.zeros(n)
    streak = fractal(P, (2.6, 60, 2.6), 2, seed + 60)
    for (cx, cy, cz), long, wide in (
        *(((a, b, d), 2.6 * ry + 0.02, 0.75 * rx) for (a, b, d), (rx, ry, _), _ in how["wounds"]),
        ((0.0, 1.566, -0.145), 0.085, 0.021),
        ((-0.022, 1.570, -0.135), 0.05, 0.007),
    ):
        t = (cy - y) / long
        k = (
            step(-0.05, 0.04, t)
            * np.clip(1 - t, 0, 1) ** 0.6
            * np.exp(-(((x - cx) / (wide * (1 - 0.35 * np.clip(t, 0, 1)))) ** 2))
        )
        run = np.maximum(run, k * step(0.075, 0.03, np.abs(z - cz)))
    dried = step(0.34, 0.50, run + 0.38 * streak + 0.12 * fine)
    height += 0.14 * dried * (1 - torn) + 0.10 * dried * crack
    c = mix(
        c,
        mix(np.tile(np.array([0.150, 0.026, 0.022]), (n, 1)), [0.075, 0.018, 0.016], step(-0.3, 0.4, fine)),
        0.92 * dried * (1 - torn),
    )
    rough = mix(rough, 0.58 + 0.20 * step(-0.2, 0.5, mid), dried * (1 - torn))

    # The hands: dark towards the fingers' ends, and what they held.
    if (island == 4).any():
        hand = step(1.110, 1.050, y)
        c = mix(c, [0.120, 0.085, 0.085], 0.80 * step(0.35, 1.0, hand + 0.35 * mid) * step(1.085, 1.035, y))
        blood = step(0.10, 0.32, fractal(P, 30, 4, seed + 90) + 0.30 * hand - 0.08)
        c = mix(
            c,
            mix(np.tile(np.array([0.170, 0.030, 0.024]), (n, 1)), [0.080, 0.020, 0.017], step(-0.3, 0.4, fine)),
            0.88 * blood,
        )
        height += 0.10 * blood
        height -= 0.45 * ridges(P, (3.0, 3.0, 14), 2, seed + 91) ** 2 * (0.4 + 0.6 * hand)
        rough = mix(rough, 0.52, blood)

    # Grime.
    c *= (1 - 0.35 * step(0.15, 0.8, fractal(P, 26, 5, seed + 70)))[:, None]

    # The mouth's lining and the sockets: wet and dark.
    inside = (island == 2) | (island == 3)
    deep = np.where(island == 2, step(-0.140, -0.095, z), 0.3)
    flesh = mix(np.tile(np.array([0.235, 0.052, 0.050]), (n, 1)), [0.030, 0.006, 0.007], deep)
    c = np.where(inside[:, None], flesh * (1 + 0.25 * mid[:, None]), c)
    height = np.where(inside, 0.5 * fractal(P, 5, 3, seed + 80), height)
    rough = np.where(inside, 0.30, rough)
    return np.clip(c, 0, 1), height, np.clip(rough, 0.05, 1)


# --- Teeth, gums and tongue ------------------------------------------------------------------------------------------


def arch(s, half, front, back):
    """A point of the jaw's bow and the way out of it: s from -1, the last tooth on his right, to 1."""
    a = s * np.pi / 2
    x = half * np.sign(np.sin(a)) * np.abs(np.sin(a)) ** 0.85
    z = back - (back - front) * np.abs(np.cos(a)) ** 0.75
    return np.stack([x, z], -1)


def grid(points, uv, closed_u=True):
    """A sheet of points as triangles."""
    h, w = points.shape[:2]
    i = np.arange(h * w).reshape(h, w)
    a, b, c, d = i[:-1, :-1], i[:-1, 1:], i[1:, 1:], i[1:, :-1]
    tri = np.concatenate([np.stack([a, b, c], -1).reshape(-1, 3), np.stack([a, c, d], -1).reshape(-1, 3)])
    return points.reshape(-1, 3), uv.reshape(-1, 2), tri


def outward(points, tri, middle):
    a, b, c = (points[tri[:, k]] for k in range(3))
    f = np.cross(b - a, c - a)
    if (f * ((a + b + c) / 3 - middle)).sum() < 0:
        tri = tri[:, ::-1]
    return tri


def mouth(rng):
    """Teeth, gums and tongue: points, texture places, triangles, and whether they go with the jaw."""
    parts = []
    # Widths and lengths from the front tooth back, in millimetres.
    up = [
        (8.4, 11.5, 5),
        (6.6, 10.0, 5),
        (7.6, 13.0, 7),
        (6.8, 9.5, 8),
        (6.8, 9.0, 8.5),
        (9.5, 8.5, 10),
        (9.2, 8.0, 10),
    ]
    low = [
        (5.4, 10.0, 5),
        (5.9, 10.0, 5),
        (6.8, 12.0, 6.5),
        (6.9, 9.5, 7.5),
        (7.0, 9.0, 8),
        (10.0, 8.5, 9.5),
        (9.8, 8.0, 9.5),
    ]
    for lower, row in ((False, up), (True, low)):
        half, front, back = (0.0215, -0.1385, -0.099) if not lower else (0.0203, -0.1370, -0.099)
        edge = LIP_Y - 0.0002 if not lower else LIP_Y - 0.0012
        sgn = 1 if not lower else -1
        s = np.linspace(-1, 1, 2001)
        line = arch(s, half, front, back)
        length = np.r_[0, np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))]
        middle = length[1000]
        for side in (-1, 1):
            along_ = 0.0
            for k, (wide, tall, deep) in enumerate(row):
                w, h, t = wide * MM * 0.92, tall * MM, deep * MM
                at = middle + side * (along_ + w / 2)
                along_ += w * 1.05
                i = min(np.searchsorted(length, at), 1999)
                x, z = line[i]
                go = line[i + 1] - line[i - 1]
                go /= np.linalg.norm(go)
                out = np.array([go[1], -go[0]])
                if out @ (line[i] - [0, back]) < 0:
                    out = -out
                broken = rng.random()
                if broken < 0.07 and k > 0:
                    continue
                cut = 1.0 if broken > 0.27 else rng.uniform(0.45, 0.75)
                lean, twist, drop = rng.normal(0, 0.07), rng.normal(0, 0.14), rng.normal(0, 0.5) * MM
                U, V = 14, 9
                a = np.linspace(0, 2 * np.pi, U)
                sheet = np.zeros((V + 1, U, 3))
                uv = np.zeros((V + 1, U, 2))
                tile = np.array([(k + (7 if side > 0 else 0)) / 14, 0.0 if not lower else 0.25])
                for r in range(V + 1):
                    q = min(r, V - 1) / (V - 1)  # From the root to the edge.
                    # Narrow at the gum, wide near the edge, thin at the edge of a front tooth.
                    half_w = (
                        w / 2 * (0.70 + 0.30 * np.sin(min(q * 1.25, 1) * np.pi / 2)) * (1 - 0.10 * step(0.85, 1, q))
                    )
                    pointed = k == 2
                    if pointed:
                        half_w *= 1 - 0.55 * step(0.6, 1.0, q)
                    molar = k >= 3
                    half_t = t / 2 * (0.95 if molar else 1 - 0.62 * q)
                    if r == V:
                        half_w, half_t = 0, 0
                    ex = 0.72
                    cx = np.sign(np.cos(a)) * np.abs(np.cos(a)) ** ex * half_w
                    cz = np.sign(np.sin(a)) * np.abs(np.sin(a)) ** ex * half_t
                    yy = -h * (1 - q * cut) + 0.0
                    jag = (rng.normal(0, 0.9, U) * MM if cut < 1 else rng.normal(0, 0.12, U) * MM) * (q > 0.95)
                    jag[-1] = jag[0]
                    if molar and r == V:
                        jag = jag - 1.0 * MM
                    g = np.cos(twist) * go + np.sin(twist) * out
                    o = np.cos(twist) * out - np.sin(twist) * go
                    px = x + cx * g[0] + cz * o[0] + lean * yy * go[0]
                    pz = z + cx * g[1] + cz * o[1] + lean * yy * go[1]
                    sheet[r] = np.stack([px, edge - sgn * (yy + jag + drop), pz], -1)
                    uv[r] = np.stack(
                        [
                            tile[0] + (0.05 + 0.9 * np.linspace(0, 1, U)) / 14,
                            np.full(U, tile[1] + 0.005 + 0.24 * q * cut),
                        ],
                        -1,
                    )
                p, u, tri = grid(sheet, uv)
                parts.append((p, u, outward(p, tri, p.mean(0)), lower))
        # The gum: a ridge along the bow, that comes down between the teeth.
        N, M = 85, 9
        s2 = np.linspace(-1.02, 1.02, N)
        c2 = arch(np.clip(s2, -1, 1), half, front, back)
        c2[:, 1] += np.maximum(np.abs(s2) - 1, 0) * 0.1
        go = np.gradient(c2, axis=0)
        go /= np.linalg.norm(go, axis=1, keepdims=True)
        out = np.stack([go[:, 1], -go[:, 0]], 1)
        out *= np.sign((out * (c2 - [0, back])).sum(1, keepdims=True) + 1e-9)
        near = np.interp(np.clip(s2, -1, 1), s, length) - middle
        widths = np.cumsum([0] + [w * MM * 0.92 * 1.05 for w, _, _ in row])
        between = np.min(np.abs(np.abs(near)[:, None] - widths[None]), 1)
        base = np.interp(np.abs(near), widths, [6.9, 6.8, 6.9, 6.6, 6.2, 5.8, 5.4, 5.2]) * MM  # From the edge up to it.
        bite = base - 1.9 * MM * np.exp(-((between / (1.3 * MM)) ** 2)) + rng.normal(0, 0.18, N) * MM
        thick = np.interp(np.abs(near), [0, 0.02, 0.05], [3.0, 3.6, 4.6]) * MM
        sheet = np.zeros((M, N, 3))
        for r, q in enumerate(np.linspace(0, 1, M)):
            # Out and up at the front, over the ridge, and down behind.
            turn_ = np.pi * q
            o_ = np.cos(turn_) * thick
            up_ = bite + (1 - np.sin(turn_)) ** 1.5 * 5.5 * MM
            sheet[r] = np.stack([c2[:, 0] + out[:, 0] * o_, edge + sgn * up_, c2[:, 1] + out[:, 1] * o_], -1)
        uv = np.stack(np.meshgrid(np.linspace(0.01, 0.99, N), np.linspace(0.51, 0.74, M)), -1)
        p, u, tri = grid(sheet, uv)
        tri = outward(p, tri, np.array([0, edge + sgn * 0.014, front * 0.35 + back * 0.65]))
        parts.append((p, u, tri, lower))
    # The tongue: swollen, lying in the lower bow.
    N, M = 22, 16
    q, a = np.linspace(0, 1, N), np.linspace(0, 2 * np.pi, M)
    wide = np.interp(q, [0, 0.08, 0.3, 0.7, 1], [0, 7.5, 12.5, 14.5, 14]) * MM
    tall = np.interp(q, [0, 0.08, 0.3, 0.7, 1], [0, 2.6, 4.6, 6.5, 6.5]) * MM
    mid_y = LIP_Y - 0.0085 + 0.004 * np.sin(q * np.pi * 0.7)
    mid_z = -0.1300 + 0.058 * q
    sheet = np.stack(
        [
            wide[:, None] * np.cos(a) + 0.0015 * np.sin(q * 5)[:, None],
            mid_y[:, None]
            + tall[:, None] * np.sin(a)
            - 0.0016 * np.exp(-((np.cos(a) / 0.25) ** 2)) * (np.sin(a) > 0) * (q > 0.05)[:, None],
            np.repeat(mid_z[:, None], M, 1),
        ],
        -1,
    )
    uv = np.stack(np.meshgrid(np.linspace(0.01, 0.99, M), np.linspace(0.77, 0.99, N)), -1)
    p, u, tri = grid(sheet, uv)
    parts.append((p, u, outward(p, tri, p.mean(0)), True))
    pos, uvs, tris, jaw, n = [], [], [], [], 0
    for p, u, t, l in parts:
        pos.append(p)
        uvs.append(u)
        tris.append(t + n)
        jaw.append(np.full(len(p), l))
        n += len(p)
    return np.concatenate(pos), np.concatenate(uvs), np.concatenate(tris), np.concatenate(jaw)


def paint_mouth(size, seed):
    v, u = np.meshgrid((np.arange(size) + 0.5) / size, (np.arange(size) + 0.5) / size, indexing="ij")
    p = np.stack([u * 0.16, v * 0.08, np.zeros_like(u)], -1).reshape(-1, 3)
    u, v = u.ravel(), v.ravel()
    q = (v % 0.25) / 0.25  # From the root to the edge.
    f, g, s = fractal(p, 6, 4, seed), fractal(p, 1.6, 3, seed + 1), fractal(p, (0.9, 9, 9), 3, seed + 2)
    each = np.random.default_rng(seed).random((2, 14))[
        (v >= 0.25).astype(int) % 2, np.clip((u * 14).astype(int), 0, 13)
    ]
    teeth = mix(np.tile(np.array([0.610, 0.520, 0.300]), (len(u), 1)), [0.430, 0.310, 0.140], each * 0.9)
    teeth = mix(teeth, [0.200, 0.115, 0.055], step(0.62, 0.12, q + 0.16 * f + 0.10 * s))
    teeth = mix(teeth, [0.090, 0.050, 0.030], 0.85 * step(0.35, 0.60, f + 0.3 * g))
    teeth = mix(
        teeth,
        [0.180, 0.020, 0.018],
        0.80 * step(0.62, 0.30, q + 0.22 * fractal(p, 9, 3, seed + 5)) * step(-0.1, 0.4, fractal(p, 14, 2, seed + 4)),
    )
    teeth *= (1 - 0.14 * np.clip(s, 0, 1))[:, None]
    gums = mix(np.tile(np.array([0.330, 0.105, 0.105]), (len(u), 1)), [0.120, 0.035, 0.045], step(-0.3, 0.6, f))
    gums = mix(gums, [0.075, 0.025, 0.028], step(0.35, 0.7, g + 0.4 * f))
    tongue = mix(np.tile(np.array([0.260, 0.110, 0.115]), (len(u), 1)), [0.120, 0.060, 0.070], step(-0.3, 0.6, f))
    c = np.where((v < 0.5)[:, None], teeth, np.where((v < 0.755)[:, None], gums, tongue))
    height = np.where(
        v < 0.5,
        0.05 * s + 0.05 * g - 0.10 * step(0.35, 0.6, f),
        np.where(v < 0.755, 0.25 * f + 0.08 * g, 0.25 * g + 0.15 * f),
    )
    rough = np.where(v < 0.5, 0.34 + 0.2 * step(0.6, 0.2, q), 0.26 + 0.10 * np.clip(g, 0, 1))
    P = p.reshape(size, size, 3)
    hit = np.ones((size, size), bool)
    return (
        np.clip(c, 0, 1).reshape(size, size, 3),
        normal_map(height.reshape(size, size), P, hit),
        rough.reshape(size, size),
    )


def paint_eye(image, seed):
    """Milky: the iris drowned in white, the white gone yellow and full of blood."""
    size = image.shape[0]
    v, u = np.meshgrid((np.arange(size) + 0.5) / size, (np.arange(size) + 0.5) / size, indexing="ij")
    out = image.copy()
    for cx, cy in ((0.705, 0.295), (0.29, 0.71)):
        r = np.hypot(u - cx, v - cy)
        a = np.arctan2(v - cy, u - cx)
        ball = r < 0.29
        p = np.stack([u * 0.08, v * 0.08, np.full_like(u, cx)], -1).reshape(-1, 3)
        cloud = fractal(p, 7, 4, seed).reshape(size, size)
        way = np.stack([np.cos(a) * 0.020 + 0.02, np.sin(a) * 0.020 + 0.02, r * 0.045 + cx], -1).reshape(-1, 3)
        thread = ridges(way, (3.2, 3.2, 9), 2, seed + 3).reshape(size, size)
        white = mix(
            np.full((size, size, 3), [0.560, 0.500, 0.360]), [0.400, 0.260, 0.170], step(0.13, 0.27, r + 0.02 * cloud)
        )
        white = mix(white, [0.330, 0.045, 0.035], 0.85 * step(0.72, 0.95, thread) * step(0.115, 0.17, r))
        iris = mix(np.full((size, size, 3), [0.430, 0.450, 0.420]), [0.270, 0.300, 0.290], step(0.075, 0.115, r))
        iris = mix(iris, [0.200, 0.215, 0.210], step(0.048, 0.030, r) * 0.8)
        iris *= (1 + 0.16 * cloud)[..., None]
        c = mix(white, iris, step(0.122, 0.108, r))
        out[ball] = c[ball]
    return np.clip(out, 0, 1)


# --- The model's file -------------------------------------------------------------------------------------------------


class Writer:
    """The model's file again, with only what is used."""

    def __init__(self, gltf, data):
        self.gltf, self.old = gltf, data
        self.views, self.accessors, self.data = [], [], bytearray()
        self.map, self.new = {}, set()
        self.named = lambda stem: stem  # What a texture is called for whom.

    def add(self, array, kind, target=None, limits=False):
        types = {"float32": 5126, "uint16": 5123, "uint8": 5121, "uint32": 5125}
        while len(self.data) % 4:
            self.data.append(0)
        view = {"buffer": 0, "byteOffset": len(self.data), "byteLength": array.nbytes}
        if target:
            view["target"] = target
        self.data += array.tobytes()
        self.views.append(view)
        a = {
            "bufferView": len(self.views) - 1,
            "componentType": types[array.dtype.name],
            "count": len(array),
            "type": kind,
        }
        if limits:
            a["min"], a["max"] = array.min(0).tolist(), array.max(0).tolist()
        self.accessors.append(a)
        return len(self.accessors) - 1

    def carry(self, index):
        if index in self.map:
            return self.map[index]
        a = dict(self.gltf["accessors"][index])
        v = self.gltf["bufferViews"][a["bufferView"]]
        size = {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}[a["componentType"]] * {
            "SCALAR": 1,
            "VEC2": 2,
            "VEC3": 3,
            "VEC4": 4,
            "MAT4": 16,
        }[a["type"]]
        at, stride = v.get("byteOffset", 0) + a.pop("byteOffset", 0), v.get("byteStride", size)
        while len(self.data) % 4:
            self.data.append(0)
        view = {"buffer": 0, "byteOffset": len(self.data), "byteLength": size * a["count"]}
        if "target" in v:
            view["target"] = v["target"]
        self.data += (
            b"".join(self.old[at + i * stride : at + i * stride + size] for i in range(a["count"]))
            if stride != size
            else self.old[at : at + size * a["count"]]
        )
        self.views.append(view)
        a["bufferView"] = len(self.views) - 1
        self.accessors.append(a)
        self.map[index] = len(self.accessors) - 1
        return self.map[index]

    def primitive(self, m, material):
        w = np.round(m.wt / m.wt.sum(1, keepdims=True), 5)
        wide = "u4" if len(m.pos) > 65535 else "u2"
        attributes = {
            "POSITION": self.add(m.pos.astype("f4"), "VEC3", 34962, True),
            "NORMAL": self.add(m.nrm.astype("f4"), "VEC3", 34962),
            "TEXCOORD_0": self.add(m.uv.astype("f4"), "VEC2", 34962),
            "JOINTS_0": self.add(m.jt.astype("u1"), "VEC4", 34962),
            "WEIGHTS_0": self.add((w / w.sum(1, keepdims=True)).astype("f4"), "VEC4", 34962),
        }
        made = {
            "attributes": attributes,
            "indices": self.add(m.tri.ravel().astype(wide), "SCALAR", 34963),
            "material": material,
        }
        self.new.add(id(made))
        return made

    def image(self, uri):
        g = self.gltf
        g["images"].append({"mimeType": "image/ktx2", "uri": uri})
        texture = {"extensions": {"KHR_texture_basisu": {"source": len(g["images"]) - 1}}}
        if g.get("samplers"):
            texture["sampler"] = 0
        g["textures"].append(texture)
        return len(g["textures"]) - 1

    def material(self, name, stem, extras=None):
        stem = self.named(stem)
        relief = self.image(f"textures/{stem}_mr.ktx2")
        entry = {
            "doubleSided": True,
            "name": name,
            "normalTexture": {"index": self.image(f"textures/{stem}_normal.ktx2")},
            "occlusionTexture": {"index": relief},
            "pbrMetallicRoughness": {
                "baseColorTexture": {"index": self.image(f"textures/{stem}_color.ktx2")},
                "metallicRoughnessTexture": {"index": relief},
                "metallicFactor": 0,
                "roughnessFactor": 1,
            },
        }
        if extras:
            entry["extras"] = extras
        self.gltf["materials"].append(entry)
        return len(self.gltf["materials"]) - 1

    def tidy(self):
        """Leaves out the materials, textures and images that nothing uses any more."""
        g = self.gltf
        primitives = [q for mesh in g["meshes"] for q in mesh["primitives"]]
        used = sorted({q["material"] for q in primitives})
        g["materials"] = [g["materials"][i] for i in used]
        for q in primitives:
            q["material"] = used.index(q["material"])
        slots = []
        for m in g["materials"]:
            pbr = m.get("pbrMetallicRoughness", {})
            slots += [m[k] for k in ("normalTexture", "occlusionTexture", "emissiveTexture") if k in m]
            slots += [pbr[k] for k in ("baseColorTexture", "metallicRoughnessTexture") if k in pbr]
        used = sorted({slot["index"] for slot in slots})
        g["textures"] = [g["textures"][i] for i in used]
        for slot in slots:
            slot["index"] = used.index(slot["index"])
        sources = [t["extensions"]["KHR_texture_basisu"] for t in g["textures"]]
        used = sorted({source["source"] for source in sources})
        g["images"] = [g["images"][i] for i in used]
        for source in sources:
            source["source"] = used.index(source["source"])

    def write(self, path, ending):
        g = self.gltf
        # A mesh that no node shows goes too.
        kept = sorted({node["mesh"] for node in g["nodes"] if "mesh" in node})
        g["meshes"] = [g["meshes"][i] for i in kept]
        for node in g["nodes"]:
            if "mesh" in node:
                node["mesh"] = kept.index(node["mesh"])
        self.tidy()
        for mesh in g["meshes"]:
            for q in mesh["primitives"]:
                if id(q) not in self.new:
                    q["attributes"] = {k: self.carry(v) for k, v in q["attributes"].items()}
                    q["indices"] = self.carry(q["indices"])
        for clip in g["animations"]:
            for s in clip["samplers"]:
                s["input"], s["output"] = self.carry(s["input"]), self.carry(s["output"])
        g["accessors"], g["bufferViews"] = self.accessors, self.views
        g["buffers"] = [{"byteLength": len(self.data), "uri": path.with_suffix(".bin").name}]
        path.with_suffix(".bin").write_bytes(self.data)
        path.write_text(json.dumps(g, indent=1, ensure_ascii=False) + ending, encoding="utf-8")


# --- The clothes ------------------------------------------------------------------------------------------------------


def torn(P, tears, seed):
    """0 to 1 and over: how deep in a tear each point is."""
    ragged = 0.0075 * fractal(P, (9, 22, 9), 5, seed)
    uneven = np.clip(0.62 + 0.85 * fractal(P, 30, 3, seed + 1), 0.05, 1.3)
    deep = np.full(len(P), -9.0)
    for a, b, wide, claws in tears:
        a, b = np.array(a), np.array(b)
        side = np.cross(b - a, [0, 0, 1.0])
        side *= 0.034 / np.linalg.norm(side)
        for shift in (-1, 0, 1) if claws else (0,):
            p, q = a + side * shift, b + side * shift * 1.25
            # Little is asked of the depth, so that a cut follows the body round.
            flat = np.array([1, 1, 0.3])
            t = np.clip((((P - p) * flat) @ ((q - p) * flat)) / (((q - p) * flat) @ ((q - p) * flat)), 0, 1)
            taper = np.sin(np.clip(t * 0.9 + 0.08, 0, 1) * np.pi) ** 0.6 if claws else uneven
            away = np.linalg.norm((P - p - t[:, None] * (q - p)) * flat, axis=1)
            deep = np.maximum(deep, (wide * taper - away + ragged) / (0.35 * wide))
    return deep


def paint_cloth(P, base, base_soft, n_, seed, how):
    """Wool, linen and silk: the photograph tells them apart, by how light they are."""
    x, y, z = P.T
    n = len(P)
    big, mid, fine = fractal(P, 70, 4, seed), fractal(P, 18, 4, seed + 1), fractal(P, 3, 3, seed + 2)
    light = step(0.16, 0.30, base_soft.mean(1))  # The shirt, its cuffs and the tie.
    wool = np.clip(base / np.maximum(base_soft, 0.02), 0.5, 1.8) * [0.128, 0.128, 0.136]
    c = mix(wool, base * [1.22, 1.16, 0.98], light)
    if not how.get("suit"):  # What is not black keeps its colour, faded.
        c = mix(base, np.repeat(base.mean(1, keepdims=True), 3, 1), 0.30) * [0.92, 0.88, 0.80] + 0.012
    dyed = c * how.get("dye", [1.0, 1.0, 1.0])
    c = mix(dyed, c, light) if how.get("suit") else dyed  # Not the shirt under a suit.

    # The weave, creases, and where wear has rubbed it.
    weave = np.sin((x + y) / (0.55 * MM)) * np.sin((y - x + 2 * z) / (0.55 * MM))
    # Long folds that hang, and short ones across them where the cloth is pulled.
    crease = ridges(P + 0.012 * np.stack([big] * 3, 1), (46, 190, 46), 1, seed + 3) ** 4
    crease = np.maximum(crease, 0.6 * ridges(P, (120, 30, 120), 1, seed + 4) ** 5 * step(0.0, 0.5, big))
    if not how.get("suit"):  # They came with folds of their own, and light cloth shows less of its weave.
        weave, crease = 0.3 * weave, 0.25 * crease
    height = 0.03 * weave - 0.40 * crease * (1 - 0.5 * light) + 0.05 * fine
    c = c * (1 - 0.10 * crease[:, None]) * (1 + 0.10 * weave[:, None])
    worn = step(0.15, 0.7, big + 0.35 * fine)
    c = mix(c, [0.200, 0.195, 0.190], 0.16 * worn * (1 - light))
    rough = 0.86 + 0.06 * weave

    # Dust on what faces up, mud at the knees and the hems, damp mould.
    dust = step(0.25, 0.95, n_[:, 1] + 0.45 * mid)
    c = mix(c, [0.330, 0.310, 0.275], 0.30 * dust)
    mud = step(0.40, 0.08, y) + 0.9 * step(0.085, 0.04, np.abs(y - 0.52)) * step(-0.03, -0.09, z)
    mud = step(0.40, 0.80, mud * (0.70 + 0.7 * mid + 0.3 * fine))
    c = mix(c, [0.205, 0.150, 0.095], 0.72 * mud)
    height += 0.25 * mud * (0.6 + fine)
    mould = step(0.42, 0.62, fractal(P, 26, 5, seed + 5)) * (1 - mud)
    c = mix(c, [0.250, 0.265, 0.210], 0.20 * mould)

    # Blood: down the shirt from the mouth and the neck, round the tears, on the cuffs.
    down = np.clip((1.545 - y) / 0.33, 0, 1)
    chest = (
        step(1.0, 0.35, np.abs(x + 0.004) / (0.030 + 0.050 * np.sin(np.clip(down * 1.15, 0, 1) * np.pi) + 0.012))
        * step(0.0, -0.05, z)
        * (1 - down) ** 0.5
    )
    streak = fractal(P, (5, 95, 5), 3, seed + 6)
    gash = torn(P, how["tears"], seed + 9)
    round_tear = step(-2.6, 0.3, gash)
    cuff = step(0.415, 0.46, np.abs(x)) * step(1.20, 1.14, y)
    blood = step(0.55, 0.68, 0.86 * chest + 0.55 * streak + 0.16 * mid) * step(0, 0.02, down)
    blood = np.maximum(blood, step(0.62, 0.85, 0.85 * round_tear + 0.40 * mid + 0.25 * streak))
    blood = np.maximum(blood, 0.9 * step(0.35, 0.65, 0.65 * cuff + 0.5 * mid))
    blood = np.maximum(blood, step(0.66, 0.74, fractal(P, 42, 5, seed + 7)))
    red = mix(
        np.tile(np.array([0.165, 0.024, 0.019]), (n, 1)), [0.070, 0.016, 0.014], step(-0.4, 0.4, mid + 0.5 * fine)
    )
    c = mix(c, red, blood * (0.80 + 0.12 * light))
    rough = mix(rough, 0.60 + 0.12 * step(-0.2, 0.4, fine), blood)
    height += 0.06 * blood

    # The tears: a frayed edge that stands up, dead skin a step under it, and claws' cuts in that.
    hole, lip = step(0.0, 0.18, gash), step(-0.9, 0.0, gash) * (1 - step(0.0, 0.18, gash))
    thread = ridges(P, (1.0, 1.0, 1.0), 1, seed + 11)
    c = mix(c, [0.250, 0.225, 0.190], 0.55 * lip * thread)
    height += 0.45 * lip * (0.5 + thread) - 2.2 * hole
    under = mix(np.tile(np.array([0.385, 0.350, 0.270]), (n, 1)), [0.260, 0.150, 0.145], step(-0.3, 0.5, mid))
    cut_ = step(1.3, 2.1, gash + 0.7 * fine + 1.3 * mid)
    fibre = fractal(P, (3, 10, 3), 3, seed + 12)
    under = mix(
        under,
        mix(np.tile(np.array([0.310, 0.040, 0.034]), (n, 1)), [0.110, 0.012, 0.013], step(-0.3, 0.5, fibre)),
        cut_,
    )
    under = mix(under, [0.120, 0.025, 0.020], 0.65 * step(-0.1, 0.4, mid + 0.4 * fine) * (1 - cut_))
    under *= how.get("tone", [1.0, 1.0, 1.0])
    under *= (0.45 + 0.55 * step(0.0, 1.0, gash))[:, None]  # The cloth's shadow on it.
    c = mix(c, under, hole)
    height += hole * (0.35 * fibre - 0.7 * cut_)
    rough = mix(rough, mix(0.60, 0.30, cut_), hole)
    return np.clip(c, 0, 1), height, np.clip(rough, 0.05, 1)


def paint_mud(P, base, base_soft, n_, seed, how):
    """The shoes: their photograph, scuffed and muddy."""
    mid, fine = fractal(P, 18, 4, seed), fractal(P, 3, 3, seed + 1)
    mud = step(0.25, 0.65, step(0.075, 0.0, P[:, 1]) + 0.6 * mid + 0.3 * fine)
    scuff = step(0.35, 0.6, fractal(P, 6, 4, seed + 2))
    c = mix(mix(base * 0.8, [0.230, 0.205, 0.175], 0.45 * scuff), [0.190, 0.140, 0.090], 0.85 * mud)
    grain = np.clip(base / np.maximum(base_soft, 0.02), 0.5, 1.6).mean(1)
    return (
        np.clip(c, 0, 1),
        0.25 * grain + 0.5 * mud * (0.6 + fine) - 0.12 * scuff,
        np.clip(mix(0.48 + 0.2 * scuff, 0.88, mud), 0.05, 1),
    )


def hairy(P, how, seed):
    """How much hair grows at each place of the head, the butler's: 0 on the face and where it has fallen out."""
    x, y, z = P.T
    around = np.degrees(np.arctan2(np.abs(x), -(z + 0.05)))  # 0 in front, 180 behind.
    line = np.interp(
        around, [0, 30, 48, 66, 84, 112, 128, 150, 180], [1.716, 1.712, 1.700, 1.658, 1.668, 1.664, 1.612, 1.580, 1.572]
    )
    uneven = fractal(P, 9, 3, seed)
    grows = step(-0.003, 0.006, y - line + 0.004 * uneven)
    for at, wide in how["bare"]:
        far = np.linalg.norm(P - np.array(at), axis=1)
        grows = grows * step(0.72, 1.05, far / wide + 0.28 * uneven)
    return grows


def paint_scalp(P, c, height, how, seed):
    """The roots, dark and in rows, and the sore skin where they are gone."""
    grows = hairy(P, how, seed)
    above = step(1.60, 1.69, P[:, 1])
    bare = above * (1 - grows) * np.max([step(1.35, 0.9, np.linalg.norm(P - np.array(at), axis=1) / wide)
                                         for at, wide in how["bare"]], 0)  # fmt: skip
    sore = step(0.0, 0.5, fractal(P, 11, 3, seed + 1))
    c = mix(c, [0.330, 0.170, 0.140], 0.55 * bare * sore)
    c = mix(c, [0.120, 0.030, 0.026], 0.80 * bare * step(0.42, 0.62, fractal(P, 7, 4, seed + 2)))
    stubble = step(0.25, 0.60, noise(P, 1.1, seed + 3)) * bare
    rows = 0.70 + 0.30 * step(-0.2, 0.4, fractal(P, (2.2, 14, 14), 2, seed + 4))
    c = mix(c, np.array(how["colour"]) * 0.75, np.clip(0.93 * grows * rows + 0.55 * stubble, 0, 1))
    return c, height + 0.12 * grows * rows - 0.25 * bare * sore


KINDS = 8  # The texture's columns: five thick locks, two thin ones, and single hairs.


def paint_locks(size, seed, colour):
    """A column for each kind of lock, its roots at the top: strands that cling together towards a ragged end. Their
    colour, and which way each faces, so that no two shine alike."""
    rng = np.random.default_rng(seed)
    wide = size // KINDS
    t = (np.arange(size) + 0.5) / size
    alpha, shade, tilt = (np.zeros((size, size)) for _ in range(3))
    columns = np.arange(wide) + 0.5
    for kind in range(KINDS):
        a, b, n = (np.zeros((size, wide)) for _ in range(3))
        strands = [230, 210, 190, 200, 170, 90, 70, 22][kind]
        tufts = rng.uniform(-0.62, 0.62, rng.integers(3, 6))  # What the lock splits into, and where each ends.
        ends = rng.uniform(0.80, 1.0, len(tufts))
        for _ in range(strands):
            tuft = rng.integers(len(tufts))
            start = rng.uniform(-0.90, 0.90)
            goal = tufts[tuft] + rng.normal(0, 0.05 if kind < 7 else 0.4)
            cling = step(0.10, 0.85, t) * (1.0 if kind < 7 else 0.5)
            sway = 0.05 * np.sin(t * rng.uniform(4, 11) + rng.uniform(0, 7)) * rng.uniform(0.2, 1)
            place = (np.clip(start * (1 - cling) + goal * cling + sway, -0.94, 0.94) * 0.5 + 0.5) * wide
            end = ends[tuft] * rng.uniform(0.72, 1.0) if rng.random() < 0.8 else rng.uniform(0.3, 0.9)
            thick = rng.uniform(0.7, 1.7) * size / 2048 * (1.25 - 0.75 * t / end)
            there = np.clip(1.4 + thick[:, None] - np.abs(columns - place[:, None]), 0, 1)
            there *= step(end, end - 0.06, t)[:, None]
            light, turned = rng.uniform(0.55, 1.45), rng.normal(0, 0.35)
            over = there > 0.35
            b = np.where(over, light, b)
            n = np.where(over, turned + 0.35 * np.clip((columns - place[:, None]) / (1 + thick[:, None]), -1, 1), n)
            a = np.maximum(a, there)
        alpha[:, kind * wide : (kind + 1) * wide] = a
        shade[:, kind * wide : (kind + 1) * wide] = np.where(b > 0, b, 0.8)
        tilt[:, kind * wide : (kind + 1) * wide] = n
    v, u = np.mgrid[0:size, 0:size] / size
    P = np.stack([u.ravel() * 0.25, v.ravel() * 0.35, np.zeros(size * size)], 1)
    dust, blood = fractal(P, (7, 24, 7), 4, seed + 2), fractal(P, (22, 50, 22), 3, seed + 4)
    c = np.array(colour) * shade.reshape(-1, 1)
    c = mix(c, [0.235, 0.210, 0.170], 0.30 * step(0.05, 0.75, dust))
    c = mix(c, [0.070, 0.014, 0.012], 0.85 * step(0.32, 0.46, blood) * step(0.25, 0.45, v.ravel()))
    normal = np.dstack([np.sin(tilt), np.zeros_like(tilt), np.cos(tilt)])
    return np.dstack([np.clip(c, 0.008, 1).reshape(size, size, 3), alpha]), normal


def paint_hair(photo, seed, how):
    """Matted, dusty and thin: it hangs together in strands, which part over the scalp and are gone in places."""
    h, w = photo.shape[:2]
    v, u = np.mgrid[0:h, 0:w]
    P = np.stack([u.ravel() / w, v.ravel() / h, np.zeros(h * w)], 1) * 0.30  # As if it were 30 cm wide.
    lock = fractal(P + 0.012 * fractal(P, 30, 2, seed)[:, None] * [1, 0, 0], (5, 60, 5), 3, seed + 1)
    mid, thread = fractal(P, 24, 4, seed + 2), fractal(P, (0.8, 24, 1), 2, seed + 3)
    c = photo[..., :3].reshape(-1, 3)
    c = mix(c, np.repeat(c.mean(1, keepdims=True), 3, 1), 0.45) * how.get("dyed", [0.95, 0.84, 0.70])
    c = c * (0.80 + 0.35 * np.clip(lock + 0.5 * thread, -0.6, 0.8))[:, None]
    c = mix(c, [0.270, 0.245, 0.200], 0.35 * step(0.1, 0.7, mid + 0.4 * thread))
    c = mix(c, [0.085, 0.022, 0.018], 0.85 * step(0.28, 0.40, fractal(P, 60, 4, seed + 4) + 0.2 * thread))
    gone = step(0.20, 0.36, fractal(P, 44, 3, seed + 5) + 0.22 * thread + 0.10 * lock)
    part = step(-0.62, -0.75, lock + 0.35 * thread)
    a = photo[..., 3] * (1 - np.maximum(gone, part)).reshape(h, w)
    return np.dstack([np.clip(c, 0.01, 1).reshape(h, w, 3), a])


# --- All together -----------------------------------------------------------------------------------------------------

work = None  # What the painting processes, which are forked, find here.


def paint_part(i):
    return work(i)


def painted(how, count):
    """how(which) for all texels, on every core."""
    global work
    work = how
    parts = np.array_split(np.arange(count), 32)
    with multiprocessing.get_context("fork").Pool() as pool:
        return [np.concatenate(x) for x in zip(*pool.map(paint_part, parts))]


def original(path):
    # The path is always behind the commit and a colon, so it is never an option of git's; and no shell reads it.
    shown = f"{SOURCE}:{path}"
    return subprocess.run(["git", "show", shown], cwd=ROOT, check=True, capture_output=True).stdout  # NOSONAR


def tuck(m):
    """Each cap a little smaller than its hole, and stiff, so that no pose draws it out through the cloth."""
    w = m.weld()
    edges = np.concatenate([w[m.tri[:, [0, 1]]], w[m.tri[:, [1, 2]]]])
    count = w.max() + 1
    _, cap = connected_components(coo_matrix((np.ones(len(edges)), edges.T), (count, count)), directed=False)
    cap = cap[w]
    dense = np.zeros((len(w), 256))
    for c in range(4):
        np.add.at(dense, (np.arange(len(w)), m.jt[:, c]), m.wt[:, c])
    for one in range(cap.max() + 1):
        k = cap == one
        middle = m.pos[k].mean(0)
        m.pos[k] = middle + (m.pos[k] - middle) * 0.94
        dense[k] = dense[k].mean(0)
    m.jt = np.argsort(-dense, 1)[:, :4]
    m.wt = np.take_along_axis(dense, m.jt, 1)
    return [np.flatnonzero(cap == one) for one in range(cap.max() + 1)]


class Look:
    def __init__(self, who, size, tool, scratch, draft, only):
        self.only = (
            {"head": ("head",), "hands": ("hands", "skin"), "clothes": ("cloth", "shoes")}.get(only) if draft else None
        )
        self.who, self.size, self.tool, self.scratch, self.draft = who, size, tool, scratch, draft
        self.one = who.removesuffix("_b")  # Whose body it is.
        self.mark = who[len(self.one) :]
        self.folder = f"{CHARACTERS}/{self.one}"
        text = original(f"{self.folder}/{self.one}.gltf").decode()
        self.ending = text[len(text.rstrip()) :]
        g = json.loads(text)
        # What make_dead_clips.py added is made again by it, after this.
        g["animations"] = [c for c in g["animations"] if c.get("extras", {}).get("by") != CLIPS_BY]
        self.w = Writer(g, original(f"{self.folder}/{g['buffers'][0]['uri']}"))
        self.g = g
        self.how = WHO[who]
        self.seed = self.how.get("seed", 0)
        self.named = lambda stem: stem if stem in SHARED else stem + self.mark
        self.w.named = self.named
        self.joints = [g["nodes"][i]["name"] for i in g["skins"][0]["joints"]]
        self.jaw = len(self.joints)
        self.encoding, self.made, self.fleshed = [], set(), {}
        self.kept = {}  # So that no other primitive takes the id of one.
        self.pool = ThreadPoolExecutor(2)

    # Reading.

    def read(self, index):
        a = self.g["accessors"][index]
        v = self.g["bufferViews"][a["bufferView"]]
        kind = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]]
        wide = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
        assert "byteStride" not in v
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(self.w.old, kind, a["count"] * wide, start).reshape(-1, wide)

    def mesh(self, q):
        if id(q) in self.fleshed:  # What flesh() made of it.
            m = self.fleshed[id(q)]
            return Mesh(*(getattr(m, k).copy() for k in ("pos", "nrm", "uv", "jt", "wt", "tri")))
        a = q["attributes"]
        places = [self.read(a[k]).astype(float) for k in ("POSITION", "NORMAL", "TEXCOORD_0")]
        tri = self.read(q["indices"]).reshape(-1, 3).astype(int)
        return Mesh(*places, self.read(a["JOINTS_0"]).astype(int), self.read(a["WEIGHTS_0"]).astype(float), tri)

    def primitives(self, part):
        """The nodes whose names hold it, with their primitives."""
        for node in self.g["nodes"]:
            if "mesh" in node and part in node["name"]:
                primitives = self.g["meshes"][node["mesh"]]["primitives"]
                for i, q in enumerate(primitives):
                    yield node, primitives, i, q, self.g["materials"][q["material"]]["name"]

    def picture(self, name, mode="RGB"):
        source, out = self.scratch / f"{name}.ktx2", self.scratch / f"{name}.png"
        source.write_bytes(original(f"{self.folder}/textures/{name}.ktx2"))
        subprocess.run([self.tool, "unpack", source, out], check=True, capture_output=True)
        return np.asarray(Image.open(out).convert(mode)).astype(float) / 255

    # Writing.

    def keep(self, name, use, image):
        stem = (
            name.removesuffix(f"_{name.split('_')[-1]}")
            if name not in ("dead_hair", "dead_braid", "dead_eye")
            else name
        )
        if self.mark and stem in SHARED:
            return
        name = self.named(stem) + name[len(stem) :]
        source = (self.draft or self.scratch) / f"{name}.png"
        picture = Image.fromarray(np.round(np.clip(image, 0, 1) * 255).astype(np.uint8))
        if use == "data" or (
            self.mark and name.startswith("head") and use == "normal"
        ):  # Roughness and occlusion are seen the least: half the size.
            picture = picture.resize((picture.width // 2, picture.height // 2), Image.Resampling.BOX)
        picture.save(source)
        out = ROOT / self.folder / "textures" / f"{name}.ktx2"
        self.made.add(out.name)
        if self.draft:
            return
        command = [self.tool, use, source, out]
        self.encoding.append(self.pool.submit(subprocess.run, command, check=True, capture_output=True))

    def texels(self, stem, uv, tri, values, size):
        if (self.only and stem not in self.only) or (self.mark and stem in SHARED):  # Nothing of it is painted.
            return np.zeros((size[1], size[0], values.shape[1])), np.zeros((size[1], size[0]), bool)
        return raster(uv, tri, values, size)

    def textures(self, stem, maps, hit, how, relief=None):
        """Paints what "how" says at every texel that is used, and writes the three maps."""
        if (self.only and stem not in self.only) or (self.mark and stem in SHARED):
            return
        colour, height, rough = painted(how, int(hit.sum()))
        h, w = hit.shape
        c, d, r = np.zeros((h, w, 3)), np.zeros((h, w)), np.zeros((h, w))
        c[hit], d[hit], r[hit] = colour, height, rough
        deep = spread(d[..., None], hit)[..., 0]
        cavity = np.clip(1 + (deep - nd.gaussian_filter(deep, w / 512)) * 1.4, 0.45, 1)  # Dark in what is deep.
        self.keep(f"{stem}_color", "color", spread(c, hit) * (0.55 + 0.45 * cavity[..., None]))
        normal = normal_map(d, maps[..., 3:6], hit)
        if relief is not None:  # The folds that the cloth came with, under what is made here.
            folds = (
                np.asarray(Image.fromarray(np.uint8(relief * 255)).resize((w, h), Image.Resampling.BICUBIC)) / 127.5 - 1
            )
            normal[..., :2] = normal[..., :2] / normal[..., 2:] + folds[..., :2] / np.maximum(folds[..., 2:], 0.3)
            normal[..., 2] = 1
            normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
        self.keep(f"{stem}_normal", "normal", normal * 0.5 + 0.5)
        self.keep(f"{stem}_mr", "data", np.stack([cavity, spread(r[..., None], hit)[..., 0], np.zeros((h, w))], -1))

    def photograph(self, name, uv, blur):
        photo = self.picture(name)
        soft = np.stack([nd.gaussian_filter(photo[..., c], blur) for c in range(3)], -1)
        return sample(photo, uv), sample(soft, uv)

    # The parts.

    def find_limbs(self):
        """The arms and the legs, with the bones that bend them."""
        binds = self.read(self.g["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4)
        at = {name: np.linalg.inv(b.T.astype(float))[:3, 3] for name, b in zip(self.joints, binds)}
        scale = at["pelvis"][1] / 0.963
        for one in "lr":
            thumb = at[f"index_01_{one}"] - at[f"pinky_01_{one}"]
            bones = [f"{bone}_{one}" for bone in ("upperarm", "lowerarm", "hand")]
            yield arm, Limb(*(at[b] for b in bones), thumb, scale), *(self.joints.index(b) for b in bones[:2])
            bones = [f"{bone}_{one}" for bone in ("thigh", "calf", "foot")]
            side = np.array([-1.0 if at[bones[0]][0] < 0 else 1.0, 0, 0])
            yield leg, Limb(*(at[b] for b in bones), side, scale), *(self.joints.index(b) for b in bones[:2])

    def one_mesh(self, found):
        """Several as one, and which each triangle is of."""
        start = np.cumsum([0] + [len(m.pos) for m in found])
        whole = Mesh(
            *(np.concatenate([getattr(m, k) for m in found]) for k in ("pos", "nrm", "uv", "jt", "wt")),
            np.concatenate([m.tri + at for m, at in zip(found, start)]),
        )
        return whole, np.concatenate([np.full(len(m.tri), i) for i, m in enumerate(found)])

    def pieces(self, whole, whose, count):
        for i in range(count):
            tri = whole.tri[whose == i]
            used, new = np.unique(tri, return_inverse=True)
            yield Mesh(*(getattr(whole, k)[used] for k in ("pos", "nrm", "uv", "jt", "wt")), new.reshape(-1, 3))

    def bend(self, m, loose=False):
        """The joints' weights. Cloth (loose) turns over a longer way: it folds where a bone has an edge."""
        for kind, limb, upper, lower in self.limbs:
            if kind is arm:  # The elbow's tip is the forearm's bone.
                tip, inside = ((-0.042, 0.010), (-0.030, 0.030)) if loose else ((-0.038, 0.000), (-0.022, 0.024))
            else:  # The kneecap stays at the thigh's end.
                tip, inside = ((-0.045, 0.070), (-0.055, 0.050)) if loose else ((-0.018, 0.056), (-0.038, 0.038))
            bent(limb, m, upper, lower, tip, inside)

    def under_cloth(self, pos):
        """Which points of the living body the clothes cover, how far each is from what they leave bare, and how far it
        is pulled in for that. The same for a point on both sides of a cut between two meshes."""
        scale = self.limbs[0][1].scale

        def covers(at):
            gap, near = cloth.query(at)
            above = ((cloth.data[near] - at) * self.living_normal(at)).sum(1)
            # Or as good as in it: such skin comes through at the first move.
            return ((gap < 0.075 * scale) & (above > 0.45 * gap)) | (gap < 0.008 * scale)

        if not hasattr(self, "cloth"):
            pieces = [self.mesh(q) for _, _, _, q, stuff in self.primitives(self.how["cloth"]) if stuff != "Stump"]
            whole, _ = self.one_mesh(pieces)
            self.bend(whole, loose=True)
            shares = np.array([[i, j, 6 - i - j] for i in range(7) for j in range(7 - i)]) / 6
            cloth = cKDTree(np.einsum("kc,tcx->tkx", shares, whole.pos[whole.tri]).reshape(-1, 3))
            living = self.whole[0].data
            self.cloth = cloth, cKDTree(whole.pos), dense(whole), cKDTree(living[~covers(living)])
        cloth, _, _, bare = self.cloth
        covered, deep = covers(pos), bare.query(pos)[0]
        return covered, deep, covered * 6.0 * step(0.004, 0.040, deep) * scale

    def follow(self, m, share):
        """Moves the points as the clothes near them do, by their share."""
        _, tree, weights, _ = self.cloth
        d, near = tree.query(m.pos, k=4)
        k = 1 / np.maximum(d, 1e-5)
        theirs = (weights[near] * (k / k.sum(1, keepdims=True))[..., None]).sum(1)
        four(m, dense(m) * (1 - share[:, None]) + theirs * share[:, None])

    def bare_parts(self):
        return [one for one in self.primitives(".body.") if one[4] != "Stump" and "body.head" not in one[0]["name"]]

    def flesh(self):
        """The bare body: finer, with bones and sinews under its skin, joints that bend, and nothing under the cloth."""
        self.limbs = list(self.find_limbs())
        self.living_normal(np.zeros((1, 3)))  # While its meshes are as they came.
        found = [(q, self.mesh(q)) for _, _, _, q, _ in self.bare_parts()]
        head = self.mesh(next(self.primitives("body.head"))[3])
        for (_, m), (node, *_) in zip(found, self.bare_parts()):
            if "body.torso" in node["name"]:
                filled(m, head)
        whole, whose = self.one_mesh([m for _, m in found])
        whole.nrm = self.living_normal(whole.pos)
        at_head = cKDTree(np.unique(head.pos.round(5), axis=0))
        limbs = self.limbs
        scale = limbs[0][1].scale
        wrist = [
            (limb.hinge + limb.below * (limb.long - 0.012) * scale, limb) for kind, limb, _, _ in limbs if kind is arm
        ]
        for longest in (17.0, 11.5, 9.0):
            fixed = at_head.query(whole.pos)[0] < 1e-4
            for end, limb in wrist:  # The hands are fine enough.
                fixed |= ((whole.pos - end) @ limb.below > 0) & (np.linalg.norm(whole.pos - end, axis=1) < 0.3 * scale)
            # Finest at the elbows and knees; the trunk's bones need it too, the length of a thigh does not.
            joint = np.min([np.linalg.norm(whole.pos - limb.hinge, axis=1) for _, limb, _, _ in limbs], 0)
            his = self.as_his(whole.pos)
            fine = (joint < 0.085 * scale) | ((his[:, 1] > 0.98) & (np.abs(his[:, 0]) < 0.17) & (longest > 10))
            fine |= longest > 15
            long = lambda a, b: np.linalg.norm(whole.pos[a] - whole.pos[b], axis=1) > longest * MM * scale
            whole, _ = subdivide(whole, {}, lambda a, b: long(a, b) & ~(fixed[a] & fixed[b]) & (fine[a] | fine[b]))
            whose = whose[whole.whose]
            whole.nrm /= np.maximum(np.linalg.norm(whole.nrm, axis=1, keepdims=True), 1e-9)

        rest = whole.pos.copy()
        d = np.zeros(len(rest))
        for kind, limb, _, _ in limbs:
            place = limb.place(rest)
            near = (
                step(0.20, 0.15, place[2]) * step(-0.30, -0.24, place[0]) * step(limb.long + 0.03, limb.long, place[0])
            )
            near = near * (np.sign(rest[:, 0]) == np.sign(limb.hinge[0]))
            d += kind(place, limb.long) * near
        his = self.as_his(rest)
        d += 3.2 * along(his, (0.024, 1.446, -0.080), (0.150, 1.452, -0.050), 0.0075)  # The collarbones.
        d -= 3.6 * along(his, (0.040, 1.468, -0.055), (0.130, 1.474, -0.030), 0.012)
        d -= 2.6 * along(his, (0.040, 1.425, -0.095), (0.120, 1.428, -0.080), 0.011)
        front = step(-0.02, -0.06, his[:, 2])
        for k in range(6):  # The ribs, and the hollow under them.
            y = 1.355 - 0.030 * k
            d += 1.6 * front * along(his, (0.030, y - 0.012, -0.125), (0.150, y + 0.022, -0.050), 0.0085)
        belly = np.exp(-(((his[:, 1] - 1.10) / 0.055) ** 2) - (his[:, 0] / 0.085) ** 2) * front
        d -= 9.0 * belly
        d += 3.5 * along(his, (0.105, 1.030, -0.105), (0.140, 1.050, -0.055), 0.014)  # The hips' edge.
        d *= step(0.0, 0.035, at_head.query(rest)[0])
        d = np.where(d > 0, d, d * 1.15) * scale

        # What the cloth covers: gone where it is far under it, and pulled in at its edge.
        living = whole.nrm.copy()
        covered, deep, pulled = self.under_cloth(rest)
        gone = covered & (deep > np.where(his[:, 1] > 1.10, 0.090, 0.055) * scale)
        d = np.where(covered, np.minimum(d, 0), d)
        whole.pos = rest + living * ((d - pulled) * MM)[:, None]
        keep = ~gone[whole.tri].all(1)
        normal = whole.normals(whole.weld())
        k = step(0.0, 0.02, at_head.query(rest)[0])[:, None]
        whole.nrm = whole.nrm * (1 - k) + normal * k
        whole.nrm /= np.maximum(np.linalg.norm(whole.nrm, axis=1, keepdims=True), 1e-9)
        self.bend(whole)
        self.follow(whole, covered * step(0.0, 0.012, deep))
        at = np.flatnonzero(at_head.query(rest)[0] < 1e-4)
        self.neck = rest[at], whole.pos[at], dense(whole)[at], whole.nrm[at]
        keep[np.unique(whose, return_index=True)[1]] = True  # Each part keeps a triangle, to stay a part.
        whole.tri, whose = whole.tri[keep], whose[keep]
        for (q, _), m in zip(found, self.pieces(whole, whose, len(found))):
            self.fleshed[id(q)], self.kept[id(q)] = m, q
        return len(whole.tri)

    def fitted(self, q):
        """The head's mesh, and where each of its points is on the butler, whose texture layout everyone has."""
        m = self.mesh(q)
        if self.one == "butler":
            return m, m.pos.copy()
        his = self.butler()
        d, near = cKDTree(his.uv).query(m.uv, k=3)
        k = 1 / np.maximum(d, 1e-7) ** 2
        his = (his.pos[near] * (k / k.sum(1, keepdims=True))[..., None]).sum(1)
        # Below the end of the butler's neck: as far below as on one's own.
        off = step(0.002, 0.008, d[:, 0])
        low = (his[:, 1] < 1.54) & (off == 0)
        a, b = his[low], m.pos[low]
        size = np.sqrt(((b - b.mean(0)) ** 2).sum() / ((a - a.mean(0)) ** 2).sum())
        off = (off * (his[:, 1] < 1.54))[:, None]
        return m, his * (1 - off) + ((m.pos - b.mean(0)) / size + a.mean(0)) * off

    def butler(self):
        him = Look("butler", self.size, self.tool, self.scratch, self.draft, None)
        return him.mesh(next(him.primitives("body.head"))[3])

    def head(self):
        how = self.how
        node, primitives, _, q, _ = next(self.primitives("body.head"))
        m, canon = self.fitted(q)
        m.nrm = m.normals(m.weld())

        def fit(k):
            """From the butler's places to one's own, an axis at a time, as these points tell."""
            lines = [np.polyfit(canon[k, a], m.pos[k, a], 1) for a in range(3)]
            slope, start = np.array(lines).T
            return lambda p: np.asarray(p) * slope + start

        def even(k):
            """The same, one size for all three axes."""
            a, b = canon[k], m.pos[k]
            size = np.sqrt(((b - b.mean(0)) ** 2).sum() / ((a - a.mean(0)) ** 2).sum())
            return size, b.mean(0) - a.mean(0) * size

        x, y, z = canon.T
        own = fit(np.abs(z) < 1)
        own_mouth = fit((np.abs(y - LIP_Y) < 0.035) & (z < -0.075))
        scale = even(np.abs(z) < 1)[0]
        self.size_of_body, self.start_of_body = even(y < 1.54)
        self.flesh()
        for longest, back, low, high in ((5.0, -0.060, 1.525, 1.70), (3.6, -0.095, 1.545, 1.672)):

            def wanted(a, b):
                middle = (canon[a] + canon[b]) / 2
                long = np.linalg.norm(canon[a] - canon[b], axis=1)
                here = (middle[:, 2] < back) & (middle[:, 1] > low) & (middle[:, 1] < high)
                return (long > longest * MM) & here

            m, more = subdivide(m, {"canon": canon}, wanted)
            canon = more["canon"]
            m.nrm = m.normals(m.weld())
        if "cheek" in how:  # Finer where it is torn.
            for longest in (2.6, 1.6):
                close = lambda a: blob(canon[a], CHEEK * [how["cheek"], 1, 1], (0.022, 0.018, 0.024), False) > 0.30
                m, more = subdivide(
                    m,
                    {"canon": canon},
                    lambda a, b: (np.linalg.norm(canon[a] - canon[b], axis=1) > longest * MM) & close(a) & close(b),
                )
                canon = more["canon"]
                m.nrm = m.normals(m.weld())
        canon_uv, name, w, living = m.uv.copy(), islands(m.uv), m.weld(), m.pos.copy()
        skin, cavity, sock = np.isin(name, ["skin", "neck"]), name == "cavity", np.isin(name, ["socket_l", "socket_r"])
        moved = np.where(skin[:, None], sculpt(canon, m.nrm, how), 0)
        moved[sock] = eyes_back(canon[sock])
        moved += lips(m, canon, canon_uv, skin, cavity)
        # Where the neck goes on in the body's own mesh, it stays.
        if "torso" in how.get("bare", ()):
            chest = next(self.mesh(q) for _, _, _, q, stuff in self.primitives("body.torso") if stuff != "Stump")
            on = cKDTree(np.unique(chest.pos.round(5), axis=0)).query(living)[0] < 1e-4
            if on.any():
                moved *= step(0.0, 0.030, cKDTree(living[on]).query(living)[0])[:, None]
        # One place for a point on both sides of a seam.
        total, count = np.zeros((w.max() + 1, 3)), np.zeros(w.max() + 1)
        first = np.where(skin, 1.0, 1e-6)
        np.add.at(total, w, moved * first[:, None])
        np.add.at(count, w, first)
        moved = (total / count[:, None])[w]
        if "torso" in how.get("bare", ()):  # Under the collar: pulled in, and gone further down.
            covered, deep, pulled = self.under_cloth(living)
            covered &= skin
            moved -= self.living_normal(living) * (covered * pulled * MM)[:, None] / scale
            self.follow(m, covered * step(0.0, 0.012, deep))
            # One neck: what both meshes have is where the body has it, and what is near goes along.
            was, now, theirs, _ = self.neck
            far, at = cKDTree(was).query(living)
            k = (skin * step(0.015, 0.0, far))[:, None]
            moved += ((now - was)[at] / scale - moved[cKDTree(living).query(was)[1]][at]) * k
            four(m, dense(m) * (1 - k) + theirs[at] * k)
            m.tri = m.tri[~(covered & (deep > 0.090 * scale))[m.tri].all(1)]
        # The mouth's lining is made smaller, away from the hollow cheeks.
        seam = np.isin(w, np.unique(w[skin]))
        inner, at = cavity & ~seam, canon + moved
        small = step(0.001, 0.010, cKDTree(at[cavity & seam]).query(at[inner])[0])[:, None]
        moved[inner] += small * ((np.array([0, 1.578, -0.088]) - at[inner]) * [0.22, 0.10, 0.12] + [0, 0, 3.5 * MM])
        m.pos = living + moved * scale
        m.nrm = m.normals(w)
        if "torso" in how.get("bare", ()) and on.any():
            m.nrm[on] = self.neck[3][cKDTree(self.neck[0]).query(living[on])[1]]
        self.moved, self.scale = (cKDTree(living), m.pos - living), scale
        if "cheek" in how:
            at = canon * [how["cheek"], 1, 1]
            hole = blob(at, CHEEK, (0.019, 0.0125, 0.024), False) + 0.20 * fractal(canon, 7, 3, 61)
            open_ = np.where(cavity, blob(at, CHEEK, (0.040, 0.022, 0.040), False) > 0.30, hole > 0.60)
            m.tri = m.tri[~open_[m.tri].all(1)]
        binds = self.read(self.g["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4)
        self.nape = [np.linalg.inv(binds[self.joints.index(b)].T.astype(float))[1, 3] for b in ("head", "neck_01")]
        self.crown = m.pos, m.nrm, canon, m.tri, skin
        self.with_jaw(m, canon, canon_uv, name, w, own(HINGE))

        uv = layout(canon_uv, name)
        code = np.select([name == "skin", name == "neck", cavity], [0, 1, 2], 3)
        maps, hit = self.texels("head", uv, m.tri, np.c_[canon, m.pos, canon_uv, code], (self.size, self.size))
        at = maps[hit].astype(float)
        base, soft = self.photograph(how["skin"], at[:, 6:8], 7)
        box, kind = (canon.min(0), canon.max(0)), np.round(at[:, 8]).astype(int)
        self.textures(
            "head", maps, hit, lambda i: paint_skin(at[i, :3], base[i], soft[i], kind[i], 7 + self.seed, box, how)
        )
        m.uv = uv
        label = self.who.capitalize()
        made = [self.w.primitive(m, self.w.material(f"{label}.head", "head", {"shading": "skin", "scatter": 0.003}))]

        p, u, tri, lower = mouth(np.random.default_rng(3 + list(WHO).index(self.one) + self.seed))
        joints, weights = np.zeros((len(p), 4), int), np.tile([1.0, 0, 0, 0], (len(p), 1))
        joints[:, 0] = np.where(lower, self.jaw, self.joints.index("head"))
        teeth = Mesh(own_mouth(p), None, u, joints, weights, tri)
        teeth.nrm = teeth.normals(teeth.weld())
        made.append(self.w.primitive(teeth, self.w.material(f"{label}.mouth", "mouth")))
        self.g["meshes"][node["mesh"]]["primitives"] = made
        if self.only and "head" not in self.only:
            return len(m.tri), len(tri)
        c, n, r = paint_mouth(self.size // 2, 11)
        self.keep("mouth_color", "color", c)
        self.keep("mouth_normal", "normal", n * 0.5 + 0.5)
        self.keep("mouth_mr", "data", np.stack([np.ones_like(r), r, np.zeros_like(r)], -1))
        return len(m.tri), len(tri)

    def living_normal(self, places):
        """The living body's normals, over the cuts between its meshes."""
        if not hasattr(self, "whole"):
            body = [self.mesh(q) for _, _, _, q, stuff in self.primitives(".body.") if stuff != "Stump"]
            start = np.cumsum([0] + [len(one.pos) for one in body])
            whole = Mesh(
                np.concatenate([one.pos for one in body]),
                None,
                None,
                None,
                None,
                np.concatenate([one.tri + at for one, at in zip(body, start)]),
            )
            self.whole = cKDTree(whole.pos), whole.normals(whole.weld())
        tree, normals = self.whole
        return normals[tree.query(places)[1]]

    def as_his(self, p):
        """A place on one's body as the butler's."""
        return (p - self.start_of_body) / self.size_of_body

    def with_jaw(self, m, canon, uv, name, w, hinge):
        """The jaw: a bone that turns before the ear, and what goes with it."""
        x, y, z = canon.T
        skin, cavity = np.isin(name, ["skin", "neck"]), name == "cavity"
        line = np.interp(z, [-0.145, -0.110, -0.030], [LIP_Y, LIP_Y - 0.001, 1.590])  # What is under it goes with it.
        k = (
            step(0.007, -0.007, y - line)
            * step(1.505, 1.533, y + 0.25 * np.maximum(z + 0.115, 0))
            * step(-0.018, -0.045, z)
        )
        near = np.exp(-((np.abs(x) / 0.030) ** 6)) * step(-0.112, -0.128, z)
        k = np.where(name == "skin", k + ((uv[:, 0] > 0.9085) * step(1.500, 1.53, y) - k) * near, k)
        k[~skin] = 0
        # The lining, between the two lips.
        value, fixed = np.zeros(w.max() + 1), np.zeros(w.max() + 1, bool)
        value[w[cavity]] = step(0.004, -0.004, y[cavity] - LIP_Y)
        value[w[skin]], fixed[w[skin]] = k[skin], True
        a, b = w[np.r_[m.tri[:, 0], m.tri[:, 1], m.tri[:, 2]]], w[np.r_[m.tri[:, 1], m.tri[:, 2], m.tri[:, 0]]]
        for _ in range(25):
            total = np.bincount(a, value[b], len(value)) / np.maximum(np.bincount(a, minlength=len(value)), 1)
            value = np.where(fixed, value, total)
        k = value[w]
        dense = np.zeros((len(canon), self.jaw + 1))
        for c in range(4):
            np.add.at(dense, (np.arange(len(canon)), m.jt[:, c]), m.wt[:, c])
        dense *= (1 - k)[:, None]
        dense[:, self.jaw] = k
        m.jt = np.argsort(-dense, 1)[:, :4]
        m.wt = np.take_along_axis(dense, m.jt, 1)
        m.wt /= m.wt.sum(1, keepdims=True)

        # The bone itself, under the head's.
        skeleton = self.g["skins"][0]
        binds = self.read(skeleton["inverseBindMatrices"]).reshape(-1, 4, 4)
        head = self.joints.index("head")
        at = (binds[head].T @ np.r_[hinge, 1])[:3]
        placed = np.eye(4)
        placed[:3, 3] = -at
        self.g["nodes"].append({"name": "jaw", "translation": at.round(6).tolist()})
        self.g["nodes"][skeleton["joints"][head]].setdefault("children", []).append(len(self.g["nodes"]) - 1)
        skeleton["joints"].append(len(self.g["nodes"]) - 1)
        binds = np.concatenate([binds, (placed @ binds[head].T).T[None].astype("f4")])
        self.binds = binds  # hair() adds its own to them, and writes them.

    def eyes(self):
        for _, primitives, i, q, _ in self.primitives("low-poly"):
            m = self.mesh(q)
            if "blind" in self.how:  # At -x is one's left, as they face -z.
                m.tri = m.tri[m.pos[m.tri][:, :, 0].mean(1) * self.how["blind"] < 0]
            m.pos = m.pos + [0, 0, BACK * self.scale + 0.3 * MM]
            colour = self.g["materials"][q["material"]]["pbrMetallicRoughness"]["baseColorTexture"]
            colour["index"] = self.w.image("textures/dead_eye.ktx2")
            primitives[i] = self.w.primitive(m, q["material"])
        self.keep("dead_eye", "color", paint_eye(self.picture("brown_eye"), 5))
        for _, primitives, i, q, _ in self.primitives("eyebrow"):  # They go where the brow went.
            m = self.mesh(q)
            tree, moved = self.moved
            d, near = tree.query(m.pos, k=3)
            k = 1 / np.maximum(d, 1e-6)
            m.pos = m.pos + (moved[near] * (k / k.sum(1, keepdims=True))[..., None]).sum(1)
            primitives[i] = self.w.primitive(m, q["material"])
        for node in self.g["nodes"]:
            if "eyelashes" in node["name"]:
                node.pop("mesh", None)

    def grown(self, how):
        """Locks of hair from the scalp down over the head and the shoulders, as cards, and what each hangs on."""
        rng = np.random.default_rng(71 + self.seed)
        pos, nrm, canon, tri, skin = self.crown
        scale, down = self.scale, np.array(how["hangs"]) / np.linalg.norm(how["hangs"])
        nose = pos[skin][np.argmin(pos[skin][:, 2])]
        # Roots, evenly over what grows.
        tri = tri[skin[tri].all(1)]
        a, b, c = (pos[tri[:, k]] for k in range(3))
        area = np.linalg.norm(np.cross(b - a, c - a), axis=1)
        many = rng.choice(len(tri), 6000, p=area / area.sum())
        share = rng.dirichlet([1, 1, 1], len(many))[..., None]
        at, normal, his = ((x[tri[many]] * share).sum(1) for x in (pos, nrm, canon))
        ok = hairy(his, how, 7 + self.seed + 95) > 0.55
        at, normal, his = at[ok], normal[ok], his[ok]
        chosen = [int(rng.integers(len(at)))]
        far = np.linalg.norm(at - at[chosen[0]], axis=1)
        while len(chosen) < how["count"]:
            chosen.append(int(np.argmax(far)))
            far = np.minimum(far, np.linalg.norm(at - at[chosen[-1]], axis=1))
        # What they lie on: the head and what she wears.
        around = [(pos[skin], nrm[skin])]
        for part in (self.how["cloth"], "body.torso"):
            for _, _, _, q, stuff in self.primitives(part):
                if stuff != "Stump":
                    m = self.mesh(q)
                    middle = m.pos[m.tri].mean(1)
                    around.append((np.r_[m.pos, middle], np.r_[m.nrm, m.nrm[m.tri].mean(1)]))
        skins, theirs = (np.concatenate([one[k] for one in around]) for k in range(2))
        theirs = theirs / np.maximum(np.linalg.norm(theirs, axis=1, keepdims=True), 1e-9)
        tree, bald = cKDTree(skins), cKDTree(pos[skin])
        crown = pos[skin][np.argmax(pos[skin][:, 1])]
        places, normals, uvs, tris, lines, loose = [], [], [], [], [], []
        goal = None
        if "braid" in how:  # Where it begins, a little inside.
            braid = self.braid.pos
            top = braid[:, 1] > braid[:, 1].max() - 0.03 * scale
            goal = braid[top].mean(0) - [0, 0.012 * scale, 0]
        order = rng.permutation(len(chosen))
        for number, root in zip(order, chosen):
            kind = KINDS - 1 if number % 9 == 0 else 5 + number % 2 if number % 4 == 0 else number % 5
            over = 0.0025 + 0.010 * rng.random() ** 1.5 + (0.006 if kind == KINDS - 1 else 0)
            long = rng.uniform(*how["long"]) * scale
            front = step(-0.06, -0.12, his[root, 2])
            steps = how.get("steps", 11)
            stride = long / steps
            # Away from the parting and back, along the scalp; then down.
            side = np.sign(his[root, 0] - how["parting"] + rng.normal(0, 0.004)) or 1.0
            way = np.array([side * (0.9 + 0.5 * front), -0.25, 0.30 + 0.45 * front]) + rng.normal(0, 0.22, 3)
            drawn = goal is not None and number % 6 != 0
            if drawn:  # To the braid, over the scalp.
                stride = 1.12 * np.linalg.norm(goal - at[root]) / steps
                over, way = 0.35 * over, goal - at[root]
            elif "short" in how:
                over, way = 0.45 * over, down + 0.6 * way
            way = way - normal[root] * (way @ normal[root])
            way = way / np.linalg.norm(way) + (0.05 if "short" in how else 0.25) * normal[root]
            line, out = [at[root] - normal[root] * 0.002], [normal[root]]
            curl, phase = rng.normal(0, 0.10, 3), rng.uniform(0, 7)
            for k in range(steps):
                pull = down
                if drawn:
                    pull = (goal - line[-1]) / max(np.linalg.norm(goal - line[-1]), stride)
                elif "short" in how:  # Flat on the scalp, and down behind it.
                    lies = out[-1] / np.linalg.norm(out[-1])
                    pull = down - lies * (down @ lies) + [0, -0.35, 0]
                    way = way - 0.8 * lies * (way @ lies)
                way = way + 0.42 * pull + curl * np.sin(phase + k * 0.9) * (0.3 if drawn else 1)
                way /= np.linalg.norm(way)
                new = line[-1] + way * stride
                want = over + 0.004 * min(k / 4, 1)
                for _ in range(3):  # Out of the head and the clothes.
                    d, near = tree.query(new, k=6)
                    w = 1 / np.maximum(d, 1e-4)
                    on = (theirs[near] * w[:, None]).sum(0)
                    on /= np.linalg.norm(on)
                    deep = want - ((new - skins[near]) * on).sum(1) @ w / w.sum()
                    if deep > 0 and d[0] < 0.06:
                        new = new + on * deep
                    # Few fall over the face.
                    aside = (0.040 if number % 8 else 0.012) * scale - side * (new[0] - nose[0])
                    if aside > 0 and new[2] < nose[2] + 0.05 * scale and new[1] < nose[1] + 0.045 * scale:
                        new[0] += side * aside * 0.5
                way = new - line[-1]
                way /= np.linalg.norm(way)
                line.append(new)
                level = new - np.array([crown[0], nose[1], crown[2] + 0.04 * scale])
                level -= down * (level @ down)
                level /= max(np.linalg.norm(level), 1e-6)
                near = step(0.05, 0.015, d[0])
                out.append(on * near + level * (1 - near))
            line, out = np.array(line), np.array(out)
            for _ in range(2):  # No kinks.
                line[1:-1] = (line[:-2] + 2 * line[1:-1] + line[2:]) / 4
            free = not drawn and "short" not in how
            if free and (np.diff(line, axis=0)[1:] @ down).min() < -0.25 * stride:  # Caught on the nape: it stands up.
                continue
            over_bare = [np.linalg.norm(canon[skin][bald.query(line[:7])[1]] - np.array(a), axis=1).min() / wide
                         for a, wide in how["bare"]]  # fmt: skip
            if min(over_bare) < 0.80 and number % 7:  # What grew there is gone, and little hides it.
                continue
            along_ = np.gradient(line, axis=0)
            along_ /= np.linalg.norm(along_, axis=1, keepdims=True)
            t = np.linspace(0, 1, len(line))
            turn = np.radians(rng.normal(0, 16) + rng.normal(0, 35) * t)[:, None]
            across = np.cross(out, along_)
            across /= np.maximum(np.linalg.norm(across, axis=1, keepdims=True), 1e-9)
            face = np.cross(along_, across)
            across, face = across * np.cos(turn) + face * np.sin(turn), face * np.cos(turn) - across * np.sin(turn)
            half = (rng.uniform(0.007, 0.014) if kind < 5 else rng.uniform(0.006, 0.011)) * scale * how.get("wide", 1)
            half = half * np.interp(t, [0, 0.15, 0.5, 1], [0.75, 1, 0.95, 0.50])[:, None]
            first = sum(len(p) for p in places)
            lines.append(line)
            loose.append(not drawn)
            for x in (-1, 0, 1):
                places.append(line + across * half * x + face * half * (0.32 if x == 0 else -0.10))
                # The light falls on them as on the whole head of hair, and a little as on each.
                shown = out * 0.75 + face * 0.25 + across * 0.40 * x
                normals.append(shown / np.linalg.norm(shown, axis=1, keepdims=True))
                uvs.append(np.stack([(kind + 0.5 + 0.47 * x) / KINDS + 0 * t, 0.004 + 0.992 * t], 1))
            n = len(line)
            for col in range(2):
                i = first + col * n + np.arange(n - 1)
                tris += [np.stack([i, i + n, i + n + 1], 1), np.stack([i, i + n + 1, i + 1], 1)]
        places, normals, uvs, tris = (np.concatenate(x) for x in (places, normals, uvs, tris))
        # Outwards, whichever way it was wound.
        a, b, c = (places[tris[:, k]] for k in range(3))
        wrong = (np.cross(b - a, c - a) * normals[tris[:, 0]]).sum(1) < 0
        tris[wrong] = tris[wrong][:, ::-1]
        joints, weights = np.zeros((len(places), 4), int), np.tile([1.0, 0, 0, 0], (len(places), 1))
        joints[:] = self.joints.index("head")
        if "chains" in how:
            self.balls(np.concatenate([one[0] for one in around]))
            loose, count = np.repeat(loose, 3 * len(line)), len(line)
            strung = self.strung(np.array(lines)[loose[:: 3 * count]], *how["chains"])
            joints[loose], weights[loose] = strung
        return Mesh(places, normals, uvs, joints, weights, tris)

    def strung(self, lines, count, at):
        """Hangs chains of bones along some of the locks, and the locks from the two nearest. at: at which of a lock's
        points each bone begins."""
        # A lock turns about its chain's bones: one that leaves the scalp elsewhere would be lifted off it.
        weight = np.interp(np.arange(at[0], lines.shape[1]), [at[1], at[3]], [3, 1])[:, None]
        alike = lines[:, at[0] :] * weight
        chosen = hair_bones.guides(alike, count, 5)
        firsts = np.array([self.bones.hang(n, lines[one][list(at)]) for n, one in enumerate(chosen)])
        far = np.linalg.norm(alike[:, None] - alike[chosen][None], axis=-1).mean(-1)
        near = np.argsort(far, 1)[:, :2]
        a, b = np.take_along_axis(far, near, 1).T
        share = a**2 / np.maximum(a**2 + b**2, 1e-12)
        points = lines.shape[1]
        each = lambda x: np.repeat(x, 3 * points)
        u = np.tile(np.interp(np.arange(points), [0, *at], [-at[0] / 2, *range(len(at))]), 3 * len(lines))
        return hair_bones.bound(self.bones, each(firsts[near[:, 0]]), u, len(at), each(firsts[near[:, 1]]), each(share))

    def balls(self, body):
        """What hair stays out of: the head, the neck, the shoulders and the chest."""
        placed = lambda p: np.array(p) * self.size_of_body + self.start_of_body
        number = 0
        for bone, places in (
            ("head", [(0, 1.690, -0.090), (0, 1.690, -0.020), (0, 1.600, -0.085), (0, 1.610, -0.030)]),
            ("neck_01", [(0, 1.530), (0, 1.480)]),
            ("spine_03", [(x, y) for y in (1.405, 1.320) for x in (-0.120, -0.045, 0.045, 0.120)]),
            ("spine_02", [(x, 1.200) for x in (-0.100, 0.0, 0.100)]),
        ):
            for middle, wide in hair_bones.inside(
                body, [placed([*p, 0])[: len(p)] if len(p) < 3 else placed(p) for p in places]
            ):
                self.bones.ball(number, bone, middle, wide)
                number += 1

    def braided(self):
        """The braid of the living one's hair, whole, hung from bones along its middle."""
        found = [self.mesh(q) for _, _, _, q, stuff in self.primitives(self.how["hair"]) if stuff != "Stump"]
        whole, _ = self.one_mesh(found)
        w = whole.weld()
        edges = np.concatenate([w[whole.tri[:, [0, 1]]], w[whole.tri[:, [1, 2]]]])
        count = w.max() + 1
        _, piece = connected_components(coo_matrix((np.ones(len(edges)), edges.T), (count, count)), directed=False)
        highest = np.full(piece.max() + 1, -np.inf)
        np.maximum.at(highest, piece[w], self.as_his(whole.pos)[:, 1])
        kept = highest[piece[w]] < self.how["locks"]["braid"]
        tri = whole.tri[kept[whole.tri].all(1)]
        used, new = np.unique(tri, return_inverse=True)
        return Mesh(*(getattr(whole, k)[used] for k in ("pos", "nrm", "uv", "jt", "wt")), new.reshape(-1, 3))

    def hang_braid(self):
        m, links = self.braid, 8
        m.jt, m.wt = hair_bones.along(self.bones, 100, m.pos, links)
        return m

    def hair(self):
        """All of it is the head's, and goes with it."""
        name, how = self.how["hair"], self.how["locks"]
        self.bones = hair_bones.Skeleton(self.g, self.binds)
        self.braid = self.braided() if "braid" in how else None
        label, stem = self.who.capitalize(), f"dead_hair{self.mark}"
        own = {
            "alphaMode": "MASK",
            "alphaCutoff": 0.5,
            "doubleSided": True,
            "extras": {"shading": "hair"},
            "pbrMetallicRoughness": {"metallicFactor": 0, "roughnessFactor": 0.62},
        }
        material = lambda called, image: {
            **own,
            "name": f"{label}.{called}",
            "pbrMetallicRoughness": {
                **own["pbrMetallicRoughness"],
                "baseColorTexture": {"index": self.w.image(f"textures/{image}.ktx2")},
            },
        }
        self.g["materials"].append(material(name, stem))
        self.g["materials"][-1]["normalTexture"] = {"index": self.w.image(f"textures/{stem}_normal.ktx2")}
        locks = len(self.g["materials"]) - 1
        made = [self.w.primitive(self.grown(how), locks)]
        if self.braid is not None:
            self.g["materials"].append(material(f"braid.{name}", f"dead_braid{self.mark}"))
            made.append(self.w.primitive(self.hang_braid(), locks + 1))
        for node in {id(node): node for node, *_ in self.primitives(name)}.values():
            mesh = node.pop("mesh")
            if made:
                node["mesh"], self.g["meshes"][mesh]["primitives"], made = mesh, made, None
        self.g["skins"][0]["inverseBindMatrices"] = self.w.add(self.bones.matrices(), "MAT4")
        if self.only and "head" not in self.only:
            return
        colour, normal = paint_locks(self.size, 51 + self.seed, how["colour"])
        self.keep("dead_hair", "color", colour)
        self.keep("dead_hair_normal", "normal", normal * 0.5 + 0.5)
        if self.braid is not None:
            photo = self.picture(f"{name}_diffuse", "RGBA")
            self.keep("dead_braid", "color", paint_hair(photo, 51 + self.seed, self.how))

    def hands(self):
        """The hands, and the strips of ankles and chest that the clothes leave."""
        found = [
            (p, i, self.mesh(q), node["name"])
            for node, p, i, q, stuff in self.primitives(".body.")
            if "body.head" not in node["name"] and stuff != "Stump"
        ]
        fore = [f for f in found if "forearm" in f[3]]
        for _, _, m, name in fore:
            w = m.weld()
            m.canon, m.old = self.as_his(m.pos), m.uv.copy()
            thin = step(1.17, 1.10, m.canon[:, 1])
            hollow = np.clip(fractal(m.canon, 13, 2, 77), -0.2, 1)
            m.pos = m.pos - m.normals(w) * ((0.7 + 1.6 * hollow) * thin * MM)[:, None]
            m.nrm = np.where(thin[:, None] > 0, m.normals(w), m.nrm)
            right = 0.5 if name.endswith("_r") else 0.0
            for wrist, (x, y, wide, high) in ((True, (0.01, 0.80, 0.48, 0.19)), (False, (0.01, 0.01, 0.48, 0.77))):
                k = (m.old[:, 1] < 0.5) == wrist
                lo, hi = m.old[k].min(0), m.old[k].max(0)
                m.uv[k] = np.array([x + right, y]) + (m.old[k] - lo) / (hi - lo) * [wide, high]
        start = np.cumsum([0] + [len(f[2].pos) for f in fore])
        all_ = {k: np.concatenate([getattr(f[2], k) for f in fore]) for k in ("uv", "canon", "pos", "old")}
        tri = np.concatenate([f[2].tri + s for f, s in zip(fore, start)])
        maps, hit = self.texels(
            "hands", all_["uv"], tri, np.c_[all_["canon"], all_["pos"], all_["old"]], (self.size, self.size // 2)
        )
        at = maps[hit].astype(float)
        base, soft = self.photograph(self.how["skin"], at[:, 6:8], 7)
        box = all_["canon"].min(0), all_["canon"].max(0)
        seed = 7 if "upperarm" in self.how.get("bare", ()) else 23  # As on the arm above.
        self.textures(
            "hands",
            maps,
            hit,
            lambda i: paint_skin(at[i, :3], base[i], soft[i], np.full(len(i), 4), seed, box, self.how),
        )
        skin = self.w.material(f"{self.who.capitalize()}.hands", "hands", {"shading": "skin", "scatter": 0.003})
        bare = [f for f in found if any(part in f[3] for part in self.how.get("bare", ()))]
        if bare:
            self.skin(bare)
        for primitives, i, m, name in found:
            if any(f[2] is m for f in bare):
                continue
            if "forearm" not in name:
                m.uv = np.tile(fore[0][2].uv[np.argmin(fore[0][2].old[:, 1])], (len(m.pos), 1))
            if "torso" in name:  # In the collar, where the neck has gone thin.
                m.pos = m.pos + [0, 0, 0.012]
            primitives[i] = self.w.primitive(m, skin)

    def skin(self, found):
        """What else is bare, each part in a box of its own."""
        boxes = {
            "upperarm_l": (0.0, 0.0, 0.5, 0.25),
            "upperarm_r": (0.5, 0.0, 0.5, 0.25),
            "torso": (0.0, 0.25, 1.0, 0.75),
            "thigh_l": (0.0, 1.0, 0.25, 0.5),
            "thigh_r": (0.25, 1.0, 0.25, 0.5),
            "shin_l": (0.5, 1.0, 0.25, 0.5),
            "shin_r": (0.75, 1.0, 0.25, 0.5),
        }  # In the texture's widths.
        legs = any("thigh" in name for _, _, _, name in found)
        size = np.array([self.size, self.size]) if legs else np.array([self.size, self.size // 2])
        for _, _, m, name in found:
            box = np.array(next(b for part, b in boxes.items() if part in name)) * [1, 0.5, 1, 0.5]
            m.old = m.uv.copy()
            lo, hi = m.uv.min(0), m.uv.max(0)
            box = box * [1, size[0] / size[1], 1, size[0] / size[1]]
            m.uv = box[:2] + 0.006 + (m.uv - lo) / (hi - lo) * (box[2:] - 0.012)
        pos, nrm, uv, old = (np.concatenate([getattr(f[2], k) for f in found]) for k in ("pos", "nrm", "uv", "old"))
        tri = np.concatenate([f[2].tri + s for f, s in zip(found, np.cumsum([0] + [len(f[2].pos) for f in found]))])
        canon = self.as_his(pos)
        maps, hit = self.texels("skin", uv, tri, np.c_[canon, pos, old], tuple(size))
        at = maps[hit].astype(float)
        base, soft = self.photograph(self.how["skin"], at[:, 6:8], 7)
        box = canon.min(0), canon.max(0)
        self.textures(
            "skin", maps, hit, lambda i: paint_skin(at[i, :3], base[i], soft[i], np.full(len(i), 5), 7, box, self.how)
        )
        made = self.w.material(f"{self.who.capitalize()}.skin", "skin", {"shading": "skin", "scatter": 0.003})
        for primitives, i, m, _ in found:
            primitives[i] = self.w.primitive(m, made)

    def caps(self):
        """The caps on what a cut leaves: nodes of their own, "<mesh>.<part>|<the part beyond the cut>", which the game
        shows once that part is off."""
        g, found = self.g, []
        for node, primitives, _, q, material in list(self.primitives(".")):
            if material != "Stump":
                continue
            m = self.mesh(q)
            for cap in tuck(m):
                tri = m.tri[np.isin(m.tri[:, 0], cap)]
                used, new = np.unique(tri, return_inverse=True)
                one = Mesh(*(getattr(m, k)[used] for k in ("pos", "nrm", "uv", "jt", "wt")), new.reshape(-1, 3))
                found.append((node, q["material"], one, one.pos.mean(0)))
            primitives[:] = [other for other in primitives if other is not q]
        flesh = {"baseColorFactor": [0.115, 0.010, 0.009, 1], "metallicFactor": 0, "roughnessFactor": 0.38}
        for node, material, m, middle in found:
            g["materials"][material]["pbrMetallicRoughness"].update(flesh)
            kind, part = node["name"].rsplit(".", 1)
            others = [
                (np.linalg.norm(at - middle), other["name"].rsplit(".", 1)[1])
                for other, _, _, at in found
                if other is not node and other["name"].rsplit(".", 1)[0] == kind
            ]
            if not others or min(others)[0] > 0.01:
                continue  # It closes nothing that is ever cut.
            g["meshes"].append(
                {"name": f"{kind}.{part}|{min(others)[1]}", "primitives": [self.w.primitive(m, material)]}
            )
            made = {k: v for k, v in node.items() if k != "children"}
            made.update(name=g["meshes"][-1]["name"], mesh=len(g["meshes"]) - 1)
            g["nodes"].append(made)
            beside = [n["children"] for n in g["nodes"] if g["nodes"].index(node) in n.get("children", [])]
            (beside + [scene["nodes"] for scene in g["scenes"]])[0].append(len(g["nodes"]) - 1)

    def clothes(self, part, texture, stem, how, seed, size):
        found = [(p, i, self.mesh(q)) for _, p, i, q, material in self.primitives(part) if material != "Stump"]
        # Finer at the joints, which bend as the body's do; and one light over the pieces, so that where they would be
        # cut does not show.
        whole, whose = self.one_mesh([f[2] for f in found])
        whole.nrm = whole.normals(whole.weld())
        limbs = self.limbs
        scale = limbs[0][1].scale
        for longest in (15.0, 10.0):
            away = np.min(
                [np.linalg.norm(whole.pos - x, axis=1) for _, l, _, _ in limbs for x in (l.hinge, l.upper)], 0
            )
            long = lambda a, b: np.linalg.norm(whole.pos[a] - whole.pos[b], axis=1) > longest * MM * scale
            whole, _ = subdivide(whole, {}, lambda a, b: long(a, b) & (np.minimum(away[a], away[b]) < 0.10 * scale))
            whose = whose[whole.whose]
            whole.nrm = whole.normals(whole.weld())
        self.bend(whole, loose=True)
        found = [(p, i, m) for (p, i, _), m in zip(found, self.pieces(whole, whose, len(found)))]
        start = np.cumsum([0] + [len(f[2].pos) for f in found])
        pos, nrm, uv = (np.concatenate([getattr(f[2], k) for f in found]) for k in ("pos", "nrm", "uv"))
        tri = np.concatenate([f[2].tri + s for f, s in zip(found, start)])
        maps, hit = self.texels(stem, uv, tri, np.c_[self.as_his(pos), pos, uv, nrm], (size, size))
        at = maps[hit].astype(float)
        base, soft = self.photograph(texture, at[:, 6:8], 5)
        folds = texture.replace("_diffuse", "_normal")
        folds = self.picture(folds) if any(folds in image["uri"] for image in self.g["images"]) else None
        paint = lambda i: how(at[i, :3], base[i], soft[i], at[i, 8:11], seed + self.seed, self.how)
        self.textures(stem, maps, hit, paint, folds)
        new = self.w.material(f"{self.who.capitalize()}.{stem}", stem)
        for primitives, i, m in found:
            primitives[i] = self.w.primitive(m, new)

    def finish(self):
        self.w.write((self.draft or ROOT / self.folder) / f"{self.who}.gltf", self.ending)
        if self.draft:
            return
        for done in self.encoding:
            done.result()
        used = set()
        for model in (ROOT / self.folder).glob("*.gltf"):  # All the looks'.
            used |= {Path(image["uri"]).name for image in json.loads(model.read_text(encoding="utf-8"))["images"]}
        assert self.made <= used, self.made - used
        if self.mark:  # The body falls the same way.
            falls = ROOT / self.folder / f"{self.one}.ragdoll.json"
            falls.with_name(f"{self.who}.ragdoll.json").write_bytes(falls.read_bytes())
        for texture in (ROOT / self.folder / "textures").glob("*.ktx2"):
            if texture.name not in used:
                texture.unlink()


def third(one):
    """From the first look and the second as they stand, after make_dead_clips.py: a model alone, no texture."""
    folder = ROOT / CHARACTERS / one
    text = (folder / f"{one}_b.gltf").read_text(encoding="utf-8")
    g, (dye, hairless) = json.loads(text), THIRD[one]
    hair = WHO[one]["hair"]
    for material in g["materials"]:
        pbr = material["pbrMetallicRoughness"]
        if material["name"].endswith(".cloth"):
            pbr["baseColorFactor"] = [*dye, 1]
    for image in g["images"]:
        if Path(image["uri"]).name.startswith(("cloth_", "dead_hair", "dead_braid")):
            image["uri"] = (
                image["uri"]
                .replace("_b.ktx2", ".ktx2")
                .replace("cloth_b_", "cloth_")
                .replace("dead_hair_b_", "dead_hair_")
            )
    bald = {
        i
        for i, mesh in enumerate(g["meshes"])
        if any(g["materials"][q["material"]]["name"].endswith(hair) for q in mesh["primitives"])
    }
    for node in g["nodes"]:
        if hairless and node.get("mesh") in bald:
            node.pop("mesh")
    path = folder / f"{one}_c.gltf"
    path.write_text(json.dumps(g, indent=1, ensure_ascii=False) + text[len(text.rstrip()) :], encoding="utf-8")
    path.with_name(f"{one}_c.ragdoll.json").write_bytes((folder / f"{one}.ragdoll.json").read_bytes())


def main():
    parser = argparse.ArgumentParser(description="Makes the manor's dead look dead.")
    parser.add_argument("who", nargs="*", default=list(WHO))
    parser.add_argument("--size", type=int, default=2048, help="the largest textures' side, in texels")
    tool = ROOT / "build" / "linux-clang-release" / "apps" / "texture-tool" / "texture-tool"
    parser.add_argument("--tool", type=Path, default=tool, help="the texture tool")
    parser.add_argument("--only", choices=("head", "hands", "clothes"), help="with --draft, paints this alone")
    parser.add_argument("--draft", type=Path, help="writes the model and PNG textures in this folder, to look at")
    parser.add_argument("--third", action="store_true", help="after make_dead_clips.py: makes the third looks alone")
    given = parser.parse_args()
    if given.third:
        for one in THIRD:
            third(one)
        return
    for who in given.who:
        began = time.time()
        with tempfile.TemporaryDirectory() as scratch:
            look = Look(who, given.size, given.tool, Path(scratch), given.draft, given.only)
            head, teeth = look.head()
            look.eyes()
            look.hair()
            look.hands()
            look.caps()
            cloth, shoes = WHO[who]["cloth"], WHO[who]["shoes"]
            look.clothes(cloth, f"{cloth}_diffuse", "cloth", paint_cloth, 31, given.size // (2 if look.mark else 1))
            look.clothes(shoes, f"{shoes}_diffuse", "shoes", paint_mud, 41, given.size // 2)
            look.finish()
        print(f"{who}: {head} triangles in the head and {teeth} in the mouth, in {time.time() - began:.0f} s")


if __name__ == "__main__":
    main()
