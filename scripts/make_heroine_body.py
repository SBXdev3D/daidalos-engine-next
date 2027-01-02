#!/usr/bin/env python3
"""Gives the manor's heroine the arms that the first person sees (ADR-0243), in her model.

    python scripts/make_heroine_body.py

Her bare arms are replaced by the gloved ones of assets/Shared/Weapons/pistol_9mm/pistol_9mm_hands.gltf, moved from the
pose those rest in to hers: both have the same bones. And her clothes are cut in two, a shirt and trousers, so that a
game shows the one without the other. What her own eyes would see into is closed: the lower half of her shirt is a part
of its own too, with a rounded top, for a ladder, where her chest would be in the way; and the arms of the pistol's model
end in short sleeves. It starts each time from her as she was at SOURCE, taken from Git, so that it can
be run again; her face, hair, textures and clips stay as they are. Needs numpy and scipy.
"""

import json
import subprocess
from pathlib import Path

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

ROOT = Path(__file__).resolve().parent.parent
SOURCE = "9413414"  # Version 0.38.0.
HER = "assets/Manor/Characters/investigator/investigator.gltf"
ARMS = "assets/Shared/Weapons/pistol_9mm/pistol_9mm_hands.gltf"
TEXTURES = "../../../Shared/Weapons/pistol_9mm/"  # From her model.
# Metres down her upper arms from the shoulder: where the arms start, and where they are as thick as they were.
SLEEVE_STARTS, SLEEVE_ENDS, SLEEVE_FADES, SLEEVE_THINS = 0.07, 0.22, 0.08, 0.16
# How high the lower half of her shirt goes as she rests, and its top: how wide, and how far over that.
WAIST_ENDS, WAIST_TOP = 1.04, ((1.0, 0.0), (0.93, 0.03), (0.75, 0.055), (0.45, 0.07), (0.2, 0.075))
# The sleeves on the arms of the first person: for each ring how far down from where the arm ends, its share of the arm's
# width, and how loose it is; the last ones close it.
SLEEVE_RINGS = (
    (0.085, 1.0, 0.001),
    (0.085, 1.0, 0.009),
    (0.04, 1.0, 0.011),
    (0.0, 1.0, 0.011),
    (-0.02, 0.9, 0.01),
    (-0.035, 0.65, 0.01),
    (-0.042, 0.3, 0.01),
)
SHIRT = (0.02, 0.02, 0.021, 1.0)
KINDS = {5120: "i1", 5121: "u1", 5122: "i2", 5123: "u2", 5125: "u4", 5126: "f4"}
WIDTHS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
NAMES = {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4"}


def original(path):
    # The path is always behind the commit and a colon, so it is never an option of git's; and no shell reads it.
    shown = f"{SOURCE}:{path}"
    return subprocess.run(["git", "show", shown], cwd=ROOT, check=True, capture_output=True).stdout


class Model:
    """A glTF file and its buffer, to read and to add to."""

    def __init__(self, path):
        text = original(path).decode()
        self.ending = text[len(text.rstrip()) :]
        self.g, self.data = json.loads(text), original(path.replace(".gltf", ".bin"))

    def read(self, index):
        accessor = self.g["accessors"][index]
        view = self.g["bufferViews"][accessor["bufferView"]]
        kind, width = np.dtype(KINDS[accessor["componentType"]]), WIDTHS[accessor["type"]]
        start, row = view.get("byteOffset", 0) + accessor.get("byteOffset", 0), width * kind.itemsize
        rows = np.ndarray(
            (accessor["count"], width), kind, self.data, start, (view.get("byteStride", row), kind.itemsize)
        )
        return np.array(rows)

    def add(self, values, target, normalized=False):
        """A new accessor, with a part of the buffer of its own."""
        values = np.ascontiguousarray(values)
        self.data += bytes(-len(self.data) % 4)
        self.g["bufferViews"].append(
            {"buffer": 0, "byteOffset": len(self.data), "byteLength": values.nbytes, "target": target}
        )
        self.data += values.tobytes()
        code = next(code for code, kind in KINDS.items() if np.dtype(kind) == values.dtype)
        accessor = {
            "bufferView": len(self.g["bufferViews"]) - 1,
            "componentType": code,
            "count": len(values),
            "type": NAMES[values.shape[1]],
        }
        if normalized:
            accessor["normalized"] = True
        if target == 34962:
            accessor |= {"min": values.min(0).tolist(), "max": values.max(0).tolist()}
        self.g["accessors"].append(accessor)
        return len(self.g["accessors"]) - 1

    def node(self, name):
        return next(i for i, node in enumerate(self.g["nodes"]) if node.get("name") == name)

    def mesh(self, name):
        """A node's primitives, each as its vertices' attributes, its triangles and its material."""
        for primitive in self.g["meshes"][self.g["nodes"][self.node(name)]["mesh"]]["primitives"]:
            attributes = {}
            for kind, index in primitive["attributes"].items():
                attributes[kind] = (self.read(index), self.g["accessors"][index].get("normalized", False))
            yield attributes, self.read(primitive["indices"]).reshape(-1, 3).astype(np.int64), primitive[
                "material"
            ]

    def primitive(self, attributes, triangles, material):
        """A new primitive of these triangles and the vertices that they use."""
        used, triangles = np.unique(triangles, return_inverse=True)
        return {
            "attributes": {
                kind: self.add(values[used], 34962, normal) for kind, (values, normal) in attributes.items()
            },
            "indices": self.add(triangles.reshape(-1, 1).astype("u4"), 34963),
            "material": material,
        }

    def bones(self):
        """Each bone by its name: its number in the skin, and where it is as the model rests."""
        skin = self.g["skins"][0]
        rests = np.linalg.inv(self.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1))
        return {
            self.g["nodes"][j]["name"]: (i, rest) for i, (j, rest) in enumerate(zip(skin["joints"], rests))
        }

    def write(self, path):
        """Without what nothing uses any more."""
        accessors = []
        for mesh in self.g["meshes"]:
            for primitive in mesh["primitives"]:
                accessors += [*primitive["attributes"].values(), primitive["indices"]]
        for clip in self.g["animations"]:
            accessors += [sampler[end] for sampler in clip["samplers"] for end in ("input", "output")]
        accessors += [skin["inverseBindMatrices"] for skin in self.g["skins"]]
        kept = sorted(set(accessors))
        views = sorted({self.g["accessors"][i]["bufferView"] for i in kept})
        data = b""
        for i in views:
            view = self.g["bufferViews"][i]
            start = view.get("byteOffset", 0)
            data += bytes(-len(data) % 4)
            view["byteOffset"] = len(data)
            data += self.data[start : start + view["byteLength"]]
        new = {old: number for number, old in enumerate(kept)}
        view_of = {old: number for number, old in enumerate(views)}
        for mesh in self.g["meshes"]:
            for primitive in mesh["primitives"]:
                primitive["attributes"] = {kind: new[i] for kind, i in primitive["attributes"].items()}
                primitive["indices"] = new[primitive["indices"]]
        for clip in self.g["animations"]:
            for sampler in clip["samplers"]:
                sampler["input"], sampler["output"] = new[sampler["input"]], new[sampler["output"]]
        for skin in self.g["skins"]:
            skin["inverseBindMatrices"] = new[skin["inverseBindMatrices"]]
        self.g["accessors"] = [self.g["accessors"][i] for i in kept]
        for accessor in self.g["accessors"]:
            accessor["bufferView"] = view_of[accessor["bufferView"]]
        self.g["bufferViews"] = [self.g["bufferViews"][i] for i in views]
        self.g["buffers"][0]["byteLength"] = len(data)
        (ROOT / path).write_text(
            json.dumps(self.g, indent=1, ensure_ascii=False) + self.ending, encoding="utf-8"
        )
        (ROOT / path.replace(".gltf", ".bin")).write_bytes(data)


