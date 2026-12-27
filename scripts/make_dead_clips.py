#!/usr/bin/env python3
"""Makes the clips the free libraries lack for the manor's dead, and writes them into their models (ADR-0221).

    python scripts/make_dead_clips.py [--check] [character ...]

A clip is a list of key poses: where the hips, the hands and the feet are, how the back and the head are turned, and
which way the elbows and the knees bend, at the butler's size. The poses between them are solved for each character's
own bones by two-bone IK, so that one list serves them all. It also lifts "get_up", whose body lay under the floor.

Whoever has a jaw (scripts/make_dead_look.py, ADR-0226) has it turned in every clip.

A clip this script made before is replaced. Run it again after a character is made anew by its own script; make_dead_moves.py runs it. With
--check it writes nothing, and exits 1 when a character lacks a clip. Needs numpy.
"""

import json
import sys
from pathlib import Path

import numpy as np

CHARACTERS = Path(__file__).resolve().parent.parent / "assets" / "Manor" / "Characters"
WHO = ("butler", "cook", "groundskeeper", "guest", "maid", "nurse")
WHO += tuple(f"{one}_b" for one in WHO)  # The second looks; make_dead_look.py --third makes the third from them.
MARK = "make_dead_clips.py"
DOWNS = "make_dead_downs.py"  # What that script has made is not made here.
RATE = 20  # Keys a second.
FROM = {"crawl_attack": 0.25}  # Seconds at a clip's start over which it leaves the first pose of the one that follows.
SETTLES = 0.45  # Seconds at a clip's end over which it goes to the first pose of the clip that follows.


# --- Mathematics ---------------------------------------------------------------------------------------------------


def unit(v):
    v = np.asarray(v, float)
    return v / max(np.linalg.norm(v), 1e-9)


def matrix_of(q):
    x, y, z, w = np.asarray(q, float) / np.linalg.norm(q)
    return np.array(
        [
            [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
        ]
    )


def quaternion_of(m):
    k = np.array(
        [
            [m[0, 0] - m[1, 1] - m[2, 2], 0, 0, 0],
            [m[0, 1] + m[1, 0], m[1, 1] - m[0, 0] - m[2, 2], 0, 0],
            [m[0, 2] + m[2, 0], m[1, 2] + m[2, 1], m[2, 2] - m[0, 0] - m[1, 1], 0],
            [m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], m[0, 0] + m[1, 1] + m[2, 2]],
        ]
    )
    q = np.linalg.eigh(k / 3, UPLO="L")[1][:, -1]
    return q if q[3] >= 0 else -q


def slerp(a, b, share):
    b = b if a @ b >= 0 else -b
    angle = np.arccos(min(a @ b, 1.0))
    if angle < 1e-5:
        return b
    return (np.sin((1 - share) * angle) * a + np.sin(share * angle) * b) / np.sin(angle)


def between(a, b, share):
    return matrix_of(slerp(quaternion_of(a), quaternion_of(b), share))


def turn(yaw=0, pitch=0, roll=0):
    """Degrees: to the left, forward, to the right. The models face -Z."""
    y, p, r = np.radians([yaw, -pitch, -roll])
    about_y = np.array([[np.cos(y), 0, np.sin(y)], [0, 1, 0], [-np.sin(y), 0, np.cos(y)]])
    about_x = np.array([[1, 0, 0], [0, np.cos(p), -np.sin(p)], [0, np.sin(p), np.cos(p)]])
    about_z = np.array([[np.cos(r), -np.sin(r), 0], [np.sin(r), np.cos(r), 0], [0, 0, 1]])
    return about_y @ about_x @ about_z


def frame(along, across):
    y = unit(along)
    x = unit(np.asarray(across) - y * np.dot(across, y))
    return np.stack([x, y, np.cross(x, y)], 1)


def smooth(times, values, at):
    """A curve through the keys that never goes past them (a monotone cubic)."""
    times, values = np.array(times, float), np.array(values, float)
    step = np.diff(times)
    slope = np.diff(values, axis=0) / step[:, None]
    tangent = np.zeros_like(values)
    for i in range(1, len(times) - 1):
        a, b = slope[i - 1], slope[i]
        one, two = 2 * step[i] + step[i - 1], step[i] + 2 * step[i - 1]
        with np.errstate(divide="ignore", invalid="ignore"):
            tangent[i] = np.where(a * b > 0, (one + two) / (one / a + two / b), 0)
    i = int(np.clip(np.searchsorted(times, at) - 1, 0, len(times) - 2))
    s = np.clip((at - times[i]) / step[i], 0, 1)
    return (
        (2 * s**3 - 3 * s**2 + 1) * values[i]
        + (s**3 - 2 * s**2 + s) * step[i] * tangent[i]
        + (-2 * s**3 + 3 * s**2) * values[i + 1]
        + (s**3 - s**2) * step[i] * tangent[i + 1]
    )


# --- A character's model -------------------------------------------------------------------------------------------


