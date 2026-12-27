#!/usr/bin/env python3
"""Puts recorded walks and stances on the manor's dead, each their own (ADR-0228).

    python scripts/make_dead_moves.py RECORDINGS [character ...]

RECORDINGS is a folder with the .bvh files of the 100STYLE dataset that WHO names (CC BY 4.0, Ian Mason:
https://zenodo.org/records/8127870) and its Frame_Cuts.csv. A walk becomes a loop of several strides, none quite like
another, and there are two for each body: "walk", to wander with, and "hurry". The recorded man is alive, so his back,
neck and head are bowed on top of what he does.

Run it after make_dead_look.py and before make_dead_look.py --third. It makes the clips of make_dead_clips.py again,
since those end in these. Needs numpy.
"""

import csv
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import make_dead_clips as clips
import numpy as np

FEW = 1e-9
RATE = 30  # Keys a second.
STANDS = 8.0  # Seconds of a stance.
MARK = "make_dead_moves.py"


class Way:
    """How one of the dead moves: the styles of its walk and its hurry, with their strides, and of its stance; and how
    much it is bowed as it walks (of BOWED), stands and hurries."""

    def __init__(self, walk, hurry, stance, bowed=1.0, stands=0.6):
        self.walk, self.hurry, self.stance, self.bowed, self.stands = walk, hurry, stance, bowed, stands


WHO = {
    "butler": Way(("DragLeftLeg", 4), ("DragLeftLeg", 3), "Depressed", 1.0, 0.35),
    "butler_b": Way(("Stiff", 4), ("Stiff", 3), "Stiff"),
    "cook": Way(("Heavyset", 3), ("Heavyset", 3), "Heavyset", 0.8),
    "cook_b": Way(("SlideFeet", 3), ("SlideFeet", 3), "SlideFeet"),
    "groundskeeper": Way(("Old", 4), ("Old", 3), "Old", 0.3, 0.3),
    "groundskeeper_b": Way(("BentForward", 4), ("BentForward", 3), "Depressed", 0.2, 0.5),
    "guest": Way(("Drunk", 4), ("Drunk", 3), "Drunk", 0.7),
    "guest_b": Way(("LimpLeft", 4), ("LimpLeft", 3), "LimpLeft"),
    "maid": Way(("InTheDark", 4), ("InTheDark", 3), "InTheDark", 0.6),
    "maid_b": Way(("LimpRight", 4), ("LimpRight", 3), "Depressed", 1.0, 0.35),
    "nurse": Way(("LeanLeft", 4), ("LeanLeft", 3), "LeanLeft", 0.6),
    "nurse_b": Way(("DragRightLeg", 4), ("DragRightLeg", 3), "DragRightLeg"),
}
# Degrees forward and to a side; the arms hang as they do.
BOWED = {
    "spine_01": (4, 0),
    "spine_02": (9, -1),
    "spine_03": (15, -3),
    "clavicle_l": (14, -9),
    "clavicle_r": (14, 0),
    "neck_01": (24, -8),
    "head": (26, -15),
}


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
        self.offsets, self.parents = self.offsets @ round_, parents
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


def quaternions(m):
    """Of turns, all at once."""
    found = np.stack(
        [
            1 + m[..., 0, 0] - m[..., 1, 1] - m[..., 2, 2],
            1 - m[..., 0, 0] + m[..., 1, 1] - m[..., 2, 2],
            1 - m[..., 0, 0] - m[..., 1, 1] + m[..., 2, 2],
            1 + m[..., 0, 0] + m[..., 1, 1] + m[..., 2, 2],
        ],
        -1,
    )
    yz, xz, xy = m[..., 2, 1] - m[..., 1, 2], m[..., 0, 2] - m[..., 2, 0], m[..., 1, 0] - m[..., 0, 1]
    sxy, sxz, syz = m[..., 0, 1] + m[..., 1, 0], m[..., 0, 2] + m[..., 2, 0], m[..., 1, 2] + m[..., 2, 1]
    rows = np.stack(
        [
            np.stack([found[..., 0], sxy, sxz, yz], -1),
            np.stack([sxy, found[..., 1], syz, xz], -1),
            np.stack([sxz, syz, found[..., 2], xy], -1),
            np.stack([yz, xz, xy, found[..., 3]], -1),
        ],
        -2,
    )
    best = np.argmax(found, -1)
    return unit(np.take_along_axis(rows, best[..., None, None], -2)[..., 0, :])


def floor_under(times, feet, speed):
    """How high the ones that stand of these feet are, the lowest of them, at each key: what is recorded floats and sinks
    by some centimetres, more so on other legs than the recorded man's. The keys go round, and the last is the first."""
    around = times[-1]
    before, after = np.roll(feet[:-1], 1, 0), np.roll(feet[:-1], -1, 0)
    ahead = np.roll(times[:-1], -1) - np.roll(times[:-1], 1)
    ahead[ahead <= 0] += around
    going = (after - before)[..., [0, 2]] / ahead[:, None, None] - np.array([0, speed])
    stands = np.linalg.norm(going, axis=-1) < max(speed * 0.35, 0.12)
    heights = np.where(stands, feet[:-1, :, 1], np.inf).min(1)
    known = np.isfinite(heights)
    if not known.any():
        return np.zeros(len(times))
    floor = np.interp(times[:-1], times[:-1][known], heights[known], period=around)
    apart = np.abs(times[:-1, None] - times[None, :-1])
    near = np.exp(-((np.minimum(apart, around - apart) / 0.08) ** 2) / 2)
    floor = near @ floor / near.sum(1)
    return np.append(floor, floor[0])


