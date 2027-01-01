#!/usr/bin/env python3
"""Gives her left fingers what they do when her hand goes to a thing (ADR-0239).

    python scripts/make_reach_clips.py

Adds the rest of her left upper arm, and eight clips on the left fingers alone, to the pistol's and the rifle's hands: reach_out (they open on the way),
reach_pinch (a knob between the thumb and the first two), reach_let_go (they leave it and spread), reach_take (they
close on a thing), reach_point (the first finger, for a button), reach_knob and reach_ease (a whole hand that closes on
a door's knob, and loosens as the door goes, ADR-0241) and reach_palm (flat on a door it pushes); and to the pistol's
reach_flat_r, the right hand flat on what both push. To those arms it also gives both hands' grips on a ladder (ADR-0240): grip_rung, grip_rail
and grip_open, each for _l and _r. Run it again after make_rifle_hands.py, which writes its file anew. Needs numpy and scipy.

A finger is posed by the angles its joints have in a hand, not by eye: how far it bends at the knuckle, counted from
straight, and at the next two joints. The thumb, which has no such simple hinge, and the pinch are found by least
squares: the pads of the thumb and of the first two fingers on a knob, from its two sides, nothing deeper in it than
flesh gives. Prints where in the hand's space each shape touches what it holds: those are HandReach.cpp's.
"""

import json
from pathlib import Path

import numpy as np
from scipy.interpolate import CubicHermiteSpline
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