def pieces(positions, triangles):
    """For each triangle, where the middle of the piece of mesh that it is part of is."""
    _, same = np.unique(positions.round(5), axis=0, return_inverse=True)
    same = same.ravel()
    edges = np.concatenate([same[triangles[:, [0, 1]]], same[triangles[:, [1, 2]]]])
    count = same.max() + 1
    _, piece = connected_components(
        coo_matrix((np.ones(len(edges)), edges.T), (count, count)), directed=False
    )
    piece = piece[same]
    middles = np.array(
        [(positions[piece == i].min(0) + positions[piece == i].max(0)) / 2 for i in range(piece.max() + 1)]
    )
    return middles[piece[triangles[:, 0]]]


def moved(attributes, theirs, hers):
    """Vertices of the arms in the pose that she rests in, on her bones."""
    names = list(theirs)
    number = np.array([hers[name][0] for name in names])
    carry = np.array([hers[name][1] @ np.linalg.inv(theirs[name][1]) for name in names])
    joints, weights = attributes["JOINTS_0"][0].astype(int), attributes["WEIGHTS_0"][0].astype(float)
    if attributes["WEIGHTS_0"][1]:
        weights /= np.iinfo(attributes["WEIGHTS_0"][0].dtype).max
    weights /= weights.sum(1, keepdims=True)
    blend = np.einsum("vk,vkij->vij", weights, carry[joints])
    at = attributes["POSITION"][0].astype(float)
    out = np.einsum("vij,vj->vi", blend[:, :3, :3], attributes["NORMAL"][0].astype(float))
    return attributes | {
        "POSITION": ((np.einsum("vij,vj->vi", blend[:, :3, :3], at) + blend[:, :3, 3]).astype("f4"), False),
        "NORMAL": ((out / np.linalg.norm(out, axis=1, keepdims=True)).astype("f4"), False),
        "JOINTS_0": (number[joints].astype("u1"), False),
    }