class Body:
    def __init__(self, path):
        self.path = path
        self.gltf = json.loads(path.read_text(encoding="utf-8"))
        self.bin = path.with_name(self.gltf["buffers"][0]["uri"])
        self.data = bytearray(self.bin.read_bytes())
        nodes = self.gltf["nodes"]
        self.names = [node["name"] for node in nodes]
        self.index = {name: i for i, name in enumerate(self.names)}
        self.parent = [-1] * len(nodes)
        for i, node in enumerate(nodes):
            for child in node.get("children", []):
                self.parent[child] = i
        self.at = np.array([node.get("translation", [0, 0, 0]) for node in nodes], float)
        self.turned = np.array([node.get("rotation", [0, 0, 0, 1]) for node in nodes], float)
        self.order = sorted(range(len(nodes)), key=self.depth)
        self.rest = self.world(self.at, self.turned)
        self.size = self.place("pelvis")[1] / 0.962  # Over the butler's.

    def depth(self, node):
        deep = 0
        while self.parent[node] >= 0:
            node = self.parent[node]
            deep += 1
        return deep

    def place(self, bone):
        return self.rest[self.index[bone]][:3, 3]

    def clip(self, name):
        return next((clip for clip in self.gltf["animations"] if clip["name"] == name), None)

    def numbers(self, accessor):
        accessor = self.gltf["accessors"][accessor]
        assert accessor["componentType"] == 5126
        view = self.gltf["bufferViews"][accessor["bufferView"]]
        wide = {"SCALAR": 1, "VEC3": 3, "VEC4": 4}[accessor["type"]]
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        return np.frombuffer(self.data, "<f4", wide * accessor["count"], start).reshape(-1, wide)

    def sample(self, name, time):
        at, turned = self.at.copy(), self.turned.copy()
        clip = self.clip(name)
        for channel in clip["channels"]:
            sampler = clip["samplers"][channel["sampler"]]
            times, values = self.numbers(sampler["input"])[:, 0], self.numbers(sampler["output"])
            node, path = channel["target"]["node"], channel["target"]["path"]
            i = int(np.clip(np.searchsorted(times, time) - 1, 0, max(len(times) - 2, 0)))
            share = 0.0
            if len(times) > 1:
                share = float(np.clip((time - times[i]) / (times[i + 1] - times[i]), 0, 1))
            to = values[min(i + 1, len(values) - 1)].astype(float)
            if path == "rotation":
                turned[node] = unit(slerp(unit(values[i]), unit(to), share))
            elif path == "translation":
                at[node] = values[i] * (1 - share) + to * share
        return at, turned

    def world(self, at, turned):
        placed = np.zeros((len(at), 4, 4))
        for node in self.order:
            local = np.eye(4)
            local[:3, :3] = matrix_of(turned[node])
            local[:3, 3] = at[node]
            placed[node] = local if self.parent[node] < 0 else placed[self.parent[node]] @ local
        return placed

    # Solving a pose.

    def limb(self, facing, placed, upper, lower, end, target, bends):
        long, short = np.linalg.norm(self.place(lower) - self.place(upper)), np.linalg.norm(
            self.place(end) - self.place(lower)
        )
        to = target - placed[upper]
        reach = np.clip(np.linalg.norm(to), abs(long - short) + 0.02, long + short - 0.003)
        to = unit(to)
        cosine = (long * long + reach * reach - short * short) / (2 * long * reach)
        side = unit(np.asarray(bends, float) - to * (np.asarray(bends, float) @ to))
        middle = placed[upper] + long * (to * cosine + side * np.sqrt(max(1 - cosine * cosine, 0)))
        far = placed[upper] + to * reach
        # Bones run along their +Y and these joints turn about +X, the lower bone's.
        first, second = unit(middle - placed[upper]), unit(far - middle)
        hinge = unit(np.cross(first, second))
        rested = self.rest[self.index[lower]][:3, 0]
        for bone, way, was in (
            (upper, first, self.place(lower) - self.place(upper)),
            (lower, second, self.place(end) - self.place(lower)),
        ):
            facing[bone] = frame(way, hinge) @ frame(was, rested).T @ self.rest[self.index[bone]][:3, :3]
        placed[lower], placed[end] = middle, far

    def solve(self, pose):
        facing, placed = {}, {}
        hips, chest, head = turn(*pose["hips_turn"]), turn(*pose["chest_turn"]), turn(*pose["head_turn"])
        for bone, how in (
            ("pelvis", hips),
            ("spine_01", between(hips, chest, 1 / 3)),
            ("spine_02", between(hips, chest, 2 / 3)),
            ("spine_03", chest),
            ("neck_01", between(chest, head, 0.45)),
            ("head", head),
            ("clavicle_l", chest),
            ("clavicle_r", chest),
        ):
            facing[bone] = how @ self.rest[self.index[bone]][:3, :3]

        def hang(bone):
            above = self.names[self.parent[self.index[bone]]]
            placed[bone] = placed[above] + facing[above] @ self.at[self.index[bone]]

        placed["pelvis"] = pose["hips"] * self.size
        for bone in ("spine_01", "spine_02", "spine_03", "neck_01", "head"):
            hang(bone)
        for side in ("l", "r"):
            hang(f"clavicle_{side}")
            hang(f"upperarm_{side}")
            hand = f"hand_{side}"
            self.limb(
                facing, placed, f"upperarm_{side}", f"lowerarm_{side}", hand, pose[hand] * self.size,
                pose[f"elbow_{side}"],
            )
            fingers = self.place(f"middle_01_{side}") - self.place(hand)
            palm = np.cross(
                self.place(f"index_01_{side}") - self.place(hand), self.place(f"pinky_01_{side}") - self.place(hand)
            ) * (-1 if side == "l" else 1)
            facing[hand] = (
                frame(pose[f"fingers_{side}"], pose[f"palm_{side}"])
                @ frame(fingers, palm).T
                @ self.rest[self.index[hand]][:3, :3]
            )
            hang(f"thigh_{side}")
            foot = f"foot_{side}"
            self.limb(
                facing, placed, f"thigh_{side}", f"calf_{side}", foot, pose[foot] * self.size, pose[f"knee_{side}"]
            )
            facing[foot] = turn(*pose[f"sole_{side}"]) @ self.rest[self.index[foot]][:3, :3]

        at, turned = self.at.copy(), self.turned.copy()
        world = np.zeros((len(at), 3, 3))
        for node in self.order:
            above = world[self.parent[node]] if self.parent[node] >= 0 else np.eye(3)
            if self.names[node] in facing:
                world[node] = facing[self.names[node]]
                turned[node] = quaternion_of(above.T @ world[node])
            else:
                world[node] = above @ matrix_of(turned[node])
        pelvis = self.index["pelvis"]
        over = self.rest[self.parent[pelvis]]
        at[pelvis] = np.linalg.inv(over[:3, :3]) @ (placed["pelvis"] - over[:3, 3])
        return at, turned

    # Writing.

    def forget(self):
        """Takes away what an earlier run added, which is at the end."""
        jaw = self.index.get("jaw", -1)
        for clip in self.gltf["animations"]:
            keyed = [one for one in clip["channels"] if one["target"]["node"] == jaw]
            if keyed and clip.get("extras", {}).get("by") != MARK:  # The last channel, with its own sampler.
                clip["channels"] = [one for one in clip["channels"] if one["target"]["node"] != jaw]
                del clip["samplers"][min(one["sampler"] for one in keyed):]
        made = [clip["extras"] for clip in self.gltf["animations"] if clip.get("extras", {}).get("by") == MARK]
        if not made:
            return
        self.gltf["animations"] = [
            clip for clip in self.gltf["animations"] if clip.get("extras", {}).get("by") != MARK
        ]
        del self.gltf["accessors"][min(extra["accessor"] for extra in made):]
        del self.gltf["bufferViews"][min(extra["view"] for extra in made):]
        del self.data[min(extra["byte"] for extra in made):]

    def store(self, values, kind):
        values = np.asarray(values, "<f4")
        self.gltf["bufferViews"].append(
            {"buffer": 0, "byteLength": values.nbytes, "byteOffset": len(self.data)}
        )
        accessor = {
            "bufferView": len(self.gltf["bufferViews"]) - 1,
            "componentType": 5126,
            "count": len(values),
            "type": kind,
        }
        if kind == "SCALAR":
            accessor["max"], accessor["min"] = [float(values.max())], [float(values.min())]
        self.data += values.tobytes()
        self.gltf["accessors"].append(accessor)
        return len(self.gltf["accessors"]) - 1

    def add(self, name, keys, follows, loops=None):
        length = loops or keys[-1][0]
        count = int(round(length * RATE)) + 1
        times = np.linspace(0, length, count)
        if loops:
            keys = round_again(keys, length)
        else:
            into_at, into_turned = self.sample(follows, 0.0)
        pelvis = self.index["pelvis"]
        hips, turns = [], []
        for time in times:
            at, turned = self.solve(pose_at(keys, time))
            if loops:
                hips.append(at[pelvis])
                turns.append(turned)
                continue
            share = np.clip((time - (length - SETTLES)) / SETTLES, 0, 1)
            if name in FROM:
                share = max(share, 1 - time / FROM[name])
            share = share * share * (3 - 2 * share)
            hips.append(at[pelvis] * (1 - share) + into_at[pelvis] * share)
            turns.append([slerp(turned[node], into_turned[node], share) for node in range(len(at))])
        turns = np.array(turns)
        for i in range(1, count):
            flip = np.sum(turns[i] * turns[i - 1], axis=1) < 0
            turns[i][flip] *= -1
        extras = {
            "by": MARK,
            "accessor": len(self.gltf["accessors"]),
            "view": len(self.gltf["bufferViews"]),
            "byte": len(self.data),
        }
        clip = {"channels": [], "extras": extras, "name": name, "samplers": []}
        when = self.store(times, "SCALAR")

        def channel(node, path, values, kind):
            clip["samplers"].append({"input": when, "interpolation": "LINEAR", "output": self.store(values, kind)})
            clip["channels"].append({"sampler": len(clip["samplers"]) - 1, "target": {"node": node, "path": path}})

        channel(pelvis, "translation", hips, "VEC3")
        for node in range(len(self.names)):
            up = node
            while up >= 0 and up != pelvis:
                up = self.parent[up]
            if up == pelvis:
                channel(node, "rotation", turns[:, node], "VEC4")
        self.gltf["animations"].append(clip)
        self.gltf["animations"].sort(key=lambda one: one["name"])

    def gape(self, name, keys):
        """The jaw's turn through a clip, from (share of the clip, degrees open): for those whose model has a jaw."""
        clip = self.clip(name)
        jaw = self.index["jaw"]
        length = max(self.numbers(sampler["input"])[-1, 0] for sampler in clip["samplers"])
        count = max(int(round(length * RATE)) + 1, 2)
        shares = np.linspace(0, 1, count)
        when, open_ = zip(*keys)
        rest = self.rest[self.parent[jaw]][:3, :3]
        turns = []
        for share in shares:
            a = np.radians(-float(smooth(when, np.array(open_, float)[:, None], share)[0]))
            about_x = np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]])
            turns.append(quaternion_of(rest.T @ about_x @ rest))
        kept = [one for one in clip["channels"] if one["target"]["node"] != jaw]
        when = self.store(shares * length, "SCALAR")
        clip["samplers"].append({"input": when, "interpolation": "LINEAR", "output": self.store(turns, "VEC4")})
        kept.append({"sampler": len(clip["samplers"]) - 1, "target": {"node": jaw, "path": "rotation"}})
        clip["channels"] = kept

    def lift(self, name):
        """A clip whose body goes under the floor is raised by as much as it does."""
        clip = self.clip(name)
        pelvis = self.index["pelvis"]
        channel = next(
            one for one in clip["channels"] if one["target"] == {"node": pelvis, "path": "translation"}
        )
        sampler = clip["samplers"][channel["sampler"]]
        times, values = self.numbers(sampler["input"])[:, 0], self.numbers(sampler["output"])
        # How high the middle of each lies over the floor at the least: half a trunk's or a limb's thickness.
        over = {"pelvis": 0.12, "spine_03": 0.05, "head": 0.09, "foot_l": 0.07, "foot_r": 0.07}
        lifts = []
        for time in times:
            world = self.world(*self.sample(name, time))
            lifts.append(max(0.0, *(high * self.size - world[self.index[bone]][1, 3] for bone, high in over.items())))
        lifts = np.array(lifts)
        near = [max(lifts[(times > time - 0.12) & (times < time + 0.12)]) for time in times]
        lifts = np.array([np.mean(np.array(near)[(times > time - 0.12) & (times < time + 0.12)]) for time in times])
        if lifts.max() < 0.005:
            return 0.0
        up = np.linalg.inv(self.rest[self.parent[pelvis]][:3, :3]) @ np.array([0.0, 1.0, 0.0])
        view = self.gltf["bufferViews"][self.gltf["accessors"][sampler["output"]]["bufferView"]]
        raised = (values + lifts[:, None] * up).astype("<f4").tobytes()
        self.data[view["byteOffset"] : view["byteOffset"] + len(raised)] = raised
        return float(lifts.max())

    def save(self):
        self.gltf["buffers"][0]["byteLength"] = len(self.data)
        self.bin.write_bytes(self.data)
        self.path.write_text(json.dumps(self.gltf, indent=1, ensure_ascii=False) + self.ending, encoding="utf-8")


