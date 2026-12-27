#!/usr/bin/env python3
"""Puts on the manor's dead how a body goes down, lies, crawls and gets up, from generated movements (ADR-0229).

    python scripts/make_dead_downs.py MOVEMENTS [character ...]

MOVEMENTS is a folder with the .bvh files that CLIPS names, of the SprongMotion-100K dataset (CC BY 4.0, Seger
Endendijk: https://huggingface.co/datasets/SegerEnd/SprongMotion-100K, bvh/<category>.zip). They were not recorded: a
model that learnt from recorded people made them.

The game plays these clips on the spot, so what a body travels as it falls or rises is taken away while it is between
standing and lying. Whatever touches the floor is set on it, and a clip ends in the first pose of the one that follows.

Run it after make_dead_moves.py and before make_dead_look.py --third. It makes the clips of make_dead_clips.py again,
but for those it has made itself. Needs numpy.
"""

import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import make_dead_clips as clips
import make_dead_moves as moves
import numpy as np

MARK = clips.DOWNS
SETTLES = 0.5  # Seconds at a clip's end over which it goes to the first pose of the clip that follows.


class Down:
    """A clip: the movement, the seconds of it that are taken, how fast, and the clip that follows (none: it comes
    round)."""

    def __init__(self, movement, first, last, rate=1.0, follows=None):
        self.movement, self.first, self.last, self.rate, self.follows = movement, first, last, rate, follows


# In this order, as a clip ends in one made before it.
CLIPS = {
    "butler": {
        "crawl": Down("k124573_00", 0.0, 5.6),
        "crawl_wait": Down("k122235_00", 0.0, 2.2, 0.45),
        "fall_front": Down("k404517_00", 0.9, 2.6, follows="crawl_wait"),
        "get_up_front": Down("k111764_00", 1.6, 4.5, follows="wait"),
        "get_up": Down("k010339_00", 1.9, 5.0, follows="wait"),
    },
}

# The bones that follow a joint of the movement; for a limb's, the bone and the joint it points at.
FOLLOWS = {
    "pelvis": ("Hips", None),
    "spine_01": ("Spine1", None),
    "spine_02": ("Spine2", None),
    "spine_03": ("Chest", None),
    "neck_01": ("Neck1", None),
    "head": ("Head", None),
}
for side, name in (("l", "Left"), ("r", "Right")):
    FOLLOWS |= {
        f"clavicle_{side}": (f"{name}Shoulder", None),
        f"upperarm_{side}": (f"{name}Arm", (f"lowerarm_{side}", f"{name}ForeArm")),
        f"lowerarm_{side}": (f"{name}ForeArm", (f"hand_{side}", f"{name}Hand")),
        f"hand_{side}": (f"{name}Hand", (f"middle_01_{side}", f"{name}HandMiddle2")),
        f"thigh_{side}": (f"{name}Leg", (f"calf_{side}", f"{name}Shin")),
        f"calf_{side}": (f"{name}Shin", (f"foot_{side}", f"{name}Foot")),
        f"foot_{side}": (f"{name}Foot", None),
        f"ball_{side}": (f"{name}ToeBase", None),
    }
    for finger in ("Index", "Middle", "Ring", "Pinky", "Thumb"):
        first = 1 if finger == "Thumb" else 2  # The others' first is in the palm.
        for part in range(3):
            bone = f"{finger.lower()}_0{part + 1}_{side}"
            to = min(part, 1)  # The last of the body's points as the one before.
            FOLLOWS[bone] = (
                f"{name}Hand{finger}{first + part}",
                (
                    (f"{finger.lower()}_0{to + 1}_{side}", f"{finger.lower()}_0{to + 2}_{side}"),
                    f"{name}Hand{finger}{first + part + 1 if part < 2 else 'End'}",
                ),
            )