def sleeved(attributes, triangles, hers):
    """The arms as they go into her short sleeves: thinner in them, and without what would come out at the shoulder."""
    at = attributes["POSITION"][0].astype(float)
    down = np.zeros(len(at))
    for side in ("l", "r"):
        shoulder, elbow = (hers[f"{bone}_{side}"][1][:3, 3] for bone in ("upperarm", "lowerarm"))
        along = (elbow - shoulder) / np.linalg.norm(elbow - shoulder)
        mine = at[:, 0] * shoulder[0] > 0
        down[mine] = (at[mine] - shoulder) @ along
        middle = shoulder + np.outer(down, along)
        thin = 1 - SLEEVE_THINS * np.clip((SLEEVE_ENDS - down) / SLEEVE_FADES, 0, 1)
        at[mine] = (middle + (at - middle) * thin[:, None])[mine]
    kept = triangles[(down[triangles] > SLEEVE_STARTS).all(1)]
    return attributes | {"POSITION": (at.astype("f4"), False)}, kept


def faced(at, triangles, middle):
    """The normals of a rounded surface, and its triangles turned to face away from its middle."""
    across = np.cross(at[triangles[:, 1]] - at[triangles[:, 0]], at[triangles[:, 2]] - at[triangles[:, 0]])
    inwards = np.einsum("ti,ti->t", across, at[triangles].mean(1) - middle) < 0
    triangles[inwards] = triangles[inwards][:, ::-1]
    across[inwards] *= -1
    normals = np.zeros_like(at)
    for corner in range(3):
        np.add.at(normals, triangles[:, corner], across)
    return (normals / np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)).astype(
        "f4"
    ), triangles


def rings(count, around):
    """The triangles of so many rings of vertices, one after another, and of a last vertex that closes them."""
    here = np.arange(around)
    after = (here + 1) % around
    out = []
    for ring in range(count - 1):
        low, high = ring * around, (ring + 1) * around
        out += [
            np.stack([low + here, low + after, high + after], 1),
            np.stack([low + here, high + after, high + here], 1),
        ]
    last = (count - 1) * around
    out.append(np.stack([last + here, last + after, np.full(around, count * around)], 1))
    return np.concatenate(out)


def nearest(attributes, at):
    """Vertices there, which follow the bones as the nearest ones of these do and have their place on the texture."""
    near = cKDTree(attributes["POSITION"][0]).query(at)[1]
    return {kind: (values[near], normal) for kind, (values, normal) in attributes.items()}