# --- The clips -----------------------------------------------------------------------------------------------------


def both(name, v):
    return {f"{name}_l": v, f"{name}_r": [-v[0], v[1], v[2]]}


def round_again(keys, length):
    """The keys of a clip that loops, a time before and a time after: its curves go on through its ends."""
    whole, last = [], {}
    for when, key in keys:
        last = {**last, **key}
        whole.append((when, last))
    return [(when + again * length, key) for again in (-1, 0, 1) for when, key in whole]


def pose_at(keys, time):
    """A key gives only what changes from the one before."""
    whole, last = [], {}
    for _, key in keys:
        last = {**last, **key}
        whole.append(last)
    times = [when for when, _ in keys]
    return {name: smooth(times, [pose[name] for pose in whole], time) for name in whole[0]}


DOWN = [0, -1, 0]

# From lying on the front to standing, bent as the dead stand: the hands gather under the shoulders, the back rises, a
# knee comes under, a foot is set down, and the body goes up over it.
GET_UP_FRONT = [
    (0.0, {
        "hips": [0, 0.13, 0], "hips_turn": [0, 88, 0], "chest_turn": [0, 88, 0], "head_turn": [55, 84, 0],
        **both("hand", [-0.36, 0.05, -0.50]), **both("fingers", [0.15, 0, -1]), "palm_l": DOWN, "palm_r": DOWN,
        **both("elbow", [-1, 0.35, 0.6]), **both("foot", [-0.14, 0.11, 0.85]), "sole_l": [0, 150, 0],
        "sole_r": [0, 150, 0], **both("knee", [-0.6, -0.25, 0]),
    }),
    (0.65, {
        "hips": [0, 0.14, 0.02], "chest_turn": [0, 78, 4], "head_turn": [10, 50, 0],
        **both("hand", [-0.29, 0.05, -0.42]), **both("elbow", [-0.6, 0.8, 0.8]),
    }),
    (1.0, {
        "hips": [0.01, 0.36, 0.11], "hips_turn": [0, 80, 0], "chest_turn": [0, 78, -3], "head_turn": [-4, 70, 0],
        **both("foot", [-0.14, 0.10, 0.68]), "sole_l": [0, 135, 0], "sole_r": [0, 135, 0],
        **both("knee", [-0.25, -1, -0.1]), **both("hand", [-0.27, 0.06, -0.39]),
    }),
    (1.35, {
        "hips": [0.02, 0.44, 0.16], "hips_turn": [0, 76, 0], "chest_turn": [0, 88, -4], "head_turn": [-8, 84, 0],
        **both("hand", [-0.25, 0.06, -0.36]), **both("foot", [-0.14, 0.09, 0.62]), "sole_l": [0, 122, 0],
        "sole_r": [0, 122, 0], **both("knee", [-0.1, -1, -0.3]),
    }),
    (1.7, {
        "hips": [-0.03, 0.49, 0.17], "hips_turn": [6, 72, -4], "chest_turn": [8, 88, -8], "head_turn": [0, 66, 0],
        "hand_l": [-0.24, 0.06, -0.33], "hand_r": [0.24, 0.20, -0.36], "elbow_r": [0.8, 0.3, 0.6],
        "foot_r": [0.19, 0.24, 0.20], "sole_r": [-6, 40, 0], "knee_r": [0.6, 0.2, -1],
    }),
    (2.05, {
        "hips": [-0.03, 0.52, 0.14], "hips_turn": [6, 60, -4], "chest_turn": [10, 80, -8], "head_turn": [0, 48, 0],
        "hand_l": [-0.24, 0.075, -0.30], "hand_r": [0.22, 0.46, -0.24], "fingers_r": [-0.2, -0.7, -0.6],
        "foot_r": [0.16, 0.075, -0.12], "sole_r": [-8, 0, 0], "knee_r": [0.25, 0.5, -1],
    }),
    (2.7, {
        "hips": [0.03, 0.70, 0.08], "hips_turn": [0, 42, 5], "chest_turn": [-4, 60, 6], "head_turn": [0, 35, 0],
        "hand_l": [-0.30, 0.42, -0.34], "fingers_l": [0.1, -1, -0.2], "palm_l": [0.9, 0, 0.4],
        "elbow_l": [-0.6, 0.2, 0.8], "hand_r": [0.30, 0.44, -0.30], "fingers_r": [-0.1, -1, -0.2],
        "palm_r": [-0.9, 0, 0.4], "foot_l": [-0.19, 0.17, 0.26], "sole_l": [4, 45, 0], "knee_l": [-0.2, 0.4, -1],
    }),
    (3.3, {
        "hips": [0, 0.76, 0.12], "hips_turn": [0, 28, 0], "chest_turn": [0, 45, 0], "foot_l": [-0.21, 0.08, -0.10],
        "sole_l": [0, 0, 0], "hand_l": [-0.27, 0.46, -0.25], "hand_r": [0.34, 0.52, -0.15],
    }),
]