# Degrees by which one on its front holds up its neck and its head: it looks for her.
LOOKS_UP = {"spine_03": 5, "neck_01": 16, "head": 26}
# One that lies in wait is never quite still: about which axis, by how many degrees, how often in the clip, how late.
SEEKS = {
    "spine_02": [(0, 1.2, 2, 0.0)],
    "spine_03": [(0, 2.5, 2, 0.0), (1, 3, 1, 0.1)],
    "neck_01": [(0, 2, 2, 0.06), (1, 8, 1, 0.15), (2, 4, 1, 0.4)],
    "head": [(0, 5, 1, 0.3), (1, 15, 1, 0.2), (2, 8, 1, 0.45), (2, 2.5, 3, 0.1)],
}
ARMS = ("upperarm", "lowerarm", "hand", "index", "middle", "ring", "pinky", "thumb")


class Movement:
    """A .bvh of SprongMotion, turned to face -Z as the models do."""

    def __init__(self, path):
        lines = [line.split() for line in path.read_text(encoding="ascii").splitlines() if line.strip()]
        names, self.parents, offsets, channels, stack = [], [], [], [], []
        for at, word in enumerate(lines):
            if word[0] in ("ROOT", "JOINT", "End"):
                names.append(word[1] if word[0] != "End" else names[stack[-1]] + "Tip")
                self.parents.append(stack[-1] if stack else -1)
                channels.append([])
            elif word[0] == "OFFSET":
                offsets.append([float(x) for x in word[1:]])
            elif word[0] == "CHANNELS":
                channels[stack[-1]] = word[2:]
            elif word[0] == "{":
                stack.append(len(names) - 1)
            elif word[0] == "}":
                stack.pop()
            elif word[0] == "MOTION":
                break
        self.rate = round(1 / float(lines[at + 2][-1]))
        data = np.array(lines[at + 3 :], float)
        self.offsets, round_ = np.array(offsets) / 100, np.diag([-1.0, 1.0, -1.0])
        self.turn, column = np.zeros((len(data), len(names), 3, 3)), 0
        for j, parent in enumerate(self.parents):
            local = np.broadcast_to(np.eye(3), (len(data), 3, 3))
            for channel in channels[j]:
                if channel.endswith("rotation"):
                    local = local @ moves.about("XYZ".index(channel[0]), np.radians(data[:, column]))
                column += 1
            self.turn[:, j] = local if parent < 0 else self.turn[:, parent] @ local
        self.hips = data[:, :3] / 100 @ round_
        self.offsets, self.turn = self.offsets @ round_, round_ @ self.turn @ round_
        self.index = {name: i for i, name in enumerate(names)}

    def cut(self, first, last, rate):
        """The frames of a stretch, played so much faster."""
        frames = np.arange(first * self.rate, min(last * self.rate, len(self.hips) - 1) + 0.01, rate)
        low = np.minimum(frames.astype(int), len(self.hips) - 2)
        share = (frames - low)[:, None]
        self.hips = self.hips[low] * (1 - share) + self.hips[low + 1] * share
        off = moves.turned_by(np.swapaxes(self.turn[low], -1, -2) @ self.turn[low + 1])
        self.turn = self.turn[low] @ moves.turn_of(off * share[:, None])

    def loop(self, shortest, longest):
        """Cut to the stretch that ends most as it began: the crawl's one pull of each arm."""
        joints = [self.index[f"{side}{part}"] for side in ("Left", "Right") for part in ("Arm", "ForeArm", "Leg", "Shin")]
        ways = self.turn[:, joints, :, 1].reshape(len(self.turn), -1) * 0.25
        ways = np.concatenate([ways, self.turn[:, joints, :, 0].reshape(len(self.turn), -1) * 0.25], 1)
        ways = np.concatenate([ways, self.hips[:, 1:2] * 3], 1)
        moving = np.gradient(ways, axis=0) * 6
        ways = np.concatenate([ways, moving], 1)
        found = []
        for a in range(len(ways)):
            for b in range(a + int(shortest * self.rate), min(a + int(longest * self.rate) + 1, len(ways))):
                found.append((np.linalg.norm(ways[a] - ways[b]), a, b))
        apart, a, b = min(found)
        self.turn, self.hips = self.turn[a : b + 1], self.hips[a : b + 1]
        return apart, a / self.rate, b / self.rate


