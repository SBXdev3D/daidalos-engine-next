#!/usr/bin/env python3
"""Makes the manor's furniture open (ADR-0239): its doors, its drawers and its lids.

    python scripts/open_furniture.py

Four of the cabinets came with their doors and drawers as nodes of their own; the desk, the dressing table and the
trunks are one mesh each, and are cut here: a drawer's front leaves with a box made behind it, and a trunk's lid leaves
a trunk with an inside. Each part gets a clip, "open_1", "open_2", and an empty node on its handle, "handle_1",
"handle_2", which is all the game asks of a model (game::Searchable). A handle that is a knob gets a second, "rim_1", on
the front it stands on, under its rim: how big it is, and how far it stands out, tell how a hand takes it. A model that
has such clips is left as it is, so to cut one again, start from the file as it was. Needs numpy.
"""

import json
from pathlib import Path

import numpy as np

PROPS = Path(__file__).resolve().parent.parent / "assets" / "Manor" / "Props"
TYPES = {5120: "i1", 5121: "u1", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
WIDTHS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
# Where the iron of the gothic cabinet's upper and lower left keyholes lies in its texture; and the hole that the painted
# cabinet's left door has where its knob was.
GOTHIC_IRON = ((0.6951000094413757, 0.824400007724762), (0.6790000200271606, 0.7990000247955322))
PAINTED_HOLE = (0.5373, -0.0151)
LINING = {
    "name": "furniture_inside",
    "pbrMetallicRoughness": {
        "baseColorFactor": [0.09, 0.065, 0.045, 1.0],
        "metallicFactor": 0.0,
        "roughnessFactor": 0.9,
    },
}


class Model:
    """A glTF with one buffer, added to at its end."""

    def __init__(self, path):
        self.path = path
        self.text = path.read_text()
        self.json = json.loads(self.text)
        self.bin = path.parent / Path(self.json["buffers"][0]["uri"]).name
        self.data = bytearray(self.bin.read_bytes())

    def read(self, index):
        accessor = self.json["accessors"][index]
        view = self.json["bufferViews"][accessor["bufferView"]]
        kind = np.dtype(TYPES[accessor["componentType"]])
        width = WIDTHS[accessor["type"]]
        start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
        strides = (view.get("byteStride", kind.itemsize * width), kind.itemsize)
        return np.ndarray((accessor["count"], width), kind, bytes(self.data), start, strides).copy()

    def add(self, values, kind, target=None, bounds=False):
        values = np.asarray(values, {5123: "<u2", 5125: "<u4", 5126: "<f4"}[kind])
        while len(self.data) % 4:
            self.data.append(0)
        view = {"buffer": 0, "byteOffset": len(self.data), "byteLength": values.nbytes}
        if target:
            view["target"] = target
        self.data += values.tobytes()
        self.json["bufferViews"].append(view)
        width = 1 if values.ndim == 1 else values.shape[1]
        accessor = {
            "bufferView": len(self.json["bufferViews"]) - 1,
            "componentType": kind,
            "count": len(values),
            "type": {1: "SCALAR", 2: "VEC2", 3: "VEC3", 4: "VEC4"}[width],
        }
        if bounds:
            flat = values.reshape(len(values), -1)
            accessor["min"], accessor["max"] = flat.min(0).tolist(), flat.max(0).tolist()
        self.json["accessors"].append(accessor)
        return len(self.json["accessors"]) - 1

    def node(self, node, parent=None):
        nodes = self.json["nodes"]
        nodes.append(node)
        index = len(nodes) - 1
        if parent is None:
            self.json["scenes"][0]["nodes"].append(index)
        else:
            nodes[parent].setdefault("children", []).append(index)
        return index

    def primitive(self, corners, normals, uvs, faces, material):
        attributes = {
            "POSITION": self.add(corners, 5126, 34962, True),
            "NORMAL": self.add(normals, 5126, 34962),
            "TEXCOORD_0": self.add(uvs, 5126, 34962),
        }
        return {"attributes": attributes, "indices": self.add(faces, 5123, 34963), "material": material}

    def opens(self, node, handle, inside, turn=None, slide=0.0, seconds=0.45):
        """A clip that turns a node about an axis by degrees, or slides it out towards +Z; its handle's place
        in it, and in the furniture the place where a hand goes in."""
        number = len(self.json.setdefault("animations", [])) + 1
        self.node({"name": f"handle_{number}", "translation": [round(float(v), 4) for v in handle]}, node)
        self.node({"name": f"inside_{number}", "translation": [round(float(v), 4) for v in inside]})
        times = np.linspace(0, seconds, 10)
        # It gives, goes, and comes to rest.
        way = times / seconds
        way = way * way * (3 - 2 * way)
        rest = self.json["nodes"][node]
        if turn:
            axis, degrees = turn
            half = np.radians(degrees) * way / 2
            turns = np.zeros((len(way), 4))
            turns[:, axis], turns[:, 3] = np.sin(half), np.cos(half)
            values = np.array([times_quaternion(t, rest.get("rotation", [0, 0, 0, 1])) for t in turns])
            path = "rotation"
        else:
            values = np.array(rest.get("translation", [0, 0, 0])) + np.outer(way, [0, 0, slide])
            rest.setdefault("translation", [0, 0, 0])
            path = "translation"
        sampler = {"input": self.add(times, 5126, None, True), "output": self.add(values, 5126)}
        self.json["animations"].append(
            {
                "name": f"open_{number}",
                "samplers": [{**sampler, "interpolation": "LINEAR"}],
                "channels": [{"sampler": 0, "target": {"node": node, "path": path}}],
            }
        )

    def save(self):
        self.json["buffers"][0]["byteLength"] = len(self.data)
        self.bin.write_bytes(self.data)
        self.path.write_text(json.dumps(self.json, indent=1) + "\n")


def times_quaternion(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return [
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    ]


def lumps(corners, faces):
    """The faces of a mesh by the lump they are in, as numbers: those that share a corner's place are in one."""
    _, same = np.unique(np.round(corners, 4), axis=0, return_inverse=True)
    faces = same.reshape(-1)[faces]
    lump = np.arange(faces.max() + 1)
    while True:
        least = lump[faces].min(1)
        before = lump.copy()
        for side in range(3):
            np.minimum.at(lump, faces[:, side], least)
        lump = lump[lump]
        if np.array_equal(before, lump):
            return lump[faces[:, 0]]


def slab(low, high, inward=False):
    """A box's corners, normals, uvs and faces; inward, one seen from inside."""
    low, high = np.asarray(low, float), np.asarray(high, float)
    corners, normals, uvs, faces = [], [], [], []
    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        for side in (0, 1):
            normal = np.zeros(3)
            normal[axis] = 1 if side else -1
            start = len(corners)
            for a, b in ((0, 0), (1, 0), (1, 1), (0, 1)):
                corner = np.zeros(3)
                corner[axis] = (low, high)[side][axis]
                corner[u], corner[v] = (low, high)[a][u], (low, high)[b][v]
                corners.append(corner)
                normals.append(-normal if inward else normal)
                uvs.append((corner[u] * 1.5, corner[v] * 1.5))
            quad = [start, start + 1, start + 2, start, start + 2, start + 3]
            faces += quad if bool(side) != inward else quad[::-1]
    return np.array(corners), np.array(normals), np.array(uvs), np.array(faces)


def joined(shapes):
    corners, normals, uvs, faces, count = [], [], [], [], 0
    for c, n, t, f in shapes:
        corners.append(c)
        normals.append(n)
        uvs.append(t)
        faces.append(f + count)
        count += len(c)
    return tuple(np.concatenate(part) for part in (corners, normals, uvs, faces))


def without(shape, normal):
    """A shape without its sides that face a way."""
    corners, normals, uvs, faces = shape
    faces = faces.reshape(-1, 3)
    return corners, normals, uvs, faces[normals[faces[:, 0]] @ np.asarray(normal, float) < 0.5].ravel()


def desk_drawers(model):
    """Every front on a face towards +Z with its knob, and a drawer behind it."""
    mesh = model.json["meshes"][0]
    parts = []  # Of each primitive: its corners, its faces, and the lump of each face with its box.
    for primitive in mesh["primitives"]:
        corners = model.read(primitive["attributes"]["POSITION"])
        faces = model.read(primitive["indices"])[:, 0].astype(int).reshape(-1, 3)
        lump = lumps(corners, faces)
        boxes = {}
        for which in np.unique(lump):
            inside = corners[faces[lump == which].ravel()]
            boxes[which] = (inside.min(0), inside.max(0))
        parts.append((primitive, faces, lump, boxes))
    front = max(high[2] for _, _, _, boxes in parts[:1] for _, high in boxes.values())
    fronts = [
        box
        for box in parts[0][3].values()
        if box[1][2] - box[0][2] < 0.02 and box[1][0] - box[0][0] > 0.2 and box[1][2] > front - 0.08
    ]
    knobs = [box for box in parts[[m["name"] for m in model.json["materials"]].index("brass")][3].values()]
    drawers = []
    for low, high in sorted(fronts, key=lambda box: (-box[0][1], box[0][0])):
        own = [
            k
            for k in knobs
            if np.all((k[0] + k[1])[:2] / 2 > low[:2]) and np.all((k[0] + k[1])[:2] / 2 < high[:2])
        ]
        if own:
            drawers.append((low, high, own[0]))
    taken = [np.zeros(len(faces), bool) for _, faces, _, _ in parts]
    for low, high, knob in drawers:
        primitives = []
        for number, (primitive, faces, lump, boxes) in enumerate(parts):
            mine = [
                which
                for which, (a, b) in boxes.items()
                if (np.allclose(a, low) and np.allclose(b, high))
                or (np.allclose(a, knob[0]) and np.allclose(b, knob[1]))
            ]
            pick = np.isin(lump, mine)
            if pick.any():
                taken[number] |= pick
                primitives.append({**primitive, "indices": model.add(faces[pick].ravel(), 5123, 34963)})
        # The drawer: a floor, two sides and a back, open above and shut by its front.
        x0, x1, y0, y1 = low[0] + 0.015, high[0] - 0.015, low[1] + 0.012, low[1] + (high[1] - low[1]) * 0.78
        z0, z1, wall = low[2] - 0.29, low[2] + 0.002, 0.01
        walls = [
            slab((x0, y0, z0), (x1, y0 + 0.008, z1)),
            slab((x0, y0, z0), (x0 + wall, y1, z1)),
            slab((x1 - wall, y0, z0), (x1, y1, z1)),
            slab((x0, y0, z0), (x1, y1, z0 + wall)),
        ]
        primitives.append(model.primitive(*joined(walls), len(model.json["materials"])))
        model.json["meshes"].append({"name": "drawer", "primitives": primitives})
        node = model.node({"name": "drawer", "mesh": len(model.json["meshes"]) - 1})
        middle = (low + high) / 2
        model.opens(
            node,
            (*((knob[0] + knob[1]) / 2)[:2], knob[1][2] - 0.011),
            (middle[0], high[1] - 0.02, middle[2] + 0.1),
            slide=0.23,
        )
    for number, (primitive, faces, _, _) in enumerate(parts):
        if taken[number].all():
            # All its knobs left with their drawers.
            mesh["primitives"].remove(primitive)
        elif taken[number].any():
            primitive["indices"] = model.add(faces[~taken[number]].ravel(), 5123, 34963)
    model.json["materials"].append(LINING)


def trunk_lid(model, seam):
    """What is above the seam turns about its back edge, and both halves are given an inside."""
    mesh = model.json["meshes"][0]
    lid, body = [], []
    everything = model.read(mesh["primitives"][0]["attributes"]["POSITION"])
    for primitive in mesh["primitives"]:
        corners = model.read(primitive["attributes"]["POSITION"])
        faces = model.read(primitive["indices"])[:, 0].astype(int).reshape(-1, 3)
        points = corners[faces]
        above = points[:, :, 1].mean(1) > seam + 1e-4
        across = np.cross(points[:, 1] - points[:, 0], points[:, 2] - points[:, 0])
        flat = np.abs(across[:, 1]) > 0.99 * np.maximum(np.linalg.norm(across, axis=1), 1e-12)
        at_seam = flat & (np.abs(points[:, :, 1] - seam).max(1) < 0.004)
        if primitive is mesh["primitives"][0]:
            keep = ~at_seam
        else:
            # The straps and bands are whole boxes about the trunk: what of them crosses its inside goes.
            size, middle = np.ptp(points, axis=1), points.mean(1)
            through = size[:, 2] > 0.8 * (points[:, :, 2].max() - points[:, :, 2].min())
            upright = (size[:, 0] < 1e-4) & (np.abs(middle[:, 0]) < everything[:, 0].max() - 0.03)
            level = (size[:, 1] < 1e-4) & (middle[:, 1] > 0.02) & (middle[:, 1] < seam + 0.006)
            keep = ~(through & (upright | level))
        for pick, into in ((above & keep, lid), (~above & keep, body)):
            if pick.any():
                into.append({**primitive, "indices": model.add(faces[pick].ravel(), 5123, 34963)})
    low, high = everything.min(0), everything.max(0)
    lining, rim = len(model.json["materials"]), 0.02
    model.json["materials"].append(LINING)
    a, b = low + rim, high - rim

    def inside(y0, y1, opening):
        """The hollow of a half, and the edge between it and the outside."""
        hollow = without(slab((a[0], y0, a[2]), (b[0], y1, b[2]), True), (0, -opening, 0))
        y = seam
        edges = []
        for x0, x1, z0, z1 in (
            (low[0], high[0], low[2], a[2]),
            (low[0], high[0], b[2], high[2]),
            (low[0], a[0], a[2], b[2]),
            (b[0], high[0], a[2], b[2]),
        ):
            edges.append(slab((x0 + 0.002, y - 0.001, z0 + 0.002), (x1 - 0.002, y + 0.001, z1 - 0.002)))
        return joined([hollow, *edges])

    body.append(model.primitive(*inside(low[1] + 0.034, seam, 1), lining))
    lid.append(model.primitive(*inside(seam, min(seam + 0.07, high[1] - 0.02), -1), lining))
    mesh["primitives"] = body
    model.json["meshes"].append({"name": "lid", "primitives": lid})
    hinge = np.array([0.0, seam, low[2]])
    pivot = model.node({"name": "lid", "translation": hinge.tolist()})
    model.node(
        {"name": "lid_mesh", "mesh": len(model.json["meshes"]) - 1, "translation": (-hinge).tolist()}, pivot
    )
    model.opens(
        pivot, np.array([0.0, seam + 0.03, high[2]]) - hinge, (0, seam - 0.08, 0), turn=(0, -78), seconds=0.6
    )


def add_to(model, node, shape):
    """A shape more on a part that is one primitive, in its material: as its own primitive."""
    mesh = model.json["meshes"][model.json["nodes"][node]["mesh"]]
    mesh["primitives"].append(model.primitive(*shape, mesh["primitives"][0]["material"]))


def knob_back(model, whole, bare, hole):
    """The knob of one of two doors, mirrored on to the other, which has lost its own, over its hole."""
    primitive = model.json["meshes"][model.json["nodes"][whole]["mesh"]]["primitives"][0]
    attributes = primitive["attributes"]
    corners, normals, uvs = (model.read(attributes[name]) for name in ("POSITION", "NORMAL", "TEXCOORD_0"))
    faces = model.read(primitive["indices"])[:, 0].astype(int).reshape(-1, 3)
    lump = lumps(corners, faces)
    # It is what stands out furthest from the door.
    knob = faces[lump == lump[corners[faces][:, :, 2].max(1).argmax()]]
    used, faces = np.unique(knob, return_inverse=True)
    corners, normals, uvs = corners[used] * [-1, 1, 1], normals[used] * [-1, 1, 1], uvs[used]
    corners[:, :2] += np.array(hole) - (corners.min(0) + corners.max(0))[:2] / 2
    add_to(model, bare, (corners, normals, uvs, faces.reshape(-1, 3)[:, ::-1].ravel()))


def iron_knob(model, node, place, iron):
    """A small turned knob on a door of the gothic cabinet, of the iron of its fittings: where one of them lies in the
    texture."""
    # Radius and height over the front: a rose, a neck and a ball.
    ball = [(0.0145 * np.sin(a), 0.0235 - 0.0135 * np.cos(a)) for a in np.linspace(0.42, np.pi, 12)]
    outline = np.array(
        [(0.0155, 0.0), (0.0155, 0.0045), (0.0135, 0.0065), (0.007, 0.0075), (0.0055, 0.0105), *ball]
    )
    round_ = np.linspace(0, 2 * np.pi, 25)
    along = np.gradient(outline, axis=0)
    corners, normals, uvs, faces = [], [], [], []
    for (radius, height), (wider, higher) in zip(outline, along):
        for angle in round_:
            side = np.array([np.cos(angle), np.sin(angle), 0])
            corners.append(np.array(place) + side * radius + [0, 0, height])
            normal = side * higher + [0, 0, -wider] if radius > 1e-4 else np.array([0, 0, 1.0])
            normals.append(normal / np.linalg.norm(normal))
            uvs.append(np.array(iron) + side[:2] * radius * 0.08)
    for ring in range(len(outline) - 1):
        for k in range(len(round_) - 1):
            a, b = ring * len(round_) + k, (ring + 1) * len(round_) + k
            faces += [a, a + 1, b + 1, a, b + 1, b]
    add_to(model, node, (np.array(corners), np.array(normals), np.array(uvs), np.array(faces)))


def lost_knobs(model):
    """A door that shuts under the other of a pair can not be taken by its edge, so it has a knob."""
    names = [node["name"] for node in model.json["nodes"]]
    if "GothicCabinet_01_door1" in names:
        for door, iron in (("door1", GOTHIC_IRON[0]), ("door3", GOTHIC_IRON[1])):
            iron_knob(model, names.index(f"GothicCabinet_01_{door}"), (0.642, -0.105, -0.0075), iron)
    else:
        doors = (names.index(f"painted_wooden_cabinet_door_0{k}") for k in (2, 1))
        knob_back(model, *doors, PAINTED_HOLE)


def knob_of(model, mesh, side):
    """The middle of the small piece that stands out most on the half of a part nearest to a side, or nothing."""
    best = None
    for primitive in model.json["meshes"][mesh]["primitives"]:
        corners = model.read(primitive["attributes"]["POSITION"])
        faces = model.read(primitive["indices"])[:, 0].astype(int).reshape(-1, 3)
        lump = lumps(corners, faces)
        reach = np.ptp(corners[:, 0]) / 2
        for which in np.unique(lump):
            points = corners[faces[lump == which].ravel()]
            low, high = points.min(0), points.max(0)
            small = np.all(high - low < 0.12) and np.all((high - low)[:2] > 0.03)
            if small and abs((low + high)[0] / 2 - side) < reach and (best is None or high[2] > best[2]):
                best = (*((low + high) / 2)[:2], high[2])
    return None if best is None else (best[0], best[1], best[2] - 0.011)


def shipped_parts(model, slides):
    """Doors and drawers that came as nodes: a drawer slides, a door turns about its origin, the way its mesh lies."""
    for index, node in enumerate(list(model.json["nodes"])):
        if index == 0 or "mesh" not in node:
            continue
        corners = np.concatenate(
            [
                model.read(p["attributes"]["POSITION"])
                for p in model.json["meshes"][node["mesh"]]["primitives"]
            ]
        )
        low, high = corners.min(0), corners.max(0)
        place = np.array(node.get("translation", [0, 0, 0]))
        travel = next((far for part, far in slides.items() if part in node["name"]), None)
        middle = (low + high) / 2
        right = middle[0] < 0
        # A door is taken by its free edge, a drawer by its left knob where it has two.
        side = low[0] + 0.05 if right or travel is not None else high[0] - 0.05
        knob = knob_of(model, node["mesh"], side)
        if travel is not None:
            handle = knob if knob is not None else (middle[0], middle[1], high[2])
            model.opens(index, handle, place + (0, high[1] - 0.04, travel * 0.5), slide=travel)
        else:
            handle = knob if knob is not None else free_edge(corners, right, place[1])
            inside = place + (middle[0], middle[1], -0.1)
            model.opens(index, handle, inside, turn=(1, 95 if right else -95), seconds=0.55)


def free_edge(corners, left, floor):
    """Where a hand takes a door that has no knob and stands ajar: its free edge, on its front, as near below her chin
    as a third of the door about its middle allows."""
    edge = corners[:, 0].min() if left else corners[:, 0].max()
    near = corners[np.abs(corners[:, 0] - edge) < 0.03]
    low, high = corners[:, 1].min(), corners[:, 1].max()
    height = np.clip(1.42 - floor, low + (high - low) / 6, high - (high - low) / 6)
    return edge, height, near[:, 2].max()


def aside(size):
    """Half the smaller of a knob's two sizes, and how much more half the other is: a cup or a bar is long."""
    half = np.sort(size[:2]) / 2
    return half[0], half[1] - half[0] if half[1] > 1.6 * half[0] else 0


def rims(model):
    """Where each handle's knob stands on its front, as far aside as its rim, and higher if it is long: the smallest piece at the handle, or for
    a door without a knob, one's place on its bare edge. A lid has none."""
    nodes = model.json["nodes"]
    for index, node in enumerate(list(nodes)):
        for child in list(node.get("children", [])):
            name = nodes[child]["name"]
            if not name.startswith("handle_") or "mesh" not in node:
                continue
            handle = np.array(nodes[child]["translation"])
            rim = np.array([0.021, 0, 0])
            least = np.inf
            for primitive in model.json["meshes"][node["mesh"]]["primitives"]:
                corners = model.read(primitive["attributes"]["POSITION"])
                faces = model.read(primitive["indices"])[:, 0].astype(int).reshape(-1, 3)
                lump = lumps(corners, faces)
                for which in np.unique(lump):
                    points = corners[faces[lump == which].ravel()] - handle
                    low, high = points.min(0), points.max(0)
                    size = np.prod(high - low + 0.01)
                    if (
                        size < least
                        and np.all(high - low < 0.12)
                        and np.all(low < 0.01)
                        and np.all(high > -0.01)
                    ):
                        least, rim = size, np.array([*aside(high - low), min(low[2], 0)])
            place = [round(float(v), 4) for v in handle + rim]
            model.node({"name": name.replace("handle", "rim"), "translation": place}, index)


def main():
    jobs = {
        "gothic_cabinet/gothic_cabinet": lambda m: (lost_knobs(m), shipped_parts(m, {})),
        "vintage_cabinet/vintage_cabinet": lambda m: shipped_parts(m, {}),
        "gothic_commode/gothic_commode": lambda m: shipped_parts(m, {"door": 0.3}),
        "painted_cabinet/painted_cabinet": lambda m: (lost_knobs(m), shipped_parts(m, {"drawer": 0.2})),
        "Made/desk": desk_drawers,
        "Made/dressing_table": desk_drawers,
        "Made/trunk": lambda m: trunk_lid(m, 0.31),
        "Made/trunk_small": lambda m: trunk_lid(m, 0.31),
        "Made/chest": lambda m: trunk_lid(m, 0.47),
    }
    for name, job in jobs.items():
        model = Model(PROPS / f"{name}.gltf")
        if any(clip["name"].startswith("open_") for clip in model.json.get("animations", [])):
            if any(node.get("name", "").startswith("rim_") for node in model.json["nodes"]):
                print(name, "opens already")
                continue
            rims(model)
            model.save()
            continue
        job(model)
        rims(model)
        model.save()
        print(name, len(model.json["animations"]), "parts")


if __name__ == "__main__":
    main()