# The lunge (ADR-0222), in place as the game carries it: it gathers itself, springs with its arms wide open, to close
# them round her and not before her eyes, and comes down on the other foot. The game springs a third of the way through, and lands two thirds of it.
LEAP = [
    (0.0, {
        "hips": [0, 0.80, 0.10], "hips_turn": [0, 20, 0], "chest_turn": [0, 32, 0], "head_turn": [0, 18, 0],
        **both("hand", [-0.30, 0.72, -0.20]), **both("fingers", [0.1, -0.7, -0.7]), "palm_l": [0.9, 0, 0.3],
        "palm_r": [-0.9, 0, 0.3], **both("elbow", [-0.7, -0.2, 0.8]), "foot_l": [-0.17, 0.08, -0.12],
        "foot_r": [0.19, 0.08, 0.16], "sole_l": [4, 0, 0], "sole_r": [-8, 0, 0], **both("knee", [-0.15, 0.3, -1]),
    }),
    (0.36, {
        "hips": [0, 0.66, 0.20], "hips_turn": [0, 34, 0], "chest_turn": [0, 52, 0], "head_turn": [0, 14, 0],
        **both("hand", [-0.36, 0.80, 0.08]), **both("elbow", [-0.8, 0.2, 0.9]), "foot_r": [0.19, 0.10, 0.20],
        "sole_r": [-8, 18, 0],
    }),
    (0.56, {
        "hips": [0, 0.84, -0.04], "hips_turn": [0, 30, 0], "chest_turn": [0, 38, 0], "head_turn": [0, 2, 0],
        "hand_l": [-0.58, 1.28, -0.34], "hand_r": [0.60, 1.16, -0.32], **both("fingers", [-0.35, 0.25, -0.9]),
        "palm_l": [0.9, 0, -0.35], "palm_r": [-0.9, 0, -0.35], **both("elbow", [-0.8, -0.5, 0.6]), "foot_l": [-0.16, 0.20, 0.42],
        "sole_l": [4, 60, 0], "foot_r": [0.17, 0.22, -0.32], "sole_r": [-6, -8, 0],
    }),
    (0.80, {
        "hips": [0, 0.80, -0.06], "chest_turn": [0, 40, 0], "hand_l": [-0.42, 1.25, -0.56],
        "hand_r": [0.44, 1.14, -0.54], **both("fingers", [0.45, 0.1, -0.9]), "palm_l": [0.9, 0, 0.45],
        "palm_r": [-0.9, 0, 0.45],
        "foot_r": [0.17, 0.09, -0.40], "sole_r": [-6, 0, 0], "foot_l": [-0.17, 0.17, 0.34], "sole_l": [4, 48, 0],
    }),
    (1.0, {
        "hips": [0, 0.70, 0.02], "hips_turn": [0, 36, 0], "chest_turn": [0, 56, 0], "head_turn": [0, 24, 0],
        **both("hand", [-0.28, 0.80, -0.46]), **both("fingers", [0.1, -0.8, -0.5]), "palm_l": [0.9, 0, 0.3],
        "palm_r": [-0.9, 0, 0.3], "foot_l": [-0.19, 0.12, 0.12], "sole_l": [4, 14, 0],
    }),
    (1.2, {"hips": [0, 0.75, 0.10], "hips_turn": [0, 28, 0], "chest_turn": [0, 45, 0], "foot_l": [-0.21, 0.08, -0.10],
           "sole_l": [0, 0, 0], "foot_r": [0.20, 0.08, 0.20], **both("hand", [-0.28, 0.52, -0.20])}),
]