def facing(turn):
    """The yaw of the hips' turns, standing by where they face and lying by where the head is."""
    ahead, up = -turn[..., :, 2], turn[..., :, 1]
    lies = np.clip(np.abs(ahead[..., 1]) * 2 - 0.5, 0, 1)[..., None]
    on_back = np.where(ahead[..., 1:2] > 0, -1.0, 1.0)
    way = ahead * (1 - lies) + up * on_back * lies
    return np.arctan2(-way[..., 0], -way[..., 2])


def followed(body, movement):
    """The bones' turns in the world, and how many times the movement's size the body is."""
    index, rest, world = body.index, body.rest, {}
    for bone, (joint, limb) in FOLLOWS.items():
        j = movement.index[joint]
        stretched = np.eye(3)
        if limb:
            (first, last), to = limb if isinstance(limb[0], tuple) else ((bone, limb[0]), limb[1])
            stretched = moves.onto(
                rest[index[last]][:3, 3] - rest[index[first]][:3, 3], movement.offsets[movement.index[to]]
            )
        world[bone] = movement.turn[:, j] @ stretched @ rest[index[bone]][:3, :3]
    leg = body.place("thigh_l")[1] - body.place("foot_l")[1]
    his = -(movement.offsets[movement.index["LeftShin"]] + movement.offsets[movement.index["LeftFoot"]])[1]
    return world, leg / his


def places(body, world, hips):
    """Where the bones are and their turns in the world, by the turns of some of them."""
    count = len(hips)
    faces, placed = np.zeros((count, len(body.names), 3, 3)), np.zeros((count, len(body.names), 3))
    for node in body.order:
        name, parent = body.names[node], body.parent[node]
        above = faces[:, parent] if parent >= 0 else np.broadcast_to(np.eye(3), (count, 3, 3))
        if name in world:
            faces[:, node] = world[name]
        else:
            faces[:, node] = above @ clips.matrix_of(body.turned[node])
        if name == "pelvis":
            placed[:, node] = hips
        elif parent >= 0:
            placed[:, node] = placed[:, parent] + above @ body.at[node]
    return placed, faces


class Skin:
    """Some points of a body's skin and clothes, to know where they touch the floor: each side's hand and forearm, and
    all the rest."""

    def __init__(self, body):
        g, self.parts = body.gltf, []
        for node in g["nodes"]:
            if "mesh" not in node or "|" in g["meshes"][node["mesh"]].get("name", ""):
                continue
            skin = g["skins"][node["skin"]]
            joints = np.array(skin["joints"])
            binds = self.numbers(body, skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1)
            for primitive in g["meshes"][node["mesh"]]["primitives"]:
                read = primitive["attributes"]
                at, bones, weights = (
                    self.numbers(body, read[name])[::9].astype(float) for name in ("POSITION", "JOINTS_0", "WEIGHTS_0")
                )
                weights /= weights.sum(1, keepdims=True)
                bones = bones.astype(int)
                most = [body.names[joints[bones[i, w]]] for i, w in enumerate(weights.argmax(1))]
                where = np.array([self.side(name) for name in most])
                at = np.concatenate([at, np.ones((len(at), 1))], 1)
                # A point in the space of each of its bones, by its weight there.
                own = np.einsum("nkij,nj->nki", binds[bones], at)[..., :3]
                self.parts.append((joints[bones], weights, own, where))

    @staticmethod
    def side(name):
        if not name.startswith(ARMS) or name.startswith("upperarm"):
            return 0
        return 1 if name.endswith("_l") else 2

    @staticmethod
    def numbers(body, accessor):
        accessor = body.gltf["accessors"][accessor]
        view = body.gltf["bufferViews"][accessor["bufferView"]]
        kind = np.dtype({5121: "u1", 5123: "<u2", 5126: "<f4"}[accessor["componentType"]])
        wide = {"VEC3": 3, "VEC4": 4, "MAT4": 16}[accessor["type"]]
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        step = view.get("byteStride", kind.itemsize * wide)
        return np.ndarray((accessor["count"], wide), kind, body.data, start, (step, kind.itemsize))

    def lowest(self, placed, faces):
        """How high the lowest of each of the three is, at each key."""
        low = np.full((3, len(placed)), np.inf)
        for joints, weights, own, where in self.parts:
            for key in range(len(placed)):
                up = np.einsum("nkj,nkj->nk", faces[key][joints, 1], own) + placed[key][joints, 1]
                up = np.sum(up * weights, 1)
                for part in range(3):
                    if (here := up[where == part]).size:
                        low[part, key] = min(low[part, key], np.partition(here, 1)[1])
        return low