SHARED = Path(__file__).resolve().parent.parent / "assets" / "Shared"
PISTOL = SHARED / "Weapons/pistol_9mm/pistol_9mm_hands.gltf"
RIFLE = SHARED / "Props/bolt_action_rifle_7_62/bolt_action_rifle_7_62_hands.gltf"
FINGERS = ("index", "middle", "ring", "pinky")
KNOB = 0.008
ORDER = ("index", "thumb", "middle", "ring", "pinky")
# The way a hand comes to a door's knob, as she sees the door, and how far along it that is looked at, in meters.
KNOB_COMES = (-0.75, -0.55, 0.36)
OVER_COMES = (0.10, -0.30, 0.95)
WAYS = np.linspace(0, 0.12, 9)
# The same for a small knob of furniture, and how far closed the fingers are at so many meters before it.
# A cup or a bar, as the owner takes a drawer's: palm up, the fingers side by side under it and the thumb on top.
SMALL_COMES = (-0.35, -0.6, 0.7)
SMALL_CLOSES = ((0, 0.12), (0, 0.08), (0, 0.05), (0, 0.03), (0.25, 0.018), (0.5, 0.01), (0.75, 0.004), (1, 0))
KNOB_ORDER = ("pinky", "ring", "middle", "index", "thumb")
KINDS = {5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
WIDTHS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Hands:
    """A file of hands: its bones as they were bound, and its left hand's skin as points that follow them."""

    def __init__(self, path):
        self.path = path
        self.json = json.loads(path.read_text())
        self.bin = path.parent / Path(self.json["buffers"][0]["uri"]).name
        self.data = bytearray(self.bin.read_bytes())
        nodes = self.json["nodes"]
        self.index = {node["name"]: i for i, node in enumerate(nodes)}
        skin = self.json["skins"][0]
        joints = [nodes[i]["name"] for i in skin["joints"]]
        inverse = self.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1).astype(float)
        parents = {nodes[c]["name"]: node["name"] for node in nodes for c in node.get("children", [])}
        bound = {name: np.linalg.inv(matrix) for name, matrix in zip(joints, inverse)}
        self.bones = ["hand_l"] + [f"{f}_0{k}_l" for f in ("thumb", *FINGERS) for k in (1, 2, 3)]
        self.parents = {bone: parents[bone] for bone in self.bones}
        self.local = {bone: np.linalg.inv(bound[parents[bone]]) @ bound[bone] for bone in self.bones[1:]}
        for finger in FINGERS:  # Straight along the finger: they bend about their own axis.
            for k in (2, 3):
                self.local[f"{finger}_0{k}_l"][:3, :3] = np.eye(3)
        points, owners = [], []
        for name in ("arms_gloves", "arms_skin"):
            attributes = self.json["meshes"][nodes[self.index[name]]["mesh"]]["primitives"][0]["attributes"]
            places = self.read(attributes["POSITION"]).astype(float)
            which = self.read(attributes["JOINTS_0"]).astype(int)
            most = which[np.arange(len(which)), self.read(attributes["WEIGHTS_0"]).argmax(1)]
            for bone in self.bones:
                mine = most == joints.index(bone)
                flat = np.c_[places[mine], np.ones(mine.sum())] @ inverse[joints.index(bone)].T
                points.append(flat[::3, :3])
                owners += [bone] * len(flat[::3])
        self.points, self.owners = np.concatenate(points), np.array(owners)
        self.pads = {}
        for finger in ("thumb", *FINGERS):
            mine = np.nonzero(self.owners == f"{finger}_03_l")[0]
            depth = self.points[mine, 2]
            self.pads[finger] = mine[depth > np.quantile(depth, 0.7)]

    def read(self, number):
        accessor = self.json["accessors"][number]
        view = self.json["bufferViews"][accessor["bufferView"]]
        kind, width = np.dtype(KINDS[accessor["componentType"]]), WIDTHS[accessor["type"]]
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        strides = (view.get("byteStride", kind.itemsize * width), kind.itemsize)
        values = np.ndarray((accessor["count"], width), kind, bytes(self.data), start, strides).copy()
        return values / np.iinfo(kind).max if accessor.get("normalized") else values

    def posed(self, turns):
        """The bones in the hand's space, and the skin's points, for turns of the bones from how they were bound."""
        placed = {"hand_l": np.eye(4)}
        for bone in self.bones[1:]:
            turn = np.eye(4)
            turn[:3, :3] = Rotation.from_rotvec(turns.get(bone, (0, 0, 0))).as_matrix()
            placed[bone] = placed[self.parents[bone]] @ self.local[bone] @ turn
        skin = np.empty_like(self.points)
        for bone in self.bones:
            mine = self.owners == bone
            skin[mine] = self.points[mine] @ placed[bone][:3, :3].T + placed[bone][:3, 3]
        return placed, skin

    def add(self, values, kind, store="<f4"):
        values = np.asarray(values, store)
        while len(self.data) % 4:
            self.data.append(0)
        self.json["bufferViews"].append(
            {"buffer": 0, "byteOffset": len(self.data), "byteLength": values.nbytes}
        )
        self.data += values.tobytes()
        accessor = {
            "bufferView": len(self.json["bufferViews"]) - 1,
            "componentType": 5126 if store == "<f4" else 5123,
            "count": len(values),
            "type": kind,
        }
        if kind == "SCALAR":
            accessor["min"], accessor["max"] = [values.min().item()], [values.max().item()]
        if kind == "VEC3":
            accessor["min"], accessor["max"] = values.min(0).tolist(), values.max(0).tolist()
        self.json["accessors"].append(accessor)
        return len(self.json["accessors"]) - 1

    def lengthen(self, by=0.22, side="l"):
        """An arm's skin ends halfway up the upper arm, which shows when the shoulder goes along with it."""
        mesh = self.json["meshes"][self.json["nodes"][self.index["arms_skin"]]["mesh"]]
        skin = mesh["primitives"][0]
        joints = [self.json["nodes"][i]["name"] for i in self.json["skins"][0]["joints"]]
        inverse = self.read(self.json["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
        shoulder, elbow = (
            np.linalg.inv(inverse[joints.index(b)].astype(float))[:3, 3]
            for b in (f"upperarm_{side}", f"lowerarm_{side}")
        )
        places, normals, uvs = (
            self.read(skin["attributes"][a]) for a in ("POSITION", "NORMAL", "TEXCOORD_0")
        )
        faces = self.read(skin["indices"]).reshape(-1, 3).astype(int)
        same = np.unique(np.round(places, 6), axis=0, return_inverse=True)[1].ravel()
        edges = np.concatenate([faces[:, [0, 1]], faces[:, [1, 2]], faces[:, [2, 0]]])
        whole = {tuple(edge) for edge in same[edges]}
        border = [e for e in edges if (same[e[1]], same[e[0]]) not in whole]
        border = np.array([e for e in border if np.linalg.norm(places[e] - shoulder, axis=1).max() < 0.2])
        along = (shoulder - elbow) / np.linalg.norm(shoulder - elbow)
        near = border.ravel()
        corners = np.r_[places[near], places[near] + along * by]
        first = 2 * np.arange(len(border))
        other, up = first + 1, len(near)
        # The border's edges turn the way of its own faces: the new ones go the other way along them.
        sides = np.r_[np.c_[other, first, first + up], np.c_[other, first + up, other + up]]
        # The border moves as the skin it is on does.
        bone = np.r_[
            self.read(skin["attributes"]["JOINTS_0"])[near],
            [[joints.index(f"upperarm_{side}"), 0, 0, 0]] * up,
        ]
        share = np.r_[self.read(skin["attributes"]["WEIGHTS_0"])[near], [[1.0, 0, 0, 0]] * up]
        attributes = {
            "POSITION": self.add(corners, "VEC3"),
            "NORMAL": self.add(np.tile(normals[near], (2, 1)), "VEC3"),
            "TEXCOORD_0": self.add(np.tile(uvs[near], (2, 1)), "VEC2"),
            "JOINTS_0": self.add(bone, "VEC4", "<u2"),
            "WEIGHTS_0": self.add(share, "VEC4"),
        }
        indices = self.add(sides.ravel(), "SCALAR", "<u2")
        mesh["primitives"].append(
            {"attributes": attributes, "indices": indices, "material": skin["material"]}
        )

    def clip(self, name, start, end, seconds, lag=0.12, order=ORDER):
        """From one shape to another, the fingers one after another."""
        times = np.linspace(0, seconds, 9)
        clock = self.add(times, "SCALAR")
        samplers, channels = [], []
        for bone in self.bones[1:]:
            late = lag * order.index(bone.split("_")[0]) / 4
            way = np.clip((times / seconds - late) / (1 - lag), 0, 1)
            way = way * way * (3 - 2 * way)
            turns = np.outer(1 - way, start[bone]) + np.outer(way, end[bone])
            base = Rotation.from_matrix(self.local[bone][:3, :3])
            values = (base * Rotation.from_rotvec(turns)).as_quat()
            samplers.append({"input": clock, "output": self.add(values, "VEC4"), "interpolation": "LINEAR"})
            target = {"node": self.index[bone], "path": "rotation"}
            channels.append({"sampler": len(samplers) - 1, "target": target})
        self.json["animations"].append({"name": name, "samplers": samplers, "channels": channels})

    def moves(self, name, keys, seconds, late, loop=False):
        """Through shapes at their times, each finger so much later than the one before in KNOB_ORDER; or round and
        round through them."""
        times = np.linspace(0, seconds, int(round(seconds * 40)) + 1)
        clock = self.add(times, "SCALAR")
        at = np.array([time for time, _ in keys])
        samplers, channels = [], []
        for bone in self.bones[1:]:
            own = times - late * KNOB_ORDER.index(bone.split("_")[0])
            own = own % seconds if loop else np.clip(own * seconds / (seconds - 4 * late), 0, seconds)
            shapes = np.array([shape[bone] for _, shape in keys])
            # Smooth through the shapes, and still at the first and the last of a way that ends.
            curve = CubicHermiteSpline(at, shapes, self.slopes(at, shapes, loop))
            base = Rotation.from_matrix(self.local[bone][:3, :3])
            values = (base * Rotation.from_rotvec(curve(own))).as_quat()
            samplers.append({"input": clock, "output": self.add(values, "VEC4"), "interpolation": "LINEAR"})
            target = {"node": self.index[bone], "path": "rotation"}
            channels.append({"sampler": len(samplers) - 1, "target": target})
        self.json["animations"].append({"name": name, "samplers": samplers, "channels": channels})

    @staticmethod
    def slopes(at, shapes, loop):
        """At each key, 0 where the way turns back, so that it goes past no shape."""
        steps = np.diff(shapes, axis=0) / np.diff(at)[:, None]
        slopes = np.zeros_like(shapes)
        for key in range(1, len(at) - 1):
            one, other = steps[key - 1], steps[key]
            slopes[key] = np.where(one * other > 0, 2 * one * other / (one + other + 1e-12), 0)
        if loop:
            one, other = steps[-1], steps[0]
            slopes[0] = slopes[-1] = np.where(one * other > 0, 2 * one * other / (one + other + 1e-12), 0)
        return slopes

    def hold(self, name, shape):
        """The left fingers held as a shape has them."""
        clock = self.add([0.0, 0.1], "SCALAR")
        samplers, channels = [], []
        for bone in self.bones[1:]:
            base = Rotation.from_matrix(self.local[bone][:3, :3])
            values = np.tile((base * Rotation.from_rotvec(shape[bone])).as_quat(), (2, 1))
            samplers.append({"input": clock, "output": self.add(values, "VEC4"), "interpolation": "LINEAR"})
            target = {"node": self.index[bone], "path": "rotation"}
            channels.append({"sampler": len(samplers) - 1, "target": target})
        self.json["animations"].append({"name": name, "samplers": samplers, "channels": channels})

    def mirror(self, name, shape):
        """The right hand's fingers held as the left's: her two hands are the same, seen in a mirror."""
        clock = self.add([0.0, 0.1], "SCALAR")
        samplers, channels = [], []
        for bone in self.bones[1:]:
            base = Rotation.from_matrix(self.local[bone][:3, :3])
            x, y, z, w = (base * Rotation.from_rotvec(shape[bone])).as_quat()
            values = np.tile([x, -y, -z, w], (2, 1))
            samplers.append({"input": clock, "output": self.add(values, "VEC4"), "interpolation": "LINEAR"})
            target = {"node": self.index[bone[:-1] + "r"], "path": "rotation"}
            channels.append({"sampler": len(samplers) - 1, "target": target})
        self.json["animations"].append({"name": name, "samplers": samplers, "channels": channels})


class Shapes:
    def __init__(self, hands):
        self.hands = hands
        rest = hands.posed({})[0]
        # The hand's own directions: ahead along the palm, across it to the first finger, and out of the palm.
        self.ahead = np.array([0.0, 1.0, 0.0])
        across = rest["index_01_l"][:3, 3] - rest["pinky_01_l"][:3, 3]
        across -= self.ahead * across[1]
        self.across = across / np.linalg.norm(across)
        self.out = np.cross(self.ahead, self.across)
        self.knuckle = rest["index_01_l"][:3, 3]
        self.bound = {}
        for finger in FINGERS:
            along = rest[f"{finger}_01_l"][:3, 1]
            self.bound[finger] = np.arctan2(along @ self.out, along @ self.ahead)

    def place(self, ahead, across, out):
        """A place told in centimetres from the first knuckle."""
        return self.knuckle + (self.ahead * ahead + self.across * across + self.out * out) / 100

    def fingers(self, angles):
        """Turns for each finger's bend at its knuckle and its middle joint, and its spread, in degrees."""
        turns = {}
        for finger, (knuckle, middle, spread) in zip(FINGERS, angles):
            turns[f"{finger}_01_l"] = np.array(
                [np.radians(knuckle) - self.bound[finger], 0, np.radians(spread)]
            )
            turns[f"{finger}_02_l"] = np.array([np.radians(middle), 0, 0])
            turns[f"{finger}_03_l"] = np.array([np.radians(middle * 0.55), 0, 0])
        return turns

    @staticmethod
    def apart(placed):
        """How much further from each other the fingers' two last joints are than fingers that touch."""
        return [
            max(0, np.linalg.norm(placed[f"{a}_0{k}_l"][:3, 3] - placed[f"{b}_0{k}_l"][:3, 3]) - 0.018)
            for a, b in zip(FINGERS, FINGERS[1:])
            for k in (2, 3)
        ]

    @staticmethod
    def through(placed):
        """How much nearer to each other than that they are, at the joints and the tips."""

        def places(finger):
            last = placed[f"{finger}_03_l"]
            return [placed[f"{finger}_02_l"][:3, 3], last[:3, 3], last[:3, 3] + last[:3, 1] * 0.018]

        return [
            min(0, np.linalg.norm(one - other) - 0.0165)
            for a, b in zip(FINGERS, FINGERS[1:])
            for one in places(a)
            for other in places(b)
        ]

    def together(self, angles):
        """Fingers bent as told, with the spread that has them lie beside each other."""

        def shape(x):
            return [(*bends, spread) for bends, spread in zip(angles, np.degrees(x))]

        def miss(x):
            placed = self.hands.posed(self.fingers(shape(x)))[0]
            sides = [
                (placed[f"{a}_03_l"][:3, 3] - placed[f"{b}_03_l"][:3, 3]) @ self.across - 0.018
                for a, b in zip(FINGERS, FINGERS[1:])
            ]
            return np.r_[sides, 0.004 * x]

        return shape(least_squares(miss, np.zeros(4), diff_step=1e-3).x)

    @staticmethod
    def thumb(x):
        return {
            "thumb_01_l": np.array(x[:3]),
            "thumb_02_l": np.array([x[3], 0, 0]),
            "thumb_03_l": np.array([x[4], 0, 0]),
        }

    @staticmethod
    def thumb_limits(x):
        # It turns at its root, and its two hinges bend one way only, but for a little.
        return [
            *(0.012 * np.asarray(x[:3])),
            0.006 * x[3],
            0.006 * x[4],
            0.2 * min(0, x[3] + 0.2),
            0.2 * max(0, x[3] - 0.9),
            0.2 * min(0, x[4] + 0.2),
            0.2 * max(0, x[4] - 1.2),
            *(0.2 * np.maximum(0, np.abs(x[:3]) - 0.8)),
        ]

    def with_thumb(self, angles, pad):
        """Fingers as told, and the thumb's pad at a place."""
        turns = self.fingers(angles)

        def miss(x):
            _, skin = self.hands.posed({**turns, **self.thumb(x)})
            return np.r_[skin[self.hands.pads["thumb"]].mean(0) - pad, self.thumb_limits(x)]

        found = least_squares(miss, np.zeros(5), max_nfev=80, diff_step=1e-3)
        print("   thumb misses by", round(1000 * np.linalg.norm(found.fun[:3]), 1), "mm")
        return {**turns, **self.thumb(found.x)}

    def grip(self, along, deep, sizes, grip, start, goes, thumb, wraps):
        """The whole hand round a bar: its way along and its depth in the hand's directions (ahead, across, out), half
        its two thicknesses, and where a climb's grip is on it, from its middle; where its middle starts in the hand;
        and where on it the pads of the fingers go, in its depth and to its side. The thumb does not go round it: it
        lies on its near face as a hand's does on a box it holds, its pad flat, pointing along it. thumb is where that pad is, from the
        bar's middle beside the first knuckle, and the way it points, both along the bar, in its depth and to its side.
        Returns the fingers, and where in the hand's space the grip is (FirstPerson.cpp)."""
        axes = np.stack([self.ahead, self.across, self.out], 1)
        along, deep = axes @ np.array(along, float), axes @ np.array(deep, float)
        along /= np.linalg.norm(along)
        deep = deep - along * (deep @ along)
        deep /= np.linalg.norm(deep)
        side = np.cross(along, deep)
        palm = self.hands.owners == "hand_l"
        bar = np.stack([along, deep, side], 1)
        lies, points = np.array(thumb[0], float), bar @ np.array(thumb[1], float)
        points /= np.linalg.norm(points)

        def off(points, centre):
            """How far points are out of the bar, its edges rounded."""
            x, y = (points - centre) @ deep, (points - centre) @ side
            edge = min(sizes) * 0.6
            out = np.stack([np.abs(x) - sizes[0] + edge, np.abs(y) - sizes[1] + edge])
            return np.linalg.norm(np.maximum(out, 0), axis=0) + np.minimum(out.max(0), 0) - edge

        def shape(x):
            angles = [(*np.degrees(x[2 * k : 2 * k + 2]), np.degrees(x[16 + k])) for k in range(4)]
            return {**self.fingers(angles), **self.thumb(x[8:13])}

        def miss(x, tell=False):
            centre = axes @ np.array(start) + x[13:16] * 0.1
            placed, skin = self.hands.posed(shape(x))
            goal = centre + along * ((self.knuckle - centre) @ along) + bar @ lies
            way = placed["thumb_03_l"][:3, 3] - placed["thumb_02_l"][:3, 3]
            tip = skin[self.hands.pads["thumb"]].mean(0)
            last = tip - placed["thumb_03_l"][:3, 3]
            away = off(skin, centre)
            pads = {f: np.sort(away[p])[: max(3, len(p) // 3)].mean() for f, p in self.hands.pads.items()}
            if tell:
                print("   pads off it, mm:", {f: round(1000 * g, 1) for f, g in pads.items()})
                print(
                    "   deepest in it, mm:",
                    round(-1000 * away.min(), 1),
                    "palm",
                    round(1000 * away[palm].min(), 1),
                )
                print(
                    "   bends:",
                    np.degrees(x[:8]).round().tolist(),
                    "thumb",
                    np.degrees(x[8:13]).round().tolist(),
                )
                print(
                    "   thumb's pad from where it is to lie, mm:",
                    (1000 * (tip - goal) @ bar).round(1).tolist(),
                )
                print("   thumb points", (last / np.linalg.norm(last) @ bar).round(2).tolist())
                return None
            return np.r_[
                [2 * gap for gap in pads.values()],
                2 * np.sort(away[palm])[:12].mean(),
                # Round it, and the thumb up along it.
                *(0.3 * ((skin[self.hands.pads[f]].mean(0) - centre) @ bar[:, 1:] - goes) for f in FINGERS),
                1.0 * (tip - goal),
                0.03 * (last / np.linalg.norm(last) - points),
                0.01 * (way / np.linalg.norm(way) - points),
                1.5 * np.minimum(0, away + 0.002),
                0.02 * (x[:8] - np.radians(wraps)),
                # The fingers lie close beside each other, all four, and no joint bends further than one does.
                *(0.8 * gap for gap in self.apart(placed)),
                0.004 * x[16:20],
                0.05 * (x[2:8] - x[:6]),
                0.2 * np.maximum(0, x[:8] - np.radians([85, 105] * 4)),
                0.2 * np.minimum(0, x[:8]),
                self.thumb_limits(x[8:13]),
                0.01 * x[13:16],
            ]

        found = least_squares(miss, np.r_[np.radians(wraps), np.zeros(12)], max_nfev=150, diff_step=1e-3)
        miss(found.x, True)
        centre = axes @ np.array(start) + found.x[13:16] * 0.1
        return shape(found.x), centre + deep * grip[0] + side * grip[1]

    def pinch(self):
        """The pads of the thumb and of the first two fingers on a knob; the other two bent out of the way."""
        others = [(62, 72, 0), (68, 78, 0)]
        hope = self.place(4.2, -1.2, 5.2)

        def shape(x):
            angles = [(*np.degrees(x[0:2]), 0), (*np.degrees(x[2:4]), 0), *others]
            return {**self.fingers(angles), **self.thumb(x[4:9])}

        def miss(x, tell=False):
            centre = hope + x[9:12] * 0.1
            _, skin = self.hands.posed(shape(x))
            depth = np.linalg.norm(skin - centre, axis=1) - KNOB
            gaps, sides = {}, {}
            for finger in ("thumb", "index", "middle"):
                pad = self.hands.pads[finger]
                gaps[finger] = np.sort(depth[pad])[: max(3, len(pad) // 4)].mean() + 0.001
                side = skin[pad].mean(0) - centre
                sides[finger] = side / np.linalg.norm(side)
            if tell:
                print("   pads off the knob, mm:", {f: round(1000 * g, 1) for f, g in gaps.items()})
                print("   deepest in it, mm:", round(-1000 * depth.min(), 1))
                print(
                    "   bends:",
                    np.degrees(x[:4]).round().tolist(),
                    "thumb",
                    np.degrees(x[4:9]).round().tolist(),
                )
                return None
            facing = sides["index"] + sides["middle"]
            return np.r_[
                [3 * gap for gap in gaps.values()],
                0.03 * (sides["thumb"] + facing / np.linalg.norm(facing)),
                np.minimum(0, depth + 0.0025),
                0.008 * (x[:4] - np.radians([48, 42, 54, 44])),
                self.thumb_limits(x[4:9]),
                0.02 * x[9:12],
            ]

        start = np.r_[np.radians([48, 42, 54, 44]), np.zeros(8)]
        found = least_squares(miss, start, max_nfev=120, diff_step=1e-3)
        miss(found.x, True)
        return shape(found.x), hope + found.x[9:12] * 0.1

    def doorknob(self, goes, thumb, tell=True):
        """Her whole hand on a door's round knob, come to it from its left: the thumb over its neck, between the knob
        and the door, the first two fingers round its far side and under it, and the others closed below. goes is how
        the hand lies, the way ahead along it and the way across it to its first finger, and thumb the place of the
        thumb's pad, all as she sees the door: to the right, up, and out of it towards her. Her palm is up, as the owner's own is.

        Returns the fingers, where in the hand's space the middle of the knob is, and the ways ahead and across again
        as the hand ended up, and the fingers loosened, which still lie together.
        """
        ahead, across = (np.array(v, float) for v in goes)
        ahead /= np.linalg.norm(ahead)
        across -= ahead * (across @ ahead)
        across /= np.linalg.norm(across)
        lies = np.stack([ahead, across, np.cross(ahead, across)], 1)
        axes = np.stack([self.ahead, self.across, self.out], 1)
        wraps = np.radians([48, 66, 60, 84, 62, 78, 64, 74])
        bends = np.array([0.35, 0.95])  # The thumb's two hinges.

        def seen(points, centre, tilt):
            return (points - centre) @ axes @ lies.T @ Rotation.from_rotvec(tilt).as_matrix().T

        def shape(x):
            angles = [(*np.degrees(x[2 * k : 2 * k + 2]), np.degrees(x[16 + k])) for k in range(4)]
            return {**self.fingers(angles), **self.thumb(x[8:13])}

        def miss(x, tell=False):
            centre = self.place(4.0, 0.0, 3.6) + x[13:16] * 0.1
            placed, skin = self.hands.posed(shape(x))
            q = seen(skin, centre, x[20:23])
            away = off(q)
            pads = {f: np.sort(away[p])[: max(3, len(p) // 3)].mean() for f, p in self.hands.pads.items()}
            middles = {f: q[p].mean(0) for f, p in self.hands.pads.items()}
            if tell:
                print("   pads off it, mm:", {f: round(1000 * g, 1) for f, g in pads.items()})
                print("   deepest in it, mm:", round(-1000 * away.min(), 1))
                print(
                    "   bends:",
                    np.degrees(x[:8]).round().tolist(),
                    "thumb",
                    np.degrees(x[8:13]).round().tolist(),
                )
                print("   thumb's pad at, mm:", (1000 * middles["thumb"]).round().tolist())
                print("   tilted by:", np.degrees(x[20:23]).round().tolist())
                return None
            return np.r_[
                2 * pads["thumb"],
                2 * pads["index"],
                2 * pads["middle"],
                1.2 * (middles["thumb"] - np.array(thumb)),
                # All of the thumb's end is over the neck.
                2.0 * min(0, seen(placed["thumb_03_l"][:3, 3], centre, x[20:23])[1] - 0.018),
                # The first finger hooks round its far side, where the thumb's tip comes down to it; the second is
                # under it, and the others under that one, closed.
                0.6 * (middles["index"] - np.array([0.032, -0.008, -0.012])),
                0.6 * (middles["middle"] - np.array([0.012, -0.034, 0.002])),
                0.6 * (middles["ring"] - middles["middle"] + 0.017 * across),
                0.6 * (middles["pinky"] - middles["ring"] + 0.016 * across + 0.004 * ahead),
                1.5 * np.minimum(0, away + 0.002),
                0.015 * (x[:8] - wraps),
                0.02 * (x[11:13] - bends),
                *(0.8 * gap for gap in self.apart(placed)),
                # No finger through another.
                *(1.0 * gap for gap in self.through(placed)),
                0.004 * x[16:20],
                0.2 * np.maximum(0, x[:8] - np.radians([85, 105] * 4)),
                0.2 * np.minimum(0, x[:8]),
                self.thumb_limits(x[8:13]),
                0.01 * (x[13:16] - hope),
                0.15 * x[20:23],
            ]

        hope = (np.array([0.027, 0.070, 0.047]) - self.place(4.0, 0.0, 3.6)) * 10
        start = np.r_[wraps, np.zeros(5), hope, np.zeros(7)]
        found = least_squares(miss, start, max_nfev=150, diff_step=1e-3).x
        miss(found, tell)
        ended = Rotation.from_rotvec(found[20:23]).as_matrix() @ lies
        centre = self.place(4.0, 0.0, 3.6) + found[13:16] * 0.1
        loose = found.copy()
        loose[:8] *= np.array([0.9, 0.8] * 4)
        loose[11:13] *= 0.5
        opens = self.opens(shape, centre, ended)
        return shape(found), centre, ended, shape(loose), opens

    def over(self, ahead, across):
        """Her whole hand on a door's round knob from before it, as one on her left is taken: the palm over its face,
        the fingers over the top of it and the thumb on its near side, all with their ends behind its rim. The ways
        and what comes back are as doorknob's."""
        ahead, across = np.array(ahead, float), np.array(across, float)
        ahead /= np.linalg.norm(ahead)
        across -= ahead * (across @ ahead)
        across /= np.linalg.norm(across)
        lies = np.stack([ahead, across, np.cross(ahead, across)], 1)
        axes = np.stack([self.ahead, self.across, self.out], 1)
        # Round the rim from her right, in degrees, and how far back of its middle.
        round_ = {"thumb": -28, "index": 68, "middle": 100, "ring": 131, "pinky": 161}
        rims = {
            f: np.r_[0.031 * np.cos(np.radians(a)), 0.031 * np.sin(np.radians(a)), -0.013]
            for f, a in round_.items()
        }
        wraps = np.radians([42, 42, 46, 46, 48, 46, 50, 44])

        def shape(x):
            angles = [(*np.degrees(x[2 * k : 2 * k + 2]), np.degrees(x[16 + k])) for k in range(4)]
            return {**self.fingers(angles), **self.thumb(x[8:13])}

        def miss(x, tell=False):
            centre = start_at + x[13:16] * 0.1
            placed, skin = self.hands.posed(shape(x))
            q = (skin - centre) @ axes @ lies.T @ Rotation.from_rotvec(x[20:23]).as_matrix().T
            away = off(q)
            pads = {f: np.sort(away[p])[: max(3, len(p) // 3)].mean() for f, p in self.hands.pads.items()}
            middles = {f: q[p].mean(0) for f, p in self.hands.pads.items()}
            if tell:
                print("   pads off it, mm:", {f: round(1000 * g, 1) for f, g in pads.items()})
                print("   deepest in it, mm:", round(-1000 * away.min(), 1))
                print("   bends:", np.degrees(x[:8]).round().tolist(), np.degrees(x[16:20]).round().tolist())
                print(
                    "   thumb",
                    np.degrees(x[8:13]).round().tolist(),
                    "tilted",
                    np.degrees(x[20:23]).round().tolist(),
                )
                print("   pads at, mm:", {f: (1000 * m).round().tolist() for f, m in middles.items()})
                return None
            palm = np.sort(away[self.hands.owners == "hand_l"])[:20].mean()
            return np.r_[
                [2.0 * pads[f] for f in round_],
                *(0.5 * (middles[f] - rims[f]) for f in round_),
                0.7 * (palm - 0.004),
                1.5 * np.minimum(0, away + 0.002),
                0.01 * (x[:8] - wraps),
                *(0.8 * gap for gap in self.apart(placed)),
                *(1.0 * gap for gap in self.through(placed)),
                0.004 * x[16:20],
                0.3 * np.maximum(0, np.abs(x[16:20]) - 0.22),
                0.2 * np.maximum(0, x[:8] - np.radians([80, 90] * 4)),
                0.2 * np.minimum(0, x[:8]),
                self.thumb_limits(x[8:13]),
                0.005 * x[13:16],
                0.08 * x[20:23],
            ]

        start_at = self.place(1.0, 0.0, 4.6)
        best = None
        for thumb in (
            [0, 0, 0],
            [0.5, 0, 0],
            [-0.5, 0, 0],
            [0, 0.5, 0],
            [0, -0.5, 0],
            [0, 0, 0.5],
            [0, 0, -0.5],
        ):
            start = np.r_[wraps, thumb, 0.3, 0.3, np.zeros(10)]
            found = least_squares(miss, start, max_nfev=60, diff_step=1e-3)
            best = found if best is None or found.cost < best.cost else best
        found = best.x
        miss(found, True)
        ended = Rotation.from_rotvec(found[20:23]).as_matrix() @ lies
        centre = start_at + found[13:16] * 0.1
        loose = found.copy()
        loose[:8] *= np.array([0.88, 0.8] * 4)
        loose[11:13] *= 0.6
        return (
            shape(found),
            centre,
            ended,
            shape(loose),
            self.opens(shape, centre, ended, OVER_COMES, shape(found)),
        )

    def opens(self, shape, centre, lies, comes=KNOB_COMES, grasp=None):
        """The hand open as it comes to the knob and as it goes from it, along a way: nothing of it meets the
        knob or the door on the way; nor, for a grasp, as the fingers close on it, all opened alike."""
        axes = np.stack([self.ahead, self.across, self.out], 1)
        way = np.array(comes) / np.linalg.norm(comes)
        bends = np.radians(
            [20, 16, 23, 20, 27, 24, 31, 28] if grasp is None else [14, 40, 15, 42, 18, 43, 22, 44]
        )

        def miss(x):
            full = np.r_[x[:13], np.zeros(3), x[13:17]]
            placed, skin = self.hands.posed(shape(full))
            q = (skin - centre) @ axes @ lies.T
            # Every other point will do: the skin is fine.
            into = [np.sort(np.minimum(0, off(q[::2] + way * far) - 0.003))[:25] for far in WAYS]
            if grasp is not None:
                for share in (0.3, 0.6, 0.85):
                    closing = self.hands.posed(mixed(shape(full), grasp, share))[1]
                    there = off((closing[::2] - centre) @ axes @ lies.T)
                    into.append(np.sort(np.minimum(0, there + 0.002))[:25])
                into.append(0.05 * (x[2:8] - x[:6]))
            return np.r_[
                2.0 * np.concatenate(into),
                0.02 * (x[:8] - bends),
                0.01 * x[13:17],
                *(0.8 * gap for gap in self.apart(placed)),
                # A finger goes aside by little.
                0.3 * np.maximum(0, np.abs(x[13:17]) - 0.12),
                0.2 * np.minimum(0, x[:8]),
                self.thumb_limits(x[8:13]),
            ]

        best = None
        for thumb in (
            [0, 0, 0],
            [0.5, 0, 0],
            [-0.5, 0, 0],
            [0, 0.5, 0],
            [0, -0.5, 0],
            [0, 0, 0.5],
            [0, 0, -0.5],
        ):
            start = np.r_[bends, thumb, 0.1, 0.1, np.zeros(4)]
            found = least_squares(miss, start, max_nfev=40, diff_step=1e-3)
            best = found if best is None or found.cost < best.cost else best
        full = np.r_[best.x[:13], np.zeros(3), best.x[13:17]]
        q = (self.hands.posed(shape(full))[1] - centre) @ axes @ lies.T
        print("   open, deepest on its way, mm:", [round(-1000 * off(q + way * f).min(), 1) for f in WAYS])
        if grasp is not None:
            ways = [self.hands.posed(mixed(shape(full), grasp, t))[1] for t in np.linspace(0, 1, 9)]
            ways = [round(-1000 * off((q - centre) @ axes @ lies.T).min(), 1) for q in ways]
            print("   deepest as it closes, mm:", ways)
        print("   open:", np.degrees(best.x).round().tolist())
        return shape(full)

    def small(
        self,
        radius,
        depth,
        lies_so=((0.5, 0.2, -0.84), (0.55, 0.8, 0.25)),
        others=None,
        pulled=None,
        sides=None,
        at=(3.3, -0.3, 4.2),
        bends=(52, 72),
        tell=True,
    ):
        """A small round knob of furniture, taken as the owner takes one: the thumb over it, the first finger hooked
        under it and behind, the back of the hand to her eyes, and the other fingers half curled side by side. The
        knob's middle is so far out of the front. As doorknob, and then the other fingers in a loose fist as she pulls.
        """
        ahead, across = (np.array(way) for way in lies_so)
        ahead /= np.linalg.norm(ahead)
        across -= ahead * (across @ ahead)
        across /= np.linalg.norm(across)
        lies = np.stack([ahead, across, np.cross(ahead, across)], 1)
        axes = np.stack([self.ahead, self.across, self.out], 1)
        beside = lambda angles: self.together([angles[0], *angles])[1:]
        others = beside(others or [(54, 50), (52, 50), (48, 48)])
        sides = {
            f: np.array(way)
            for f, way in zip(
                ("thumb", "index"),
                sides or ((0.1, 0.8, 0.55), (0.2, -0.85, -0.5 if depth > 0.01 else 0.3)),
            )
        }

        def off_it(q):
            round_ = np.hypot(q[:, 0], q[:, 1])
            knob = np.hypot(np.maximum(round_ - radius + 0.009, 0), q[:, 2] - 0.001) - 0.009
            return np.minimum(np.minimum(knob, np.maximum(round_ - 0.4 * radius, q[:, 2])), q[:, 2] + depth)

        def shape(x, rest=others):
            first = (*np.degrees(x[0:2]), np.degrees(x[2]))
            return {**self.fingers([first, *rest]), **self.thumb(x[3:8])}

        def seen(points, x):
            centre = self.place(*at) + x[8:11] * 0.1
            return (points - centre) @ axes @ lies.T @ Rotation.from_rotvec(x[11:14]).as_matrix().T

        def miss(x, tell=False):
            placed, skin = self.hands.posed(shape(x))
            q = seen(skin, x)
            away = off_it(q)
            pads = self.hands.pads
            gaps = {f: np.sort(away[pads[f]])[: max(3, len(pads[f]) // 3)].mean() for f in sides}
            middles = {f: q[pads[f]].mean(0) for f in sides}
            if tell:
                print("   pads off it, mm:", {f: round(1000 * g, 1) for f, g in gaps.items()})
                print("   deepest in it, mm:", round(-1000 * away.min(), 1), self.hands.owners[away.argmin()])
                print(
                    "   index",
                    np.degrees(x[:3]).round().tolist(),
                    "thumb",
                    np.degrees(x[3:8]).round().tolist(),
                )
                print("   tilted by:", np.degrees(x[11:14]).round().tolist())
                print("   pads at, mm:", {f: (1000 * m).round().tolist() for f, m in middles.items()})
                return None
            return np.r_[
                [3 * gap for gap in gaps.values()],
                *(
                    0.035 * (middles[f] / np.linalg.norm(middles[f]) - s / np.linalg.norm(s))
                    for f, s in sides.items()
                ),
                1.5 * np.minimum(0, away + 0.0015),
                0.01 * (x[:2] - np.radians(bends)),
                0.06 * (x[7] - 0.75),
                0.02 * x[2],
                0.3 * max(0, abs(x[2]) - 0.15),
                *(1.0 * gap for gap in self.through(placed)),
                0.3 * np.minimum(0, x[:2]),
                0.3 * np.maximum(0, x[:2] - np.radians([80, 95])),
                self.thumb_limits(x[3:8]),
                0.01 * x[8:11],
                0.09 * x[11:14],
            ]

        best = None
        for thumb in (
            [0, 0, 0],
            [0.5, 0, 0],
            [-0.5, 0, 0],
            [0, 0.5, 0],
            [0, -0.5, 0],
            [0, 0, 0.5],
            [0, 0, -0.5],
        ):
            start = np.r_[np.radians([48, 58, 0]), thumb, 0.2, 0.3, np.zeros(6)]
            found = least_squares(miss, start, max_nfev=80, diff_step=1e-3)
            best = found if best is None or found.cost < best.cost else best
        x = best.x
        miss(x, tell)
        ended = Rotation.from_rotvec(x[11:14]).as_matrix() @ lies
        centre = self.place(*at) + x[8:11] * 0.1
        grasp, pulls = shape(x), shape(x, beside(pulled or [(64, 72), (66, 74), (66, 74)]))
        # Open before it, and closing over the last of the way: nothing of it meets the knob or the front.
        trail = [(38, 48, 0), (42, 52, -2), (44, 54, -4)]
        way = np.array(SMALL_COMES) / np.linalg.norm(SMALL_COMES)

        def clear(y, tell=False):
            under = shape(np.r_[y, x[8:]], trail)
            into = []
            for share, far in SMALL_CLOSES:
                skin = self.hands.posed(mixed(under, grasp, share))[1][:: 1 if tell else 2]
                away = off_it(seen(skin, x) + way * far)
                into.append(np.sort(np.minimum(0, away - (0.002 if share < 0.1 else -0.0015)))[:25])
            if tell:
                print("   open", np.degrees(y).round().tolist())
                print("   deepest as it comes, mm:", [round(-1000 * i[0], 1) for i in into])
            return np.r_[
                2.0 * np.concatenate(into),
                0.02 * (y[:2] - np.radians([26, 34])),
                0.02 * y[2],
                0.2 * np.minimum(0, y[:2]),
                0.01 * (y[3:8] - x[3:8] * 0.5),
                self.thumb_limits(y[3:8]),
            ]

        under = least_squares(clear, np.r_[x[:2] * 0.7, x[2:8]], max_nfev=40, diff_step=1e-3).x
        clear(under, tell)
        under = shape(np.r_[under, x[8:]], trail)
        return grasp, centre, ended, pulls, under

    def lid(self, tell=True):
        """A lid that has nothing to hold: her palm up, the fingers' ends under its edge, side by side, and the thumb on
        the front of it. As small, about a place on its front 3 cm over the edge."""
        ahead, across = np.array([0.25, 0.3, -0.92]), np.array([-1.0, 0.15, 0.0])
        ahead /= np.linalg.norm(ahead)
        across -= ahead * (across @ ahead)
        across /= np.linalg.norm(across)
        lies = np.stack([ahead, across, np.cross(ahead, across)], 1)
        axes = np.stack([self.ahead, self.across, self.out], 1)
        edge = -0.031
        at = {"index": -0.027, "middle": -0.008, "ring": 0.011, "pinky": 0.029}

        def shape(x):
            angles = [(*np.degrees(x[2 * k : 2 * k + 2]), np.degrees(x[13 + k])) for k in range(4)]
            return {**self.fingers(angles), **self.thumb(x[8:13])}

        def seen(points, x):
            centre = self.place(7.5, -2.5, 5.5) + x[17:20] * 0.1
            return (points - centre) @ axes @ lies.T @ Rotation.from_rotvec(x[20:23]).as_matrix().T

        bends = np.radians([22, 28, 24, 30, 26, 32, 28, 34])

        def miss(x, tell=False):
            placed, skin = self.hands.posed(shape(x))
            q = seen(skin, x)
            pads = self.hands.pads
            tips = {f: q[pads[f]].mean(0) for f in pads}
            front = {f: np.sort(q[pads[f], 2])[:3].mean() for f in pads}
            if tell:
                print("   pads at, mm:", {f: (1000 * m).round().tolist() for f, m in tips.items()})
                print("   deepest in it, mm:", round(-1000 * q[:, 2].min(), 1))
                print("   bends", np.degrees(x[:8]).round().tolist(), np.degrees(x[8:17]).round().tolist())
                print("   tilted by:", np.degrees(x[20:23]).round().tolist())
                return None
            return np.r_[
                [1.5 * front[f] for f in pads],
                [1.0 * (tips[f][0] - x_) for f, x_ in at.items()],
                [1.5 * (tips[f][1] - edge - 0.002) for f in at],
                0.8 * (tips["thumb"][:2] - np.array([-0.052, 0.0])),
                1.5 * np.minimum(0, np.sort(q[:, 2])[:40] + 0.0015),
                0.03 * (x[:8] - bends),
                *(1.0 * gap for gap in self.through(placed)),
                0.02 * x[13:17],
                0.3 * np.minimum(0, x[:8]),
                self.thumb_limits(x[8:13]),
                0.01 * x[17:20],
                0.05 * x[20:23],
            ]

        x = least_squares(miss, np.r_[bends, np.zeros(15)], max_nfev=80, diff_step=1e-3).x
        miss(x, tell)
        ended = Rotation.from_rotvec(x[20:23]).as_matrix() @ lies
        centre = self.place(7.5, -2.5, 5.5) + x[17:20] * 0.1
        lifts, under = x.copy(), x.copy()
        lifts[:8] *= np.array([1.18, 1.12] * 4)
        under[:8] *= np.array([0.6, 0.5] * 4)
        under[8:13] *= 0.3
        return shape(x), centre, ended, shape(lifts), shape(under)

    def hook(self, held, lies_so, at, bends, thumb, comes, closes, tell=True):
        """Her fingers hooked behind something, side by side, their pads on the back of it, and the thumb on its front:
        up into a cup, or round the edge of a door that stands ajar. held is how far points are out of it, lies_so how
        the hand lies, at where the fingers' pads go, across it, and how far each is from the next, and thumb where
        the thumb's goes, all as small has it. As small, and then the fingers closed on it as she pulls."""
        ahead, across = (np.array(way, float) for way in lies_so)
        ahead /= np.linalg.norm(ahead)
        across -= ahead * (across @ ahead)
        across /= np.linalg.norm(across)
        lies = np.stack([ahead, across, np.cross(ahead, across)], 1)
        axes = np.stack([self.ahead, self.across, self.out], 1)
        first, step = (np.array(v, float) for v in at)
        goes = {f: first + step * k for k, f in enumerate(FINGERS)}
        bends = np.radians(bends)
        hope = self.place(7.0, -1.0, 4.0)
        # Skin of the fingers, which is to stay behind it, however thin it is.
        hooks = np.isin(self.hands.owners, [f"{f}_0{k}_l" for f in FINGERS for k in (2, 3)])

        def shape(x):
            angles = [(*np.degrees(x[2 * k : 2 * k + 2]), np.degrees(x[13 + k])) for k in range(4)]
            return {**self.fingers(angles), **self.thumb(x[8:13])}

        def seen(points, x):
            return (
                (points - hope - x[17:20] * 0.1)
                @ axes
                @ lies.T
                @ Rotation.from_rotvec(x[20:23]).as_matrix().T
            )

        def miss(x, tell=False):
            placed, skin = self.hands.posed(shape(x))
            q = seen(skin, x)
            away = held(q, hooks)
            pads = self.hands.pads
            middles = {f: q[pads[f]].mean(0) for f in pads}
            gaps = {f: np.sort(away[pads[f]])[: max(3, len(pads[f]) // 3)].mean() for f in pads}
            if tell:
                print("   pads at, mm:", {f: (1000 * m).round().tolist() for f, m in middles.items()})
                print("   pads off it, mm:", {f: round(1000 * g, 1) for f, g in gaps.items()})
                print("   deepest in it, mm:", round(-1000 * away.min(), 1), self.hands.owners[away.argmin()])
                print("   bends", np.degrees(x[:8]).round().tolist(), np.degrees(x[8:17]).round().tolist())
                print("   tilted by:", np.degrees(x[20:23]).round().tolist())
                return None
            return np.r_[
                [1.5 * gap for gap in gaps.values()],
                *(0.8 * (middles[f] - goes[f]) for f in FINGERS),
                0.8 * (middles["thumb"] - np.array(thumb)),
                1.5 * np.minimum(0, np.sort(away)[:60] + 0.0012),
                0.025 * (x[:8] - bends),
                *(1.0 * gap for gap in self.through(placed)),
                *(0.5 * gap for gap in self.apart(placed)),
                0.02 * x[13:17],
                0.3 * np.minimum(0, x[:8]),
                0.3 * np.maximum(0, x[:8] - np.radians([85, 100] * 4)),
                self.thumb_limits(x[8:13]),
                0.05 * x[20:23],
            ]

        # It starts where its fingers are about there.
        rest = np.r_[bends, np.zeros(15)]
        pads_at = seen(self.hands.posed(shape(rest))[1], rest)
        there = np.mean([pads_at[self.hands.pads[f]].mean(0) - goes[f] for f in FINGERS], 0)
        there = (axes @ lies.T @ there) * 10
        best = None
        for start in (
            [0, 0, 0],
            [0.5, 0, 0],
            [-0.5, 0, 0],
            [0, 0.5, 0],
            [0, -0.5, 0],
            [0, 0, 0.5],
            [0, 0, -0.5],
        ):
            found = least_squares(
                miss,
                np.r_[bends, start, 0.2, 0.3, np.zeros(4), there, np.zeros(3)],
                max_nfev=60,
                diff_step=1e-3,
            )
            best = found if best is None or found.cost < best.cost else best
        x = best.x
        miss(x, tell)
        ended = Rotation.from_rotvec(x[20:23]).as_matrix() @ lies
        centre = hope + x[17:20] * 0.1
        pulls = x.copy()
        pulls[:8] *= np.array([1.03, 1.05] * 4)
        grasp, way = shape(x), np.array(comes) / np.linalg.norm(comes)

        def clear(y, tell=False):
            under = shape(np.r_[y, x[13:]])
            into = []
            for share, far in closes:
                skin = self.hands.posed(mixed(under, grasp, share))[1][:: 1 if tell else 2]
                into.append(
                    np.sort(
                        np.minimum(
                            0,
                            held(seen(skin, x) + way * far, hooks[:: 1 if tell else 2])
                            - (0.002 if share < 0.1 else -0.0012),
                        )
                    )[:25]
                )
            if tell:
                print("   open", np.degrees(y).round().tolist())
                print("   deepest as it comes, mm:", [round(-1000 * i[0], 1) for i in into])
            return np.r_[
                2.0 * np.concatenate(into),
                0.02 * (y[:8] - x[:8] * 0.75),
                0.2 * np.minimum(0, y[:8]),
                0.01 * (y[8:13] - x[8:13] * 0.5),
                self.thumb_limits(y[8:13]),
            ]

        under = least_squares(clear, np.r_[x[:8] * 0.75, x[8:13] * 0.5], max_nfev=40, diff_step=1e-3).x
        clear(under, tell)
        return grasp, centre, ended, shape(pulls), shape(np.r_[under, x[13:]])

    def palm(self):
        """A palm that pushes a door: flat, its fingers a little bent, the three last together and the first and the
        thumb apart from them, as the owner's own is."""

        def shape(x):
            angles = [(*np.degrees(x[2 * k : 2 * k + 2]), np.degrees(x[13 + k])) for k in range(4)]
            return {**self.fingers(angles), **self.thumb(x[8:13])}

        def miss(x):
            placed, skin = self.hands.posed(shape(x))
            heel = np.quantile(skin[self.hands.owners == "hand_l"] @ self.out, 0.97)
            tips = {f: skin[p].mean(0) for f, p in self.hands.pads.items()}
            ways = {f: tips[f] - placed[f"{f}_01_l"][:3, 3] for f in tips}
            aside = {f: np.arctan2(w @ self.across, w @ self.ahead) for f, w in ways.items()}
            return np.r_[
                [1.0 * (tips[f] @ self.out - heel) for f in tips],
                [
                    0.03 * (aside[f] - np.radians(a))
                    for f, a in (("thumb", 48), ("index", 15), ("middle", -4), ("ring", -3), ("pinky", -2))
                ],
                0.01 * (x[:8] - np.radians([4, 8] * 4)),
                0.2 * np.minimum(0, x[:8]),
                self.thumb_limits(x[8:13]),
            ]

        found = least_squares(miss, np.r_[np.radians([4, 8] * 4), np.zeros(9)], max_nfev=150, diff_step=1e-3)
        print("   off flat, mm:", (1000 * found.fun[:5]).round(1).tolist())
        return shape(found.x)


def cup(q, hooks):
    """How far points are out of a drawer's cup and the front it is on: a shell that is closed above and open below,
    as the painted cabinet's are. From its middle: to the right, up, and out of the front."""
    size = np.array([0.054, 0.0405, 0.0315])
    from_ = q - np.array([0.0, -0.021, -0.021])
    over = np.maximum(from_, [-1, 0, 0])
    far = np.linalg.norm(over / size, axis=1) + 1e-9
    off_ = far * (far - 1) / (np.linalg.norm(over / size**2, axis=1) + 1e-9)
    shell = np.maximum(np.abs(off_ + 0.0013) - 0.0013, 0)
    inside = np.where(hooks, -(off_ + 0.0026), np.abs(off_ + 0.0013) - 0.0013)
    under = np.minimum(from_[:, 1], 0)
    shell = np.where(under < 0, np.hypot(shell, under), inside)
    return np.minimum(shell, from_[:, 2])


def leaf(q, _, thick=0.025):
    """How far points are out of a door that stands ajar, about a place on its front at its free edge, from which it goes
    on to the right."""
    out = np.stack([-q[:, 0], np.abs(q[:, 2] + thick / 2) - thick / 2])
    return np.linalg.norm(np.maximum(out, 0), axis=0) + np.minimum(out.max(0), 0)


# The ways of a hand that hooks: palm up, under a cup; and its palm to a door on its right.
HOOKS = {
    "cup": {
        "held": cup,
        "lies_so": ((0.1, 0.22, -0.95), (-1.0, 0.12, 0.0)),
        "at": ((-0.027, -0.008, -0.004), (0.0175, 0.0, 0.0)),
        "bends": (38, 48, 42, 50, 44, 50, 46, 50),
        "thumb": (-0.030, 0.010, 0.012),
        "comes": (0.05, -0.8, 0.45),
        "closes": ((0, 0.12), (0, 0.06), (0, 0.03), (0.3, 0.015), (0.7, 0.004), (0.9, 0.0)),
    },
    "edge": {
        "held": leaf,
        "lies_so": ((0.25, 0.3, -0.92), (-0.1, 0.95, 0.3)),
        "at": ((0.022, 0.026, -0.031), (0.0, -0.0175, 0.0)),
        "bends": (34, 46, 38, 48, 40, 50, 42, 50),
        "thumb": (0.022, 0.030, 0.008),
        "comes": (-0.75, -0.3, 0.6),
        "closes": ((0, 0.12), (0, 0.06), (0, 0.03), (0.3, 0.015), (0.7, 0.004), (0.9, 0.0)),
    },
}


def mixed(one, other, share, only=FINGERS + ("thumb",)):
    """A shape so far on the way from one to another, or past it, for the fingers named; the others as the first."""
    return {b: one[b] + (other[b] - one[b]) * (share if b.split("_")[0] in only else 0) for b in one}


def off(q):
    """How far points are out of the door and all that is on it: the manor's knobs, in meters from what
    game::FindKnob says is their middle."""
    round_, out = np.hypot(q[:, 0], q[:, 1]), q[:, 2]
    knob = np.hypot(np.maximum(round_ - 0.011, 0), out + 0.0105) - 0.017
    neck = np.maximum(round_ - 0.010, out + 0.0105)
    plate = np.maximum(round_ - 0.034, out + 0.0565)
    return np.minimum(np.minimum(knob, neck), np.minimum(plate, out + 0.0595))


def main():
    pistol = Hands(PISTOL)
    shapes = Shapes(pistol)
    print("rest")
    rest = shapes.with_thumb(
        [(18, 22, 0), (24, 27, 0), (30, 31, 0), (35, 33, 0)], shapes.place(-1.0, 1.0, 3.2)
    )
    print("loose")
    loose = shapes.with_thumb(
        [(38, 52, 0), (45, 57, 0), (51, 59, 0), (55, 58, 0)], shapes.place(0.6, 0.6, 3.4)
    )
    print("pinch")
    pinch, knob = shapes.pinch()
    # On the way to it the fingers are half open, and the thumb already faces them.
    ready = {
        bone: turn * (0.45 if bone.startswith("thumb") else 1)
        for bone, turn in {
            **pinch,
            **shapes.fingers([(28, 30, 3), (32, 32, 0), (40, 46, 0), (46, 50, 0)]),
        }.items()
    }
    print("spread")
    spread = shapes.with_thumb(
        [(8, 16, 5), (12, 18, 1), (18, 22, -3), (22, 25, -7)], shapes.place(-0.6, 2.6, 3.4)
    )
    take = {**pinch, **shapes.fingers([(50, 50, 0), (54, 54, 0), (57, 57, 0), (60, 58, 0)])}
    print("flat on things")
    lying = shapes.with_thumb(
        [(3, 7, 8), (5, 9, 2), (9, 12, -4), (14, 15, -10)], shapes.place(-0.4, 3.4, 2.6)
    )
    print("point")
    point = shapes.with_thumb(
        [(10, 14, 0), (66, 84, 0), (70, 88, 0), (72, 86, 0)], shapes.place(1.4, -1.0, 4.4)
    )
    tip = pistol.posed(point)[1][pistol.pads["index"]].mean(0)
    held = pistol.posed(take)[1]
    held = np.mean([held[pistol.pads[f]].mean(0) for f in ("thumb", "index", "middle")], axis=0)
    into = pistol.posed(spread)[1][pistol.pads["middle"]].mean(0)
    print("knob")
    knob_goes, knob_thumb = ((0.92, 0.15, -0.36), (-0.3, 0.72, -0.6)), (0.014, 0.018, -0.029)
    grasp, in_hand, lies, eased, under = shapes.doorknob(knob_goes, knob_thumb)
    below = (grasp, eased, under)
    axes = np.stack([shapes.ahead, shapes.across, shapes.out])
    side = np.array([-0.0411, 0.0208, 0.0414])  # kBoneAcrossPalm of FirstPerson.cpp.
    print("knob from over it")
    over = shapes.over((-0.12, 0.58, -0.8), (1, 0.05, 0))
    furniture = {}
    for name, grip in (
        ("small", (0.014, 0.016)),
        ("wide", (0.021, 0.018)),
        ("edge", None),
        ("cup", None),
        ("lid", None),
    ):
        print(name)
        furniture[name] = (
            shapes.small(*grip) if grip else shapes.hook(**HOOKS[name]) if name in HOOKS else shapes.lid()
        )
    grips = [("knob", in_hand, lies), ("knob from over it", *over[1:3])]
    for name, at, way in grips + [(name, *grip[1:3]) for name, grip in furniture.items()]:
        ways = (("way", at), ("across", side), ("points", shapes.ahead))
        seen = {n: (way @ axes @ v / np.linalg.norm(v)).round(3).tolist() for n, v in ways}
        print("on a door's", name, at.round(4).tolist(), seen)
    print("palm")
    palm = shapes.palm()
    print("palm: across", shapes.across.round(4).tolist(), "out", shapes.out.round(4).tolist())
    for name, place in (("knob", knob), ("taken", held), ("tip", tip), ("into", into)):
        print(name, place.round(4).tolist())
    # As a climb holds a ladder (Climb::OnRung and OnRail): the rung's depth is towards her, out of the back of her hand;
    # the rail's is along her fingers, and its outer side is under her palm.
    # On the way from one to the next the hand is open, its fingers still together.
    print("open")
    opened = shapes.with_thumb(
        shapes.together([(22, 24), (23, 26), (24, 27), (26, 28)]), shapes.place(0.6, 3.0, 2.6)
    )
    print("rung")
    rung, on_rung = shapes.grip(
        (0.55, 0.835, 0),
        (-0.59, 0.389, -0.707),
        (0.015, 0.015),
        (0.018, 0),
        (0.07, -0.01, 0.024),
        (-0.016, 0.004),
        ((0.045, 0.014, 0.004), (0.98, -0.1, 0)),
        [50, 80] * 4,
    )
    print("rail")
    rail, on_rail = shapes.grip(
        (0.8, 0.6, 0),
        (-0.491, 0.655, -0.574),
        (0.035, 0.02),
        (0.015, -0.02),
        (0.06, -0.01, 0.035),
        (-0.034, 0.006),
        ((0.03, 0.035, 0.002), (0.96, 0, 0.27)),
        [42, 50] * 4,
    )
    print("on rung", on_rung.round(4).tolist(), "on rail", on_rail.round(4).tolist())
    for hands in (pistol, Hands(RIFLE)):
        clips = [clip["name"] for clip in hands.json["animations"]]
        if "reach_out" not in clips:
            hands.lengthen()
            hands.clip("reach_out", rest, ready, 0.24)
            hands.clip("reach_pinch", ready, pinch, 0.10, 0.2)
            hands.clip("reach_let_go", pinch, spread, 0.16)
            hands.clip("reach_take", spread, take, 0.16, 0.25)
            hands.clip("reach_point", rest, point, 0.2)
            # The fingers trail as the hand leaves, open wider than they need, and close one after another with the
            # thumb last; on the knob they shift, and no hand that leads a door is still.
            for kind, grasp, eased, under in (("", *below), ("_over", over[0], over[3], over[4])):
                trail, wide = mixed(rest, under, -0.35), mixed(rest, under, 1.18)
                hands.moves(
                    f"reach_under{kind}", [(0, rest), (0.08, trail), (0.19, wide), (0.28, under)], 0.28, 0.008
                )
                firm, slack = mixed(grasp, eased, -0.1, ("ring", "pinky")), mixed(grasp, eased, 0.3)
                keys = [
                    (0, under),
                    (0.2, mixed(under, grasp, 0.85)),
                    (0.27, grasp),
                    (0.4, firm),
                    (0.55, slack),
                ]
                hands.moves(f"reach_knob{kind}", keys, 0.55, 0.02)
                hands.moves(
                    f"reach_ease{kind}",
                    [(0, slack), (0.22, mixed(grasp, eased, 1.15)), (0.4, eased)],
                    0.4,
                    0.03,
                )
                shifts = [(0, eased), (0.5, mixed(grasp, eased, 0.45)), (1.0, mixed(grasp, eased, 1.25))]
                hands.moves(
                    f"reach_led{kind}",
                    [*shifts, (1.5, mixed(grasp, eased, 0.7)), (2.1, eased)],
                    2.1,
                    0.11,
                    loop=True,
                )
                # They open off it, and curl again by themselves as the hand goes home.
                keys = [
                    (0, eased),
                    (0.1, mixed(eased, under, 0.9)),
                    (0.16, under),
                    (0.3, mixed(under, loose, 0.65)),
                ]
                hands.moves(f"reach_off{kind}", [*keys, (0.48, loose)], 0.48, 0.01)
            # Furniture's knobs and lids: the first finger and the thumb close over the last of the way, and the others
            # curl as she pulls.
            for kind, (grasp, _, _, pulls, under) in furniture.items():
                trail = mixed(rest, under, -0.3)
                hands.moves(f"reach_under_{kind}", [(0, rest), (0.07, trail), (0.28, under)], 0.28, 0.008)
                slack = mixed(grasp, pulls, 0.35)
                keys = [(0, under), (0.11, mixed(under, grasp, 0.8)), (0.16, grasp), (0.34, slack)]
                hands.moves(f"reach_knob_{kind}", keys, 0.34, 0.01)
                hands.moves(
                    f"reach_ease_{kind}",
                    [(0, slack), (0.3, mixed(grasp, pulls, 1.1)), (0.42, pulls)],
                    0.42,
                    0.025,
                )
                keys = [
                    (0, pulls),
                    (0.5, mixed(grasp, pulls, 0.7)),
                    (1.1, mixed(grasp, pulls, 1.15)),
                    (1.6, pulls),
                ]
                hands.moves(f"reach_led_{kind}", keys, 1.6, 0.1, loop=True)
                # They let go, and go on to spread in the drawer or to rest on the way home.
                away = mixed(under, loose, 0.35)
                hands.moves(
                    f"reach_off_{kind}", [(0, pulls), (0.11, under), (0.3, away), (0.55, loose)], 0.55, 0.01
                )
            # Flat on what is in a drawer, feeling about in it, and closed on what she finds.
            felt, found = mixed(lying, take, 0.2), mixed(lying, take, 0.6)
            keys = [
                (0, loose),
                (0.2, mixed(loose, lying, 0.9)),
                (0.36, lying),
                (0.5, felt),
                (0.62, mixed(lying, take, 0.08)),
            ]
            hands.moves("reach_feel", [*keys, (0.9, found)], 0.9, 0.03)
            hands.moves(
                "reach_home", [(0, found), (0.15, mixed(found, loose, 0.45)), (0.4, loose)], 0.4, 0.015
            )
            # Back from the door as they come to it, then flat, and pressed on it.
            back, pressed = mixed(rest, palm, 1.35), mixed(rest, palm, 0.78)
            keys = [(0, rest), (0.16, back), (0.27, palm), (0.5, pressed), (0.95, mixed(rest, palm, 1.05))]
            hands.moves("reach_palm", [*keys, (1.5, mixed(rest, palm, 0.86)), (2.1, palm)], 2.1, 0.02)
            hands.moves(
                "reach_rest", [(0, palm), (0.2, mixed(palm, loose, 0.55)), (0.45, loose)], 0.45, 0.015
            )
        # Only the arms without a weapon, which are the pistol's, push with both hands, and climb.
        if hands is pistol and "grip_rung_l" not in clips:
            if "reach_flat_r" not in clips:
                hands.lengthen(side="r")
                hands.mirror("reach_flat_r", palm)
            for name, shape in (("grip_open", opened), ("grip_rung", rung), ("grip_rail", rail)):
                hands.hold(f"{name}_l", shape)
                hands.mirror(f"{name}_r", shape)
        elif "reach_out" in clips:
            print(hands.path.name, "has them already: start from the file without them")
            continue
        hands.json["buffers"][0]["byteLength"] = len(hands.data)
        hands.bin.write_bytes(hands.data)
        spaced = "\n" in hands.path.read_text()[:3]
        hands.path.write_text(
            json.dumps(hands.json, **({"indent": 1} if spaced else {"separators": (",", ":")}))
        )


if __name__ == "__main__":
    main()