# Holding her against it, her eyes 1.5 m over the floor and 0.62 m before its feet: it leans on her, its arms go under
# hers and round her back, where she sees no hand, and its head comes at her face and her neck once each time round,
# which the game's bites follow.
GRAB = [
    (0.0, {
        "hips": [0, 0.88, -0.14], "hips_turn": [0, 10, 0], "chest_turn": [0, 16, 0], "head_turn": [0, 4, 0],
        "hand_l": [-0.24, 1.22, -0.80], "hand_r": [0.24, 1.10, -0.80], "fingers_l": [0.75, 0.1, -0.65],
        "fingers_r": [-0.75, 0.1, -0.65], "palm_l": [0.65, 0, 0.75],
        "palm_r": [-0.65, 0, 0.75], **both("elbow", [-1, -0.5, 0.1]),
        "foot_l": [-0.18, 0.08, -0.26], "foot_r": [0.20, 0.08, 0.26], "sole_l": [4, 0, 0], "sole_r": [-10, 16, 0],
        **both("knee", [-0.15, 0.3, -1]),
    }),
    (0.30, {
        "hips": [0.02, 0.87, -0.12], "chest_turn": [6, 12, 5], "head_turn": [8, -6, 14],
        "hand_l": [-0.22, 1.20, -0.78], "hand_r": [0.25, 1.13, -0.80],
    }),
    (0.62, {
        "hips": [-0.02, 0.88, -0.13], "chest_turn": [-6, 13, -5], "head_turn": [-8, -4, -14],
        "hand_l": [-0.25, 1.24, -0.80], "hand_r": [0.22, 1.08, -0.78],
    }),
    (0.86, {
        "hips": [0, 0.89, -0.18], "chest_turn": [0, 19, 0], "head_turn": [-6, 8, -14],
        "hand_l": [-0.23, 1.22, -0.79], "hand_r": [0.23, 1.11, -0.79],
    }),
    (1.0, {"hips": [0, 0.89, -0.17], "chest_turn": [3, 17, 2], "head_turn": [6, 2, 10]}),
]

