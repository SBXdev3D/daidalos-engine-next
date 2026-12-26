#!/usr/bin/env python3
"""Puts recorded walks and stances on the manor's dead, each their own (ADR-0228).

    python scripts/make_dead_moves.py RECORDINGS [character ...]

RECORDINGS is a folder with the .bvh files of the 100STYLE dataset that WHO names (CC BY 4.0, Ian Mason:
https://zenodo.org/records/8127870) and its Frame_Cuts.csv. Needs numpy.
"""

import csv
import sys
from pathlib import Path

import numpy as np

FEW = 1e-9


def unit(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), FEW)


def about(axis, angle):
    """Turns by an angle (radians, any shape) about an axis of space."""
    c, s = np.cos(angle), np.sin(angle)
    m = np.zeros((*np.shape(angle), 3, 3))
    i, j = (axis + 1) % 3, (axis + 2) % 3
    m[..., axis, axis] = 1
    m[..., i, i], m[..., j, j], m[..., i, j], m[..., j, i] = c, c, -s, s
    return m


def even(x, sigma):
    """Evened out over time by a bell of so many frames."""
    if sigma <= 0:
        return x
    r = np.arange(-int(4 * sigma), int(4 * sigma) + 1)
    bell = np.exp(-0.5 * (r / sigma) ** 2)
    bell /= bell.sum()
    padded = np.concatenate([np.repeat(x[:1], len(r) // 2, 0), x, np.repeat(x[-1:], len(r) // 2, 0)])
    flat = padded.reshape(len(padded), -1)
    return np.stack([np.convolve(c, bell, "valid") for c in flat.T], 1).reshape(x.shape)


class Recording:
    """A .bvh, turned to face -Z as the models do: each joint's turn and place in the world, in metres."""

    def __init__(self, folder, style, kind):
        text = (Path(folder) / f"{style}_{kind}.bvh").read_text(encoding="ascii")
        lines = [line for line in text.splitlines() if line.strip()]
        names, parents, offsets, stack = [], [], [], []
        for at, line in enumerate(lines):
            word = line.split()
            if word[0] in ("ROOT", "JOINT", "End"):
                names.append(word[1] if word[0] != "End" else names[stack[-1]] + "End")
                parents.append(stack[-1] if stack else -1)
            elif word[0] == "OFFSET":
                offsets.append([float(x) for x in word[1:]])
            elif word[0] == "{":
                stack.append(len(names) - 1)
            elif word[0] == "}":
                stack.pop()
            elif word[0] == "MOTION":
                break
        self.names, self.offsets = names, np.array(offsets) / 100
        self.rate = round(1 / float(lines[at + 2].split()[-1]))
        with open(Path(folder) / "Frame_Cuts.csv", encoding="ascii") as cuts:
            row = next(r for r in csv.DictReader(cuts) if r["STYLE_NAME"] == style)
        first, last = int(row[f"{kind}_START"]), int(row[f"{kind}_STOP"])
        data = np.array(" ".join(lines[at + 3 + first : at + 3 + last]).split(), float).reshape(last - first, -1)
        n = len(data)
        self.turn, self.place = np.zeros((n, len(names), 3, 3)), np.zeros((n, len(names), 3))
        column = 3
        round_ = np.diag([-1.0, 1.0, -1.0])
        for j, (name, parent) in enumerate(zip(names, parents)):
            if name.endswith("End"):
                self.turn[:, j] = self.turn[:, parent]
            else:
                y, x, z = np.radians(data[:, column : column + 3]).T
                column += 3
                local = about(1, y) @ about(0, x) @ about(2, z)
                self.turn[:, j] = local if parent < 0 else self.turn[:, parent] @ local
            if parent < 0:
                self.place[:, j] = data[:, :3] / 100
            else:
                self.place[:, j] = self.place[:, parent] + self.turn[:, parent] @ self.offsets[j]
        self.offsets = self.offsets @ round_
        self.turn, self.place = round_ @ self.turn @ round_, self.place @ round_
        self.index = {name: i for i, name in enumerate(names)}

    def of(self, name):
        return self.place[:, self.index[name]]

    def downs(self, side):
        """The frames at which a foot has just come to stand: its toes stop."""
        toe = self.of(f"{side}Toe")
        speed = np.linalg.norm(np.gradient(even(toe, 1.5), axis=0)[:, [0, 2]], axis=1) * self.rate
        most = np.percentile(speed, 90)
        still = speed < 0.22 * most
        found = np.flatnonzero(still[1:] & ~still[:-1]) + 1
        kept = []
        for f in found:
            if still[f : f + 8].mean() > 0.8 and (not kept or f - kept[-1] > 0.45 * self.rate):
                kept.append(int(f))
        return kept

    def loop(self, strides, near=None):
        """The stretch of a walk, so many strides from a left foot down to another, that goes straightest and ends most
        as it began; or the one that starts by a frame."""
        downs, hips = self.downs("Left"), self.of("Hips")
        shape = self.place - hips[:, None] * [1, 0, 1]
        found = []
        for a, b in zip(downs, downs[strides:]):
            go = (hips[b] - hips[a])[[0, 2]]
            far, seconds = np.linalg.norm(go), (b - a) / self.rate
            if far / seconds < 0.2 or b + 1 >= len(hips):
                continue
            across = (even(hips[a:b], self.rate / 3) - hips[a])[:, [0, 2]] @ np.array([-go[1], go[0]]) / far
            apart = np.sqrt(((shape[a] - shape[b]) ** 2).sum(-1)).mean()
            moves = (shape[a + 1] - shape[a]) - (shape[b + 1] - shape[b])
            apart += np.sqrt((moves**2).sum(-1)).mean() * 5 + np.abs(across).max() * 0.5
            found.append((apart if near is None else abs(a - near), a, b))
        return min(found)[1:]

    def stand(self, seconds):
        """So long a stretch of a stance that ends most as it began."""
        long = int(seconds * self.rate)
        shape = self.place[:, 1:] - self.place[:, :1] * [1, 0, 1]
        shape = np.concatenate([shape, self.place[:, :1]], 1)
        apart = np.sqrt(((shape[: -long - 1] - shape[long:-1]) ** 2).sum(-1)).mean(1)
        moves = np.diff(shape, axis=0)
        apart += np.sqrt(((moves[: len(apart)] - moves[long:]) ** 2).sum(-1)).mean(1) * 5
        a = int(np.argmin(apart))
        return a, a + long


# The bones that follow a joint of the recording, and whether they are a limb's, that points another way at rest: the
# recording's arms are stretched out to the sides, the models' hang half down.
FOLLOWS = {
    "pelvis": ("Hips", False),
    "spine_01": ("Chest", False),
    "spine_02": ("Chest3", False),
    "spine_03": ("Chest4", False),
    "neck_01": ("Neck", False),
    "head": ("Head", False),
}
for side, name in (("l", "Left"), ("r", "Right")):
    FOLLOWS |= {
        f"clavicle_{side}": (f"{name}Collar", False),
        f"upperarm_{side}": (f"{name}Shoulder", f"lowerarm_{side}"),
        f"lowerarm_{side}": (f"{name}Elbow", f"hand_{side}"),
        f"hand_{side}": (f"{name}Wrist", f"middle_01_{side}"),
        f"thigh_{side}": (f"{name}Hip", f"calf_{side}"),
        f"calf_{side}": (f"{name}Knee", f"foot_{side}"),
        f"foot_{side}": (f"{name}Ankle", False),
        f"ball_{side}": (f"{name}Toe", False),
    }


def onto(a, b):
    """The least turn from one way to another."""
    a, b = unit(np.asarray(a, float)), unit(np.asarray(b, float))
    v, c = np.cross(a, b), a @ b
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


def turned_by(m):
    """A turn as a vector, its axis as long as its angle; and back."""
    w = np.stack([m[..., 2, 1] - m[..., 1, 2], m[..., 0, 2] - m[..., 2, 0], m[..., 1, 0] - m[..., 0, 1]], -1) / 2
    s = np.linalg.norm(w, axis=-1, keepdims=True)
    angle = np.arctan2(s, (np.trace(m, axis1=-2, axis2=-1)[..., None] - 1) / 2)
    return w * np.where(s > 1e-7, angle / np.maximum(s, FEW), 1)


def turn_of(w):
    angle = np.linalg.norm(w, axis=-1)[..., None, None]
    x, y, z = np.moveaxis(unit(w), -1, 0)
    o = np.zeros_like(x)
    k = np.stack([np.stack([o, -z, y], -1), np.stack([z, o, -x], -1), np.stack([-y, x, o], -1)], -2)
    return np.eye(3) + np.sin(angle) * k + (1 - np.cos(angle)) * k @ k


def looped(recording, a, b, travels):
    """A stretch as a loop on the spot: turns, the hips' places, and the metres a second it travels along -Z."""
    turn, hips = recording.turn[a : b + 1].copy(), recording.of("Hips")[a : b + 1].copy()
    share = np.linspace(0, 1, b + 1 - a)
    speed = 0.0
    if travels:
        go = (hips[-1] - hips[0]) * [1, 0, 1]
        speed = np.linalg.norm(go) * recording.rate / (b - a)
        faces = about(1, -np.arctan2(-go[0], -go[2]))
        hips -= go * share[:, None]
        hips -= hips.mean(0) * [1, 0, 1]
    else:
        ahead = turn[:, 0, :, 2].mean(0)  # Its back is along +Z.
        faces = about(1, -np.arctan2(ahead[0], ahead[2]))
        hips -= hips.mean(0) * [1, 0, 1]
    hips, turn = hips @ faces.T, faces @ turn
    # What is left between its end and its start is shared out along it.
    off = turned_by(turn[0] @ np.swapaxes(turn[-1], -1, -2))
    turn = turn_of((share - 0.5)[:, None, None] * off) @ turn
    hips += (share - 0.5)[:, None] * (hips[0] - hips[-1])
    return turn, hips, speed