def reach(offsets, angles, around):
    """How far out points at these angles go, at each of so many directions around."""
    size = np.linalg.norm(offsets, axis=1)
    order = np.argsort(angles)
    wanted = np.linspace(-np.pi, np.pi, around, endpoint=False)
    return wanted, np.interp(wanted, angles[order], size[order], period=2 * np.pi)


def waist(cloth, triangles):
    """Her shirt up to WAIST_ENDS, and a rounded top over it."""
    # A little inside her shirt: where both are shown, only that is seen.
    at = cloth["POSITION"][0] - (cloth["NORMAL"][0] * 0.004)
    kept = triangles[(at[triangles][:, :, 1] < WAIST_ENDS).any(1)]
    at[:, 1] = np.minimum(at[:, 1], WAIST_ENDS)
    edge = np.unique(kept[at[kept][:, :, 1] >= WAIST_ENDS - 1e-6])
    edge = edge[np.abs(at[edge, 0]) < 0.25]
    middle = np.array([at[edge, 0].mean(), WAIST_ENDS, (at[edge, 2].min() + at[edge, 2].max()) / 2])
    offsets = (at[edge] - middle)[:, [0, 2]]
    angles, far = reach(offsets, np.arctan2(offsets[:, 1], offsets[:, 0]), 40)
    out = np.stack([np.cos(angles) * far, np.zeros(40), np.sin(angles) * far], 1)
    top = [middle + (out * share) + [0, rise, 0] for share, rise in WAIST_TOP]
    top = np.concatenate([*top, [middle + [0, WAIST_TOP[-1][1] + 0.004, 0]]]).astype("f4")
    normals, over = faced(top, rings(len(WAIST_TOP), 40), middle - [0, 0.1, 0])
    added = nearest(cloth, top) | {"POSITION": (top, False), "NORMAL": (normals, False)}
    # All of the one place of the cloth: between two, the texture has other things.
    added["TEXCOORD_0"][0][:] = cloth["TEXCOORD_0"][0][edge[0]]
    whole = {
        kind: (np.concatenate([at if kind == "POSITION" else values, added[kind][0]]), normal)
        for kind, (values, normal) in cloth.items()
    }
    return whole, np.concatenate([kept, over + len(at)])


def sleeve(skin, bones, side):
    """A short sleeve over the end of an arm, closed at the shoulder."""
    shoulder, elbow = (bones[f"{bone}_{side}"][1][:3, 3] for bone in ("upperarm", "lowerarm"))
    along = (elbow - shoulder) / np.linalg.norm(elbow - shoulder)
    at = skin["POSITION"][0].astype(float)
    down = (at - shoulder) @ along
    out = at - shoulder - np.outer(down, along)
    # The end that lengthens an arm is a tube with few vertices between its two ends.
    near = np.flatnonzero(
        (np.linalg.norm(out, axis=1) < 0.12) & (down < 0.5 * np.linalg.norm(elbow - shoulder))
    )
    ends = down[near].min()
    across = np.cross(along, [0, 0, 1] if abs(along[2]) < 0.9 else [1, 0, 0])
    across /= np.linalg.norm(across)
    other = np.cross(along, across)
    made = []
    for place, share, loose in SLEEVE_RINGS:
        by = near[np.argsort(np.abs(down[near] - ends - place), kind="stable")[:40]]
        angles, far = reach(out[by], np.arctan2(out[by] @ other, out[by] @ across), 28)
        far = (far + loose) * share
        made.append(
            shoulder
            + along * (ends + place)
            + np.outer(np.cos(angles) * far, across)
            + np.outer(np.sin(angles) * far, other)
        )
    made.append([shoulder + along * (ends + SLEEVE_RINGS[-1][0] - 0.004)])
    made = np.concatenate(made).astype("f4")
    normals, triangles = faced(made, rings(len(SLEEVE_RINGS), 28), shoulder + along * (ends + 0.03))
    return nearest(skin, made) | {"POSITION": (made, False), "NORMAL": (normals, False)}, triangles