def bent(hip, knee, ankle, raised):
    """The turns of a thigh and a calf, in the world, that raise an ankle by so much, its knee bent the same way."""

    def between(a, b):
        axis = np.cross(a, b)
        size = np.linalg.norm(axis, axis=-1, keepdims=True)
        angle = np.arctan2(size, np.sum(a * b, -1, keepdims=True))
        return turn_of(axis / np.maximum(size, FEW) * angle)

    to = ankle + raised[:, None] * np.array([0, 1.0, 0])
    thigh, calf = np.linalg.norm(knee - hip, axis=-1), np.linalg.norm(ankle - knee, axis=-1)
    way = to - hip
    far = np.minimum(np.linalg.norm(way, axis=-1), (thigh + calf) * 0.999)
    way = unit(way)
    aside = knee - hip
    aside = unit(aside - np.sum(aside * way, -1, keepdims=True) * way)
    along = (thigh**2 - calf**2 + far**2) / (2 * far)
    out = np.sqrt(np.maximum(thigh**2 - along**2, 0))
    new = hip + along[:, None] * way + out[:, None] * aside
    return between(knee - hip, new - hip), between(ankle - knee, hip + far[:, None] * way - new)


FINGERS = ("index", "middle", "ring", "pinky", "thumb")


def on_body(body, recording, turn, hips, speed, bowed):
    """A stretch on a body's bones: the times of its keys, each node's turn under its parent, the hips' places, and how
    many times the recorded man's size the body is."""
    frames = np.unique(np.append(np.arange(0, len(turn), max(round(recording.rate / RATE), 1)), len(turn) - 1))
    index, rest, count = body.index, body.rest, len(frames)
    world = {}
    for bone, (joint, limb) in FOLLOWS.items():
        j = recording.index[joint]
        stretched = np.eye(3)
        if limb:
            along = rest[index[limb]][:3, 3] - rest[index[bone]][:3, 3]
            stretched = onto(along, recording.offsets[recording.parents.index(j)])
        world[bone] = turn[frames][:, j] @ stretched @ rest[index[bone]][:3, :3]
        forward, aside = (np.radians(angle * bowed) for angle in BOWED.get(bone, (0, 0)))
        world[bone] = about(2, aside) @ about(0, -forward) @ world[bone]
    leg = body.place("thigh_l")[1] - body.place("foot_l")[1]
    his = -(recording.offsets[recording.index["LeftKnee"]] + recording.offsets[recording.index["LeftAnkle"]])[1]
    scale = leg / his

    # Its feet stand on the ground: the lower by its hips, then each by its leg.
    times = frames / recording.rate
    pelvis = index["pelvis"]
    hips = hips[frames] * scale

    def leg_of(side):
        places = [hips + world["pelvis"] @ body.at[index[f"thigh_{side}"]]]
        for bone, end in (("thigh", "calf"), ("calf", "foot"), ("foot", "ball")):
            places.append(places[-1] + world[f"{bone}_{side}"] @ body.at[index[f"{end}_{side}"]])
        return places

    ground = body.place("ball_l")[1]
    hips[:, 1] += ground - floor_under(times, np.stack([leg_of(side)[-1] for side in "lr"], 1), speed * scale)
    for side in "lr":
        hip, knee, ankle, ball = leg_of(side)
        raised = ground - floor_under(times, ball[:, None], speed * scale)
        thigh, calf = bent(hip, knee, ankle, np.maximum(raised, ground - ball[:, 1]))  # Nor through it in the air.
        world[f"thigh_{side}"], world[f"calf_{side}"] = thigh @ world[f"thigh_{side}"], calf @ world[f"calf_{side}"]

    # The library's half-closed hands, each finger opening and closing a little in its own time.
    curled = body.sample("hit", 0.0)[1]
    phase = np.linspace(0, 2 * np.pi, count)
    placed, faces = np.zeros((count, len(body.names), 3)), np.zeros((count, len(body.names), 3, 3))
    under = np.zeros_like(faces)
    for node in body.order:
        name, parent = body.names[node], body.parent[node]
        above = faces[:, parent] if parent >= 0 else np.broadcast_to(np.eye(3), (count, 3, 3))
        if name in world:
            faces[:, node] = world[name]
            under[:, node] = np.swapaxes(above, -1, -2) @ faces[:, node]
        else:
            own = np.broadcast_to(clips.matrix_of(body.turned[node]), (count, 3, 3))
            if name.startswith(FINGERS):
                seed = sum(ord(c) * (i + 1) for i, c in enumerate(name.replace("_02", "").replace("_03", "")))
                wave = np.sin(phase * (1 + seed % 3) + seed) * 0.5 + np.sin(phase * (2 + seed % 2) + 2 * seed) * 0.5
                closed = turned_by(own[0].T @ clips.matrix_of(curled[node]))
                own = own @ turn_of((0.8 + 0.2 * wave)[:, None] * closed)
            under[:, node], faces[:, node] = own, above @ own
        if node == pelvis:
            placed[:, node] = hips
        elif parent >= 0:
            placed[:, node] = placed[:, parent] + above @ body.at[node]
    turns = quaternions(under)
    for i in range(1, count):
        turns[i][np.sum(turns[i] * turns[i - 1], 1) < 0] *= -1
    return times, turns, placed[:, pelvis], scale