def to_her_face(keys, size):
    """The hold for one of this size: the tall stoop, the short stretch, and what is left the head makes up."""
    level = 1.50  # Where the butler's head is, before her eyes.
    lower = np.clip(level / size - level, -0.13, 0.07)
    looks = np.degrees(np.arctan2(level - size * (level + lower), 0.35)) * 0.6
    made = []
    for at, pose in keys:
        (x, y, z), (yaw, pitch, roll) = pose["hips"], pose["head_turn"]
        made.append((at, {**pose, "hips": [x, y + lower, z], "head_turn": [yaw, pitch - looks, roll]}))
    return made


PRONE = {
    "hips": [0, 0.15, 0], "hips_turn": [0, 84, 0], "chest_turn": [0, 66, 0], "head_turn": [0, 12, 0],
    "hand_l": [-0.26, 0.05, -0.62], "hand_r": [0.26, 0.05, -0.72], **both("fingers", [0.1, 0, -1]), "palm_l": DOWN,
    "palm_r": DOWN, **both("elbow", [-1, 0.5, 0.4]), "foot_l": [-0.16, 0.10, 0.80], "foot_r": [0.18, 0.10, 0.80],
    "sole_l": [0, 150, 0], "sole_r": [0, 150, 0], **both("knee", [-1, -0.1, -0.3]),
}

# A leg gone from under it: the knee gives, the hands go out, and it is down.
FALL_FRONT = [
    (0.0, {
        "hips": [0, 0.78, 0.12], "hips_turn": [0, 24, 0], "chest_turn": [0, 42, 0], "head_turn": [0, 25, 0],
        "hand_l": [-0.27, 0.52, -0.22], "hand_r": [0.33, 0.58, -0.10], **both("fingers", [0.1, -1, -0.2]),
        "palm_l": [0.9, 0, 0.4], "palm_r": [-0.9, 0, 0.4], **both("elbow", [-0.7, 0.2, 0.8]),
        "foot_l": [-0.20, 0.08, -0.08], "foot_r": [0.20, 0.08, 0.22], "sole_l": [0, 0, 0], "sole_r": [0, 0, 0],
        **both("knee", [-0.15, 0.3, -1]),
    }),
    (0.28, {
        "hips": [0.10, 0.52, 0.10], "hips_turn": [-8, 40, 14], "chest_turn": [-6, 58, 12], "head_turn": [0, 20, 6],
        "hand_l": [-0.30, 0.42, -0.50], "hand_r": [0.36, 0.30, -0.46], **both("fingers", [0.1, -0.3, -1]),
        "palm_l": DOWN, "palm_r": DOWN, "foot_l": [-0.20, 0.10, 0.18], "sole_l": [0, 40, 0],
        "foot_r": [0.22, 0.12, 0.46], "sole_r": [0, 90, 0], **both("knee", [-0.2, -0.3, -1]),
    }),
    (0.52, {
        **PRONE, "hips": [0.04, 0.31, 0.04], "hips_turn": [-4, 66, 6], "chest_turn": [-2, 74, 4],
        "head_turn": [0, 34, 0], "foot_l": [-0.18, 0.14, 0.60], "foot_r": [0.20, 0.12, 0.72],
        "sole_l": [0, 118, 0], "sole_r": [0, 130, 0], **both("knee", [-0.4, -1, -0.3]),
    }),
    (0.72, {**PRONE, "hips": [0, 0.13, 0], "chest_turn": [0, 82, 0], "head_turn": [0, 58, 0]}),
    (1.15, PRONE),
]

CRAWL_WAIT = [
    (0.0, PRONE),
    (1.1, {"chest_turn": [5, 63, 3], "head_turn": [14, 8, 6]}),
    (2.2, {"chest_turn": [-4, 67, -2], "head_turn": [-12, 14, -5]}),
]
CRAWLS = 1.6  # Seconds, over which each hand pulls it 0.36 m: Breeds.cpp's kCrawler walks as fast.


def crawling():
    """One hand planted and pulling while the other reaches, the hips swung from side to side."""
    keys = []
    for part in range(8):
        share = part / 8
        pose = dict(PRONE)
        swing = np.sin(2 * np.pi * share)
        for side, sign, late in (("l", -1, 0.0), ("r", 1, 0.5)):
            at = (share + late) % 1.0
            if at <= 0.5:
                pose[f"hand_{side}"] = [sign * 0.25, 0.05, -0.86 + 0.72 * at]
            else:
                back = (at - 0.5) * 2
                pose[f"hand_{side}"] = [
                    sign * (0.25 + 0.10 * np.sin(np.pi * back)), 0.05 + 0.14 * np.sin(np.pi * back), -0.50 - 0.36 * back
                ]
            # A knee comes up as the hand on the other side reaches, and pushes.
            push = 0.5 - 0.5 * np.cos(2 * np.pi * (at - 0.08))
            pose[f"foot_{side}"] = [sign * (0.17 + 0.10 * push), 0.10, 0.80 - 0.24 * push]
        pose["hips"] = [0.03 * swing, 0.15 + 0.02 * abs(swing), 0]
        pose["hips_turn"] = [9 * swing, 84, 5 * swing]
        pose["chest_turn"] = [-10 * swing, 66, -8 * swing]
        pose["head_turn"] = [4 * swing, 12, 4 * swing]
        keys.append((share * CRAWLS, pose))
    return keys