def give_sleeves():
    """Short sleeves for the arms of the pistol's model, whose ends she sees as she looks down."""
    arms = Model(ARMS)
    arms.g["materials"].append(
        {
            "name": "sleeves",
            "pbrMetallicRoughness": {"baseColorFactor": SHIRT, "metallicFactor": 0.0, "roughnessFactor": 0.9},
        }
    )
    # The arms, and the ends that lengthen them, all in one.
    pieces_of = [attributes for attributes, _, _ in arms.mesh("arms_skin")]
    skin = {
        kind: (np.concatenate([piece[kind][0] for piece in pieces_of]), normal)
        for kind, (_, normal) in pieces_of[0].items()
    }
    made = [
        arms.primitive(*sleeve(skin, arms.bones(), side), len(arms.g["materials"]) - 1) for side in ("l", "r")
    ]
    part(arms, "arms_skin", "arms_sleeves", made)
    arms.write(ARMS)


def material_of(her, arms, index):
    """A material of the arms, in her model, with its textures where they are."""
    material = json.loads(json.dumps(arms.g["materials"][index]))
    slots = [material, material.get("pbrMetallicRoughness", {})]
    for slot in [
        value for holder in slots for value in holder.values() if isinstance(value, dict) and "index" in value
    ]:
        texture = json.loads(json.dumps(arms.g["textures"][slot["index"]]))
        source = texture["extensions"]["KHR_texture_basisu"]
        image = arms.g["images"][source["source"]]
        her.g["images"].append(image | {"uri": TEXTURES + image["uri"]})
        source["source"] = len(her.g["images"]) - 1
        her.g["samplers"].append(arms.g["samplers"][texture["sampler"]])
        texture["sampler"] = len(her.g["samplers"]) - 1
        her.g["textures"].append(texture)
        slot["index"] = len(her.g["textures"]) - 1
    her.g["materials"].append(material)
    return len(her.g["materials"]) - 1


def part(her, beside, name, primitives):
    """A part of her of its own, beside another."""
    her.g["meshes"].append({"name": name, "primitives": primitives})
    sibling = her.node(beside)
    her.g["nodes"].append(her.g["nodes"][sibling] | {"name": name, "mesh": len(her.g["meshes"]) - 1})
    for holder in [*her.g["nodes"], *her.g["scenes"]]:
        children = holder.get("children", holder.get("nodes", []))
        if sibling in children:
            children.append(len(her.g["nodes"]) - 1)


def main():
    her, arms = Model(HER), Model(ARMS)
    # Her own arms go: of her skin, only what is by the middle stays.
    skin, triangles, material = next(her.mesh("Investigator.body"))
    face = np.abs(pieces(skin["POSITION"][0], triangles)[:, 0]) < 0.05
    mesh = her.g["nodes"][her.node("Investigator.body")]["mesh"]
    her.g["meshes"][mesh]["primitives"] = [her.primitive(skin, triangles[face], material)]
    # Shirt and trousers.
    suit = "Investigator.female_casualsuit01"
    cloth, triangles, material = next(her.mesh(suit))
    top = pieces(cloth["POSITION"][0], triangles)[:, 1] > 1.0
    her.g["meshes"][her.g["nodes"][her.node(suit)]["mesh"]]["primitives"] = [
        her.primitive(cloth, triangles[~top], material)
    ]
    part(her, suit, "Investigator.shirt", [her.primitive(cloth, triangles[top], material)])
    part(her, suit, "Investigator.waist", [her.primitive(*waist(cloth, triangles[top]), material)])
    her.g["nodes"][her.node(suit)]["name"] = "Investigator.trousers"
    # The arms that the first person sees.
    hers, theirs, materials, primitives = her.bones(), arms.bones(), {}, []
    for name in ("arms_gloves", "arms_skin"):
        for attributes, triangles, index in arms.mesh(name):
            if index not in materials:
                materials[index] = material_of(her, arms, index)
            inside, triangles = sleeved(moved(attributes, theirs, hers), triangles, hers)
            if len(triangles):
                primitives.append(her.primitive(inside, triangles, materials[index]))
    part(her, "Investigator.body", "Investigator.arms", primitives)
    her.write(HER)
    give_sleeves()


if __name__ == "__main__":
    main()