def all_under(faces, body):
    under = faces.copy()
    for node, parent in enumerate(body.parent):
        if parent >= 0:
            under[:, node] = np.swapaxes(faces[:, parent], -1, -2) @ faces[:, node]
    return under


def on_floor(body, skin, faces, hips, rate, down_too):
    """Raised, and lowered if so told, until the lowest of a body but for its arms is on the floor; then each hand that
    is under the floor is raised by its arm."""
    world = dict(zip(body.names, np.moveaxis(faces, 1, 0)))
    placed, _ = places(body, world, hips)
    lacks = -skin.lowest(placed, faces)[0]
    if not down_too:
        lacks = np.maximum(lacks, 0)
    near = int(0.05 * rate)
    most = np.array([lacks[max(i - near, 0) : i + near + 1].max() for i in range(len(lacks))])
    hips = hips + moves.even(most[:, None], near) * [0, 1, 0]
    for _ in range(2):
        placed, _ = places(body, world, hips)
        low = skin.lowest(placed, np.stack([world[name] for name in body.names], 1))
        for side, lacks in (("l", -low[1]), ("r", -low[2])):
            lacks = np.maximum(lacks, 0)
            raised = np.array([lacks[max(i - 1, 0) : i + 2].max() for i in range(len(lacks))])
            raised = np.maximum(moves.even(raised[:, None], 1)[:, 0], lacks)
            shoulder, elbow, wrist = (
                placed[:, body.index[f"{bone}_{side}"]] for bone in ("upperarm", "lowerarm", "hand")
            )
            upper, lower = moves.bent(shoulder, elbow, wrist, raised)
            world[f"upperarm_{side}"] = upper @ world[f"upperarm_{side}"]
            world[f"lowerarm_{side}"] = lower @ world[f"lowerarm_{side}"]
    return np.stack([world[name] for name in body.names], 1), hips


def standing(body, clip):
    """The first pose of a clip: each node's turn under its parent, and the hips' place."""
    at, turned = body.sample(clip, 0.0)
    pelvis = body.index["pelvis"]
    over = body.rest[body.parent[pelvis]]
    return turned, over[:3, :3] @ at[pelvis] + over[:3, 3]