# Up on one hand, it claws at what is before it. The game's blow lands at 0.45 of it.
CRAWL_ATTACK = [
    (0.0, PRONE),
    (0.36, {
        "hips": [0.02, 0.17, 0.02], "chest_turn": [-16, 48, -14], "head_turn": [-4, -6, 0],
        "hand_l": [-0.25, 0.05, -0.50], "hand_r": [0.36, 0.62, -0.42], "fingers_r": [0, 0.7, -0.7],
        "palm_r": [0, -0.7, -0.7], "elbow_r": [1, 0.2, 0.5],
    }),
    (0.58, {
        "chest_turn": [14, 62, 6], "head_turn": [4, 2, 0], "hand_r": [0.02, 0.22, -0.92], "fingers_r": [-0.3, -0.5, -0.8],
        "palm_r": [-0.3, -0.8, 0.5],
    }),
    (0.86, {"chest_turn": [10, 68, 4], "hand_r": [0.08, 0.06, -0.74], "fingers_r": [0, 0, -1], "palm_r": DOWN}),
    (1.3, PRONE),
]

STANDS = {
    "hips": [0, 0.78, 0.10], "hips_turn": [0, 24, 0], "chest_turn": [0, 40, 0], "head_turn": [0, 24, 0],
    "hand_l": [-0.28, 0.52, -0.22], "hand_r": [0.32, 0.56, -0.12], **both("fingers", [0.1, -1, -0.2]),
    "palm_l": [0.9, 0, 0.4], "palm_r": [-0.9, 0, 0.4], **both("elbow", [-0.7, 0.2, 0.8]),
    "foot_l": [-0.20, 0.08, -0.08], "foot_r": [0.20, 0.08, 0.18], "sole_l": [0, 0, 0], "sole_r": [0, 0, 0],
    **both("knee", [-0.15, 0.3, -1]),
}

# Over a sill 0.9 m high (ADR-0224: Links.hpp's kClipSill), in place as the game carries it, evenly, from 0.7 m before
# it to 0.7 m behind it: its hands go down on the sill, it lies over it on its belly, a leg comes across, the other is
# dragged after it, and it stumbles off. OVER is by its share of the way.
OVER_TIME = 2.6
OVER = [
    (0.0, STANDS),
    (0.18, {  # The sill is 0.45 before it.
        "hips": [0, 0.80, 0.02], "hips_turn": [0, 30, 0], "chest_turn": [0, 46, 0], "head_turn": [0, 14, 0],
        **both("hand", [-0.24, 0.99, -0.43]), **both("fingers", [0.1, -0.2, -1]), "palm_l": DOWN, "palm_r": DOWN,
        **both("elbow", [-0.8, 0.3, 0.7]), "foot_r": [0.19, 0.08, 0.02],
    }),
    (0.34, {  # 0.22 before it: up on its arms, the right knee rises beside it.
        "hips": [-0.03, 1.02, 0.02], "hips_turn": [6, 50, -8], "chest_turn": [4, 62, -6], "head_turn": [0, 30, 0],
        **both("hand", [-0.25, 0.97, -0.24]), "foot_l": [-0.17, 0.26, 0.24], "sole_l": [0, 45, 0],
        "foot_r": [0.32, 0.86, 0.20], "sole_r": [-20, 40, 0], "knee_r": [0.9, 0.7, -0.6],
    }),
    (0.48, {  # Astride it.
        "hips": [-0.02, 1.15, 0.02], "hips_turn": [10, 56, -10], "chest_turn": [6, 74, -8], "head_turn": [0, 42, 0],
        **both("hand", [-0.24, 0.97, -0.08]), "foot_l": [-0.18, 0.52, 0.46], "sole_l": [0, 70, 0],
        "foot_r": [0.30, 0.86, -0.30], "sole_r": [-16, 10, 0], "knee_r": [0.8, 0.6, -0.8],
    }),
    (0.64, {  # 0.2 behind it: the right foot is down, the left drags over.
        "hips": [0.04, 0.92, -0.04], "hips_turn": [4, 42, 8], "chest_turn": [0, 66, 6], "head_turn": [0, 40, 0],
        "hand_l": [-0.26, 0.98, 0.18], "hand_r": [0.34, 0.62, -0.34], "fingers_r": [0.1, -0.7, -0.7],
        "foot_r": [0.20, 0.09, -0.24], "sole_r": [-8, 0, 0], "knee_r": [0.2, 0.3, -1],
        "foot_l": [-0.24, 1.02, 0.36], "sole_l": [10, 70, 0], "knee_l": [-0.9, 0.4, -0.5],
    }),
    (0.80, {  # 0.4 behind it.
        "hips": [0.04, 0.74, -0.02], "hips_turn": [0, 34, 6], "chest_turn": [-6, 58, 4], "head_turn": [0, 34, 0],
        "hand_l": [-0.34, 0.60, -0.20], "fingers_l": [0.1, -0.8, -0.5], "foot_r": [0.19, 0.08, -0.02],
        "foot_l": [-0.22, 0.26, 0.10], "sole_l": [6, 30, 0], "knee_l": [-0.3, 0.4, -1],
    }),
    (1.0, STANDS),
]

