#!/usr/bin/env python3
"""Gives her left fingers what they do when her hand goes to a thing (ADR-0239).

    python scripts/make_reach_clips.py

Adds the rest of her left upper arm, and five clips on the left fingers alone, to the pistol's and the rifle's hands: reach_out (they open on the way),
reach_pinch (a knob between the thumb and the first two), reach_let_go (they leave it and spread), reach_take (they
close on a thing) and reach_point (the first finger, for a button); and to the pistol's reach_flat_r, the right hand
flat on what both push. To those arms it also gives both hands' grips on a ladder (ADR-0240): grip_rung, grip_rail
and grip_open, each for _l and _r. Run it again after make_rifle_hands.py, which writes its file anew. Needs numpy and scipy.

A finger is posed by the angles its joints have in a hand, not by eye: how far it bends at the knuckle, counted from
straight, and at the next two joints. The thumb, which has no such simple hinge, and the pinch are found by least
squares: the pads of the thumb and of the first two fingers on a knob, from its two sides, nothing deeper in it than
flesh gives. Prints where in the hand's space each shape touches what it holds: those are HandReach.cpp's.
"""

import json
from pathlib import Path

import numpy as np
from scipy.optimize import least_squares
from scipy.spatial.transform import Rotation

SHARED = Path(__file__).resolve().parent.parent / "assets" / "Shared"
PISTOL = SHARED / "Weapons/pistol_9mm/pistol_9mm_hands.gltf"
RIFLE = SHARED / "Props/bolt_action_rifle_7_62/bolt_action_rifle_7_62_hands.gltf"
FINGERS = ("index", "middle", "ring", "pinky")
KNOB = 0.008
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

    def clip(self, name, start, end, seconds, lag=0.12):
        """From one shape to another, the first finger ahead of the last."""
        times = np.linspace(0, seconds, 9)
        clock = self.add(times, "SCALAR")
        samplers, channels = [], []
        for bone in self.bones[1:]:
            late = lag * ("index", "thumb", "middle", "ring", "pinky").index(bone.split("_")[0]) / 4
            way = np.clip((times / seconds - late) / (1 - lag), 0, 1)
            way = way * way * (3 - 2 * way)
            turns = np.outer(1 - way, start[bone]) + np.outer(way, end[bone])
            base = Rotation.from_matrix(self.local[bone][:3, :3])
            values = (base * Rotation.from_rotvec(turns)).as_quat()
            samplers.append({"input": clock, "output": self.add(values, "VEC4"), "interpolation": "LINEAR"})
            target = {"node": self.index[bone], "path": "rotation"}
            channels.append({"sampler": len(samplers) - 1, "target": target})
        self.json["animations"].append({"name": name, "samplers": samplers, "channels": channels})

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


def main():
    pistol = Hands(PISTOL)
    shapes = Shapes(pistol)
    print("rest")
    rest = shapes.with_thumb(
        [(18, 22, 0), (24, 27, 0), (30, 31, 0), (35, 33, 0)], shapes.place(-1.0, 1.0, 3.2)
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
    print("point")
    point = shapes.with_thumb(
        [(10, 14, 0), (66, 84, 0), (70, 88, 0), (72, 86, 0)], shapes.place(1.4, -1.0, 4.4)
    )
    tip = pistol.posed(point)[1][pistol.pads["index"]].mean(0)
    held = pistol.posed(take)[1]
    held = np.mean([held[pistol.pads[f]].mean(0) for f in ("thumb", "index", "middle")], axis=0)
    into = pistol.posed(spread)[1][pistol.pads["middle"]].mean(0)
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
        # Only the arms without a weapon, which are the pistol's, push with both hands, and climb.
        if hands is pistol and "grip_rung_l" not in clips:
            if "reach_flat_r" not in clips:
                hands.lengthen(side="r")
                hands.mirror("reach_flat_r", spread)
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