def make_one(body, name, down, folder):
    movement = Movement(Path(folder) / f"{down.movement}.bvh")
    movement.cut(down.first, down.last, down.rate)
    told, rate, speed = "", movement.rate, 0.0
    if name == "crawl":
        apart, first, last = movement.loop(1.3, 3.2)
        told = f" (its {first:.1f} to {last:.1f} s, {apart:.2f} apart)"
    count = len(movement.hips)
    share = np.linspace(0, 1, count)
    yaw = np.unwrap(facing(movement.turn[:, 0]))
    hips = movement.hips.copy()
    if down.follows is None:
        go = (hips[-1] - hips[0]) * [1, 0, 1]
        if name == "crawl":
            speed = np.linalg.norm(go) * rate / (count - 1)
            yaw[:] = np.arctan2(-go[0], -go[2])
        else:
            yaw[:] = yaw.mean()
        hips -= hips.mean(0) * [1, 0, 1] + go * (share - 0.5)[:, None]
        turn = moves.about(1, -yaw)
        hips = np.einsum("nij,nj->ni", turn, hips)
        movement.turn = turn[:, None] @ movement.turn
        off = moves.turned_by(movement.turn[0] @ np.swapaxes(movement.turn[-1], -1, -2))
        movement.turn = moves.turn_of((share - 0.5)[:, None, None] * off) @ movement.turn
        hips += (share - 0.5)[:, None] * (hips[0] - hips[-1])
    else:
        # It lies, and stands, over the same place and facing the same way: it goes from one to the other as its hips
        # go down or up.
        high = np.clip((hips[:, 1] - 0.18) / 0.62, 0, 1)
        high = moves.even((high * high * (3 - 2 * high))[:, None], 2)[:, 0]
        if name == "fall_front":
            high = np.minimum.accumulate(high)
        else:
            high = np.maximum.accumulate(high)
        ends = (0, -1) if name == "fall_front" else (-1, 0)
        away = high * yaw[ends[0]] + (1 - high) * yaw[ends[1]]
        at = high[:, None] * hips[ends[0]] + (1 - high)[:, None] * hips[ends[1]]
        turn = moves.about(1, -away)
        hips = np.einsum("nij,nj->ni", turn, (hips - at) * [1, 0, 1]) + hips * [0, 1, 0]
        movement.turn = turn[:, None] @ movement.turn
        told = f" (it travels {np.linalg.norm((movement.hips[-1] - movement.hips[0])[[0, 2]]):.2f} m)"
    world, scale = followed(body, movement)
    prone = np.clip(-movement.turn[:, 0, 1, 2] * -2 - 0.6, 0, 1)  # Its back is up.
    prone = moves.even(prone[:, None], 3)[:, 0]
    for bone, degrees in LOOKS_UP.items():
        world[bone] = moves.about(0, np.radians(degrees) * prone) @ world[bone]
    if name == "crawl_wait":
        for bone, waves in SEEKS.items():
            for axis, degrees, times_round, late in waves:
                wave = np.sin(2 * np.pi * (share * times_round + late))
                world[bone] = moves.about(axis, np.radians(degrees) * wave) @ world[bone]
    skin, hips = Skin(body), hips * scale
    _, faces = places(body, world, hips)
    faces, hips = on_floor(body, skin, faces, hips, rate, True)
    if down.follows is None:
        hips += (share - 0.5)[:, None] * (hips[0] - hips[-1])
    else:
        turns = moves.quaternions(all_under(faces, body))
        into, place = standing(body, down.follows)
        left = (count - 1 - np.arange(count)) / rate
        joined = np.clip(1 - left / SETTLES, 0, 1)
        joined = joined * joined * (3 - 2 * joined)
        hips = hips * (1 - joined[:, None]) + place * joined[:, None]
        for i in np.flatnonzero(joined > 0):
            turns[i] = [clips.slerp(a, np.asarray(b, float), joined[i]) for a, b in zip(turns[i], into)]
        for node in body.order:
            own = np.stack([clips.matrix_of(q) for q in turns[:, node]])
            parent = body.parent[node]
            faces[:, node] = own if parent < 0 else faces[:, parent] @ own
        faces, hips = on_floor(body, skin, faces, hips, rate, False)
    turns = moves.quaternions(all_under(faces, body))
    for i in range(1, count):
        turns[i][np.sum(turns[i] * turns[i - 1], 1) < 0] *= -1
    times = np.arange(count) / rate
    moves.store(body, name, times, turns, hips, speed * scale, MARK)
    return f"{name} {times[-1]:.1f} s" + (f" at {speed * scale:.2f} m/s" if speed else "") + told


def make(who, folder):
    path = clips.CHARACTERS / who.removesuffix("_b") / f"{who}.gltf"
    text = path.read_text(encoding="utf-8")
    body = clips.Body(path)
    body.ending = text[len(text.rstrip()) :]
    body.forget()
    g = body.gltf
    g["animations"] = [clip for clip in g["animations"] if clip["name"] not in CLIPS[who]]
    moves.compact(body)
    told = [make_one(body, name, down, folder) for name, down in CLIPS[who].items()]
    g["animations"].sort(key=lambda one: one["name"])
    body.save()
    clips.make(who)
    return f"{who}: {', '.join(told)}"


def main():
    folder, *names = sys.argv[1:]
    with ProcessPoolExecutor(4) as pool:
        for told in pool.map(make, names or CLIPS, [folder] * len(names or CLIPS)):
            print(told)


if __name__ == "__main__":
    main()