# Down through the air, its arms up and its legs loose, and how it takes the floor: in its knees, then on its hands.
FALLS = [
    (0.0, {
        **STANDS, "hips": [0, 0.92, 0.04], "hips_turn": [0, 10, 0], "chest_turn": [0, 20, 0], "head_turn": [0, 26, 0],
        **both("hand", [-0.50, 1.30, -0.20]), **both("fingers", [-0.5, 0.6, -0.4]), **both("elbow", [-0.8, -0.5, 0.6]),
        "foot_l": [-0.17, 0.16, -0.06], "foot_r": [0.18, 0.22, 0.20], "sole_l": [0, 22, 0], "sole_r": [0, 34, 0],
    }),
    (0.3, {"hand_l": [-0.54, 1.18, -0.10], "hand_r": [0.48, 1.38, -0.24], "foot_r": [0.18, 0.18, 0.12]}),
]
LANDS = [
    (0.0, FALLS[0][1]),
    (0.12, {
        "hips": [0, 0.52, 0.18], "hips_turn": [0, 44, 0], "chest_turn": [0, 66, 0], "head_turn": [0, 30, 0],
        **both("hand", [-0.36, 0.34, -0.36]), **both("fingers", [0, -0.5, -1]), "palm_l": DOWN, "palm_r": DOWN,
        "foot_l": [-0.20, 0.08, -0.08], "foot_r": [0.20, 0.08, 0.10], "sole_l": [4, 0, 0], "sole_r": [-4, 6, 0],
    }),
    (0.26, {
        "hips": [0.02, 0.42, 0.22], "hips_turn": [0, 58, 0], "chest_turn": [4, 84, 0], "head_turn": [0, 56, 0],
        **both("hand", [-0.30, 0.06, -0.42]), "foot_r": [0.20, 0.10, 0.14], "sole_r": [-4, 24, 0],
    }),
    (0.62, {"hips": [0.02, 0.45, 0.20], "chest_turn": [-3, 80, 0], "head_turn": [6, 40, 0]}),
    (1.05, {
        "hips": [0.02, 0.64, 0.14], "hips_turn": [0, 40, 3], "chest_turn": [-4, 60, 4], "head_turn": [0, 32, 0],
        "hand_l": [-0.28, 0.40, -0.34], "hand_r": [0.32, 0.46, -0.28], **both("fingers", [0.1, -1, -0.2]),
        "palm_l": [0.9, 0, 0.4], "palm_r": [-0.9, 0, 0.4],
    }),
    (1.5, STANDS),
]

# Each with the clip that follows it, in whose first pose it ends, or the seconds after which it comes round.
CLIPS = {
    "climb_over": ([(share * OVER_TIME, pose) for share, pose in OVER], "wait"),
    "crawl": (crawling(), CRAWLS),
    "crawl_wait": (CRAWL_WAIT, 3.3),
    "crawl_attack": (CRAWL_ATTACK, "crawl_wait"),
    "fall": (FALLS, 0.6),
    "fall_front": (FALL_FRONT, "crawl_wait"),
    "get_up_front": (GET_UP_FRONT, "wait"),
    "grab": (GRAB, 1.2),
    "land": (LANDS, "wait"),
    "leap": (LEAP, "wait"),
}

# How far the jaw hangs through each clip, by its share of it, in degrees; what is not here hangs as in "wait". It gapes
# as one lunges and shuts on the bite, and is slack once down. One that comes round ends as it began, and one that is
# followed by another ends as that begins.
HANGS = 5
GAPES = {
    "wait": [(0, HANGS), (0.35, 9), (0.7, 6), (1, HANGS)],
    "walk": [(0, HANGS), (0.2, 11), (0.5, 7), (0.75, 13), (1, HANGS)],
    "hurry": [(0, 12), (0.2, 19), (0.45, 13), (0.7, 21), (1, 12)],
    "attack": [(0, HANGS), (0.22, 24), (0.42, 27), (0.52, 1), (0.7, 8), (1, HANGS)],
    "leap": [(0, HANGS), (0.3, 12), (0.5, 30), (0.85, 28), (1, HANGS)],
    "grab": [(0, 26), (0.2, 3), (0.34, 1), (0.52, 24), (0.70, 2), (0.82, 5), (1, 26)],
    "crawl": [(0, 8), (0.3, 16), (0.55, 9), (0.8, 15), (1, 8)],
    "crawl_wait": [(0, 8), (0.4, 14), (0.75, 7), (1, 8)],
    "crawl_attack": [(0, 8), (0.3, 27), (0.42, 25), (0.52, 1), (0.75, 9), (1, 8)],
    "hit": [(0, HANGS), (0.3, 19), (1, HANGS)],
    "hit_head": [(0, HANGS), (0.25, 24), (0.6, 14), (1, HANGS)],
    "hit_knockback": [(0, HANGS), (0.3, 22), (1, HANGS)],
    "die": [(0, HANGS), (0.2, 23), (0.6, 12), (1, 17)],
    "fall": [(0, 20), (0.5, 26), (1, 20)],
    "fall_front": [(0, HANGS), (0.4, 22), (0.75, 4), (1, 8)],
    "land": [(0, 20), (0.1, 2), (0.3, 14), (1, HANGS)],
    "get_up": [(0, 17), (0.4, 9), (0.7, 16), (1, HANGS)],
    "get_up_front": [(0, 14), (0.3, 7), (0.7, 17), (1, HANGS)],
}


def make(who):
    body = Body(CHARACTERS / who.removesuffix("_b") / f"{who}.gltf")
    text = body.path.read_text(encoding="utf-8")
    body.ending = text[len(text.rstrip()) :]
    body.forget()
    kept = {clip["name"] for clip in body.gltf["animations"] if clip.get("extras", {}).get("by") == DOWNS}
    lifted = body.lift("get_up") if "get_up" not in kept else 0.0
    for name, (keys, follows) in CLIPS.items():
        if name in kept:
            continue
        if name == "grab":
            keys = to_her_face(keys, body.size)
        if isinstance(follows, str):
            body.add(name, keys, follows)
        else:
            body.add(name, keys, None, loops=follows)
    if "jaw" in body.index:
        for clip in body.gltf["animations"]:
            body.gape(clip["name"], GAPES.get(clip["name"], GAPES["wait"]))
    body.save()
    print(f"{who}: {', '.join(CLIPS)}; 'get_up' lifted by {lifted * 100:.0f} cm at most")


def main():
    names = [name for name in sys.argv[1:] if not name.startswith("-")] or WHO
    check = "--check" in sys.argv
    lacking = 0
    for who in names:
        body = Body(CHARACTERS / who.removesuffix("_b") / f"{who}.gltf")
        if check:
            for name in CLIPS:
                if body.clip(name) is None:
                    print(f"{who} lacks '{name}'")
                    lacking += 1
            continue
        make(who)
    return 1 if lacking else 0


if __name__ == "__main__":
    sys.exit(main())