def store(body, name, times, turns, hips, speed, mark=MARK):
    extras = {
        "by": mark,
        "accessor": len(body.gltf["accessors"]),
        "view": len(body.gltf["bufferViews"]),
        "byte": len(body.data),
    }
    clip = {"channels": [], "extras": extras, "name": name, "samplers": []}
    when = body.store(times, "SCALAR")

    def channel(node, path, values, kind):
        clip["samplers"].append({"input": when, "interpolation": "LINEAR", "output": body.store(values, kind)})
        clip["channels"].append({"sampler": len(clip["samplers"]) - 1, "target": {"node": node, "path": path}})

    pelvis = body.index["pelvis"]
    root = body.parent[pelvis]
    if speed > 0:  # All of a body's clips have the same root, which the game takes away.
        over = np.eye(3) if body.parent[root] < 0 else body.rest[body.parent[root]][:3, :3]
        ends = np.array([0, times[-1]])
        at = body.at[root] + ends[:, None] * speed * (over.T @ np.array([0, 0, -1.0]))
        when, whole = body.store(ends, "SCALAR"), when
        channel(root, "translation", at, "VEC3")
        when = whole
    over = body.rest[root]
    channel(pelvis, "translation", (hips - over[:3, 3]) @ over[:3, :3], "VEC3")
    for node in range(len(body.names)):
        up = node
        while up >= 0 and up != pelvis:
            up = body.parent[up]
        if up == pelvis and body.names[node] != "jaw":
            channel(node, "rotation", turns[:, node], "VEC4")
    body.gltf["animations"].append(clip)


def compact(body):
    """Takes out of the file the numbers that nothing reads any more."""
    g = body.gltf
    readers = []
    for mesh in g["meshes"]:
        for primitive in mesh["primitives"]:
            readers += [(primitive["attributes"], key) for key in primitive["attributes"]] + [(primitive, "indices")]
    readers += [(skin, "inverseBindMatrices") for skin in g["skins"]]
    readers += [
        (sampler, key) for clip in g["animations"] for sampler in clip["samplers"] for key in ("input", "output")
    ]
    used = sorted({reader[key] for reader, key in readers})
    views = sorted({g["accessors"][one]["bufferView"] for one in used})
    data = bytearray()
    for view in (g["bufferViews"][one] for one in views):
        data += bytes(-len(data) % 4)
        start = view.get("byteOffset", 0)
        view["byteOffset"], kept = len(data), body.data[start : start + view["byteLength"]]
        data += kept
    data += bytes(-len(data) % 4)
    for reader, key in readers:
        reader[key] = used.index(reader[key])
    g["accessors"] = [g["accessors"][one] for one in used]
    for accessor in g["accessors"]:
        accessor["bufferView"] = views.index(accessor["bufferView"])
    g["bufferViews"] = [g["bufferViews"][one] for one in views]
    body.data = data


def make(who, folder):
    way = WHO[who]
    path = clips.CHARACTERS / who.removesuffix("_b") / f"{who}.gltf"
    text = path.read_text(encoding="utf-8")
    body = clips.Body(path)
    body.ending = text[len(text.rstrip()) :]
    body.forget()
    g = body.gltf
    g["animations"] = [clip for clip in g["animations"] if clip["name"] not in ("walk", "hurry", "wait")]
    compact(body)
    told = []
    for name, kind, (style, strides), bowed in (
        ("walk", "FW", way.walk, way.bowed),
        ("hurry", "FR", way.hurry, way.bowed * 0.8),
        ("wait", "ID", (way.stance, 0), way.stands),
    ):
        recording = Recording(folder, style, kind)
        first, last = recording.loop(strides) if strides else recording.stand(STANDS)
        turn, hips, speed = looped(recording, first, last, strides > 0)
        times, turns, hips, scale = on_body(body, recording, turn, hips, speed, bowed)
        store(body, name, times, turns, hips, speed * scale)
        told.append(f"{name} {style} {times[-1]:.1f} s" + (f" at {speed * scale:.2f} m/s" if strides else ""))
    g["animations"].sort(key=lambda one: one["name"])
    body.save()
    clips.make(who)
    return f"{who}: {', '.join(told)}"


def main():
    folder, *names = sys.argv[1:]
    with ProcessPoolExecutor(4) as pool:
        for told in pool.map(make, names or WHO, [folder] * len(names or WHO)):
            print(told)


if __name__ == "__main__":
    main()
