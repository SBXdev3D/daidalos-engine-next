#!/usr/bin/env python3
"""Hides a door behind a bookcase of the manor's library (ADR-0239): its three models and its entities.

    python scripts/open_library.py

Takes four bays of shelves out of the library's north wall, cuts a doorway through it, and makes of what was taken out
one bookcase that stands free, deeper than those built in: Kit/Rooms/library_bookcase.gltf. The room behind it is
Kit/Rooms/hidden_room.gltf, and the marks that the case has left on the floor are Decals/scrapes.png. Then it writes the
level's entities. A library that is open already is left as it is. Needs numpy and Pillow.
"""

import copy
import json
from pathlib import Path

import numpy as np
from open_furniture import Model, joined, lumps, slab
from PIL import Image, ImageFilter

MANOR = Path(__file__).resolve().parent.parent / "assets" / "Manor"
ROOMS = MANOR / "Kit" / "Rooms"
# The bays taken out, the middle of the doorway, and how wide and high it is cut for the kit's narrow frame.
BAYS = (7.49, 12.135)
DOOR = 9.3
CUT = (0.483, 2.243)
# The case: half its width, half its depth and its height; where its middle stands, and how far it slides.
HALF, DEEP, HIGH = 0.69, 0.23, 2.99
STANDS = -24.53
SLIDES = 1.34
# The room behind the wall, inside.
LOW, TOP = np.array([7.4, 0.0, -27.9]), np.array([10.9, 2.7, -25.2])
# How many times a texture goes round in a metre, as the kit has it.
TILES = {"oak": 1.0, "floor_worn": 0.5, "plaster_old": 0.5, "stone": 0.5}


def cut_box(corners, normals, uvs, faces, low, high):
    """A mesh without what of it is inside a box: its triangles are cut along the box's sides."""
    whole = np.c_[corners, normals, uvs].astype(float)
    kept, added = [], []
    for face in faces:
        shape = whole[face]
        if (shape[:, :3].max(0) <= low).any() or (shape[:, :3].min(0) >= high).any():
            kept.append(face)
            continue
        for axis in range(3):
            for sign, edge in ((1, low[axis]), (-1, high[axis])):
                away = sign * (edge - shape[:, axis])  # Above 0 outside the box.
                outside, inside = [], []
                for i in range(len(shape)):
                    j = (i + 1) % len(shape)
                    (outside if away[i] > 0 else inside).append(shape[i])
                    if (away[i] > 0) != (away[j] > 0):
                        between = shape[i] + (shape[j] - shape[i]) * away[i] / (away[i] - away[j])
                        outside.append(between)
                        inside.append(between)
                if len(outside) >= 3:
                    added += [[outside[0], a, b] for a, b in zip(outside[1:], outside[2:])]
                shape = np.array(inside)
                if len(shape) < 3:
                    break
            if len(shape) < 3:
                break
    if not added:
        return corners, normals, uvs, np.array(kept, int).reshape(-1, 3)
    added = np.array(added).reshape(-1, whole.shape[1])
    extra = np.arange(len(added)).reshape(-1, 3) + len(whole)
    whole = np.r_[whole, added]
    return whole[:, :3], whole[:, 3:6], whole[:, 6:8], np.r_[np.array(kept, int).reshape(-1, 3), extra]


def used(corners, normals, uvs, faces):
    """The same with only the corners its faces have."""
    which, places = np.unique(faces.ravel(), return_inverse=True)
    return corners[which], normals[which], uvs[which], places.reshape(-1)


def board(low, high, tiles, lengthwise):
    """A box whose texture's grain, which runs up it, goes along one of its axes."""
    corners, normals, uvs, faces = slab(low, high)
    for i, (corner, normal) in enumerate(zip(corners, normals)):
        side = np.argmax(np.abs(normal))
        others = [axis for axis in range(3) if axis != side]
        v = lengthwise if lengthwise in others else others[0]
        u = next(axis for axis in others if axis != v)
        uvs[i] = corner[u] * tiles, corner[v] * tiles
    return corners, normals, uvs, faces


def model_like(source, path, parts, title):
    """A model of parts by material, each a mesh, with the materials of another as they are there."""
    was = source.json
    model = Model.__new__(Model)
    model.path, model.bin, model.data = path, path.with_suffix(".bin"), bytearray()
    asset = {**was["asset"], "generator": "scripts/open_library.py"}
    model.json = {
        "asset": asset,
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": title, "mesh": 0}],
    }
    materials, textures, images = [], [], []

    def texture(slot):
        number = len(textures)
        picture = was["textures"][slot["index"]]["extensions"]["KHR_texture_basisu"]["source"]
        images.append(was["images"][picture])
        textures.append({"extensions": {"KHR_texture_basisu": {"source": number}}})
        return {**slot, "index": number}

    primitives = []
    model.json |= {"buffers": [{"uri": model.bin.name, "byteLength": 0}], "bufferViews": [], "accessors": []}
    for name, shape in parts.items():
        material = copy.deepcopy(next(m for m in was["materials"] if m["name"] == name))
        surface = material["pbrMetallicRoughness"]
        for owner, slot in (
            (surface, "baseColorTexture"),
            (surface, "metallicRoughnessTexture"),
            (material, "normalTexture"),
        ):
            owner[slot] = texture(owner[slot])
        if "occlusionTexture" in material:
            material["occlusionTexture"]["index"] = surface["metallicRoughnessTexture"]["index"]
        materials.append(material)
        primitives.append(model.primitive(*shape, len(materials) - 1))
    model.json |= {
        "materials": materials,
        "textures": textures,
        "images": images,
        "meshes": [{"name": title, "primitives": primitives}],
        "extensionsUsed": ["KHR_texture_basisu"],
    }
    model.save()
    path.with_name(path.name + ".import.json").write_text(
        json.dumps(
            {"comment": "Written by scripts/open_library.py.", "level_collision": False, "scale": 1.0},
            indent=2,
        )
        + "\n"
    )


def open_shell(library):
    """Takes the bays out and cuts the doorway; returns the books of one bay, in the library's space."""
    books = None
    for primitive in library.json["meshes"][0]["primitives"]:
        name = library.json["materials"][primitive["material"]]["name"]
        corners, normals, uvs = (
            library.read(primitive["attributes"][a]) for a in ("POSITION", "NORMAL", "TEXCOORD_0")
        )
        faces = library.read(primitive["indices"])[:, 0].astype(int).reshape(-1, 3)
        before = len(faces)
        if name in ("oak", "books"):
            lump = lumps(corners, faces)
            gone = np.zeros(len(faces), bool)
            bay = np.zeros(len(faces), bool)
            for which in np.unique(lump):
                own = corners[faces[lump == which].ravel()]
                low, high = own.min(0), own.max(0)
                if (
                    low[0] > BAYS[0]
                    and high[0] < BAYS[1]
                    and high[1] < 3.08
                    and high[2] < -24.4
                    and low[1] > 0.1
                ):
                    gone |= lump == which
                    if low[0] > 8.695 and high[0] < 9.82:
                        bay |= lump == which
            if name == "books":
                books = used(corners, normals, uvs, faces[bay])
            faces = faces[~gone]
        # The foot of the shelves, and the doorway through whatever the wall is made of.
        if name == "oak":
            foot = np.array([BAYS[0], -0.05, -24.785]), np.array([BAYS[1], 0.2, -24.4])
            corners, normals, uvs, faces = cut_box(corners, normals, uvs, faces, *foot)
        hole = np.array([DOOR - CUT[0], 0.001, -25.1]), np.array([DOOR + CUT[0], CUT[1], -24.6])
        corners, normals, uvs, faces = cut_box(corners, normals, uvs, faces, *hole)
        if len(faces) == before and name not in ("oak", "books"):
            continue
        print(f"  {name}: {before} faces, now {len(faces)}")
        corners, normals, uvs, faces = used(corners, normals, uvs, faces)
        primitive["attributes"] = {
            "POSITION": library.add(corners, 5126, 34962, True),
            "NORMAL": library.add(normals, 5126, 34962),
            "TEXCOORD_0": library.add(uvs, 5126, 34962),
        }
        kind = 5123 if len(corners) < 65536 else 5125
        primitive["indices"] = library.add(faces, kind, 34963)
    pack(library)
    return books


def pack(model):
    """Leaves out of a model's buffer what nothing in it uses any more."""
    old, views, accessors = bytes(model.data), model.json["bufferViews"], model.json["accessors"]
    data, kept_views, kept, places = bytearray(), [], [], {}

    def keep(index):
        if index not in places:
            accessor = dict(accessors[index])
            view = dict(views[accessor["bufferView"]])
            while len(data) % 4:
                data.append(0)
            start = view.get("byteOffset", 0)
            view["byteOffset"] = len(data)
            data.extend(old[start : start + view["byteLength"]])
            kept_views.append(view)
            accessor["bufferView"] = len(kept_views) - 1
            kept.append(accessor)
            places[index] = len(kept) - 1
        return places[index]

    for mesh in model.json["meshes"]:
        for primitive in mesh["primitives"]:
            primitive["attributes"] = {k: keep(v) for k, v in primitive["attributes"].items()}
            primitive["indices"] = keep(primitive["indices"])
    model.data = data
    model.json["bufferViews"], model.json["accessors"] = kept_views, kept


def bookcase(books):
    """The case that stands free, its middle at the foot at the origin, its books towards +Z."""
    side, tiles = 0.045, TILES["oak"]
    inside = HALF - side
    boards = [
        board((-HALF, 0, -DEEP), (-inside, HIGH, DEEP), tiles, 1),
        board((inside, 0, -DEEP), (HALF, HIGH, DEEP), tiles, 1),
        board((-inside, 0.0, -DEEP), (inside, HIGH, -DEEP + 0.02), tiles, 1),
        board((-inside, HIGH - 0.05, -DEEP + 0.02), (inside, HIGH, DEEP), tiles, 0),
        board((-inside, 0.0, -DEEP + 0.02), (inside, 0.13, DEEP - 0.02), tiles, 0),
    ]
    boards += [
        board((-inside, y, -DEEP + 0.02), (inside, y + 0.022, DEEP - 0.012), tiles, 0)
        for y in (0.47, 0.825, 1.183, 1.54, 1.897, 2.255, 2.61)
    ]
    corners, normals, uvs, faces = books
    corners = corners.astype(float).copy()
    low, high = corners.min(0), corners.max(0)
    corners[:, 0] = np.interp(corners[:, 0], (low[0], high[0]), (-inside + 0.004, inside - 0.004))
    corners[:, 2] += DEEP - 0.03 - high[2]
    return {"oak": joined(boards), "books": (corners, normals, uvs, faces)}


def room():
    """The room behind the wall, seen from inside: a store the masons left between two walls."""
    parts = {}
    low, high = LOW, TOP
    corners, normals, uvs, faces = slab(low, high, True)
    faces = faces.reshape(-1, 3)
    for name, way in (("floor_worn", (0, 1, 0)), ("oak", (0, -1, 0)), ("plaster_old", None)):
        facing = normals[faces[:, 0]]
        mine = facing @ np.array(way) > 0.5 if way else np.abs(facing[:, 1]) < 0.5
        shape = corners, normals, uvs * TILES[name] / 1.5, faces[mine]
        if name == "plaster_old":
            hole = np.array([DOOR - CUT[0], -0.1, high[2] - 0.05]), np.array(
                [DOOR + CUT[0], CUT[1], high[2] + 0.05]
            )
            shape = cut_box(*shape, *hole)
        shapes = [used(*shape)]
        if name == "floor_worn":  # And under the door, between the two walls.
            sill = board((DOOR - CUT[0], -0.02, high[2]), (DOOR + CUT[0], 0.0, -24.8), TILES[name], 0)
            shapes.append(sill)
        if name == "oak":  # The beams the ceiling lies on, and a board at the foot of the walls.
            shapes += [
                board((x, high[1] - 0.14, low[2]), (x + 0.12, high[1], high[2]), TILES[name], 2)
                for x in np.arange(low[0] + 0.5, high[0], 0.8)
            ]
            foot = 0.09
            shapes += [
                board((low[0], 0, low[2]), (high[0], foot, low[2] + 0.015), TILES[name], 0),
                board((low[0], 0, low[2]), (low[0] + 0.015, foot, high[2]), TILES[name], 2),
                board((high[0] - 0.015, 0, low[2]), (high[0], foot, high[2]), TILES[name], 2),
            ]
        parts[name] = joined(shapes)
    return parts


def scrapes(path):
    """What the case's foot has worn into the floor: two tracks along the picture, and scratches all between."""
    dice = np.random.default_rng(239)
    wide, tall = 1024, 512
    raw, gouges = np.zeros((tall, wide)), np.zeros((tall, wide))
    tracks = [(raw, middle, 0.030, 26, (4, 9)) for middle in (0.26, 0.76)]
    tracks += [(gouges, middle, 0.036, 22, (2, 5)) for middle in (0.26, 0.76)]
    tracks += [(raw, 0.5, 0.16, 26, (1, 3)), (gouges, 0.5, 0.17, 20, (1, 3))]
    for layer, middle, spread, count, widths in tracks:
        for _ in range(count):
            y = (middle + dice.normal(0, spread)) * tall
            first = max(0.0, dice.normal(0.02, 0.08)) * wide
            last = min(1.0, 1.0 - abs(dice.normal(0, 0.14))) * wide
            strength, bend = dice.uniform(0.45, 1.0), dice.normal(0, 4.0)
            x = np.arange(int(first), int(last))
            way = (x - first) / max(last - first, 1)
            rows = y + bend * np.sin(way * 3.1)
            skips = np.clip(0.75 + 0.5 * np.sin(x * dice.uniform(0.01, 0.04) + y), 0, 1)
            drawn = strength * skips * np.minimum(1.0, np.minimum(way * 14, (1 - way) * 7))
            for off in range(dice.integers(*widths)):
                at = np.clip(np.round(rows + off).astype(int), 0, tall - 1)
                layer[at, x] = np.maximum(layer[at, x], drawn)

    def blurred(values, by):
        picture = Image.fromarray((np.clip(values, 0, 1) * 255).astype(np.uint8))
        return np.asarray(picture.filter(ImageFilter.GaussianBlur(by))).astype(float) / 255

    # Gouges with dirt in them, the raw wood beside them, and the wax rubbed off all around.
    gouges = np.clip(blurred(gouges, 0.8) * 1.4, 0, 1)
    raw = np.clip(blurred(raw, 0.8) * 1.2, 0, 1) * (1 - gouges)
    rubbed = np.clip(blurred(np.maximum(raw, gouges), 14) * 1.3, 0, 0.55) * (1 - gouges) * (1 - raw)
    dirt, pale, dull = np.array([16, 10, 6]), np.array([232, 204, 160]), np.array([62, 42, 27])
    alpha = np.clip(gouges + raw * 0.9 + rubbed, 0, 1)
    color = gouges[..., None] * dirt + raw[..., None] * pale + rubbed[..., None] * dull
    picture = np.zeros((tall, wide, 4), np.uint8)
    picture[..., :3] = color / np.maximum(gouges + raw + rubbed, 1e-3)[..., None]
    picture[..., 3] = (alpha * 255).astype(np.uint8)
    Image.fromarray(picture).save(path, optimize=True)


def entities(level):
    """The level's walls and shelves with the doorway in them, the case, the door, the room and what is in it."""
    items = level["entities"]
    named = {item["name"]: item for item in items}
    number = max(item["id"] for item in items)
    left, right = DOOR - CUT[0], DOOR + CUT[0]

    def put(name, folder, place, **rest):
        nonlocal number
        number += 1
        turn = rest.pop("turn", None)
        transform = {"translation": [round(float(v), 4) for v in place]}
        if turn is not None:
            half = np.radians(turn) / 2
            transform["rotation"] = [0.0, round(float(np.sin(half)), 6), 0.0, round(float(np.cos(half)), 6)]
        if "rotation" in rest:
            transform["rotation"] = rest.pop("rotation")
        if "scale" in rest:
            transform["scale"] = rest.pop("scale")
        items.append(
            {"id": number, "name": name, "editor": {"folder": folder}, "transform": transform, **rest}
        )

    def wall(name, low, high, folder="Rooms/Hidden room", surface="plaster"):
        low, high = np.array(low, float), np.array(high, float)
        middle = (low + high) / 2
        size = [round(float(v), 4) for v in high - low]
        block = {"shape": "box", "size": size, "color": [0.6, 0.58, 0.54], "surface": surface, "hidden": True}
        put(name, folder, (middle[0], low[1], middle[2]), block=block)

    north = named["Library wall n 1"]
    north["transform"]["translation"] = [round((7 + left) / 2, 4), 0.0, -24.9]
    north["block"]["size"] = [round(left - 7, 4), 7.6, 0.2]
    wall("Library wall n 2", (left, CUT[1], -25), (right, 7.6, -24.8), "Rooms/Library")
    wall("Library wall n 3", (right, 0, -25), (17, 7.6, -24.8), "Rooms/Library")
    shelves = named["Bookcase Library 1"]
    shelves["transform"]["translation"] = [round((BAYS[1] + 16.8) / 2, 4), 0.0, -24.65]
    shelves["body"]["size"][0] = round(16.8 - BAYS[1], 4)

    x0, y0, z0 = LOW
    x1, y1, z1 = TOP
    wall("Hidden room floor", (x0 - 0.2, y0 - 0.2, z0 - 0.2), (x1 + 0.1, y0, -25.0), surface="wood")
    wall("Hidden room ceiling", (x0 - 0.2, y1, z0 - 0.2), (x1 + 0.1, y1 + 0.2, -25.0))
    wall("Hidden room wall n", (x0 - 0.2, 0, z0 - 0.2), (x1 + 0.1, y1, z0))
    wall("Hidden room wall w", (x0 - 0.2, 0, z0), (x0, y1, -25.0))
    wall("Hidden room wall e", (x1, 0, z0), (x1 + 0.1, y1, -25.0))
    wall("Hidden room wall s 1", (x0, 0, z1), (left, y1, -25.0))
    wall("Hidden room wall s 2", (left, CUT[1], z1), (right, y1, -25.0))
    wall("Hidden room wall s 3", (right, 0, z1), (x1, y1, -25.0))
    put("Hidden room: shell", "Rooms/Hidden room", (0, 0, 0), model="Kit/Rooms/hidden_room.gltf")
    middle = (LOW + TOP) / 2
    put(
        "Cell Hidden room",
        "Cells",
        middle,
        scale=[round(float(v), 4) for v in TOP - LOW + (0, 0.2, 0)],
        cell={},
    )
    items[-1]["game"] = {"kind": "map_room", "room": "hidden_room", "floors": "0", "secret": "true"}
    put("Cell door Library - Hidden room", "Cells", (DOOR, 1.12, -25.0), scale=[0.966, 2.24, 1.0], cell={})

    put(
        "Frame Library - Hidden room",
        "Doors",
        (DOOR, 0, -25),
        model="Kit/Doors/frame_narrow_plain_plain.gltf",
    )
    numbers = [int(i["game"]["id"]) for i in items if i.get("game", {}).get("kind") == "door"]
    put(
        "Door Library - Hidden room",
        "Doors",
        (DOOR - 0.45, 0, -25),
        model="Kit/Doors/leaf_narrow.gltf",
        game={"kind": "door", "id": str(max(numbers) + 1), "radius": "-1", "swing": "100"},
    )
    put(
        "Heavy bookcase",
        "Rooms/Library",
        (DOOR, 0, STANDS),
        model="Kit/Rooms/library_bookcase.gltf",
        game={"kind": "heavy", "slide": str(SLIDES)},
    )
    # From beside the case to where its foot stops, on the boards.
    put(
        "Library floor scrapes",
        "Rooms/Library",
        (DOOR + HALF + SLIDES / 2 - 0.08, 0.0, STANDS),
        rotation=[-0.7071068, 0.0, 0.0, 0.7071068],
        scale=[round(SLIDES + 0.2, 3), 0.6, 0.2],
        decal={"texture": "Decals/scrapes.png", "roughness": 0.85},
    )

    def prop(name, model, place, turn=0.0, **rest):
        put(name, "Rooms/Hidden room", place, turn=turn, model=model, **rest)

    prop("Hidden room bed", "Props/Made/child_bed.gltf", (7.79, 0, -27.0), 90.0)
    named_bed = items[-1]
    named_bed["body"] = {"mass": 0, "center": [0.0, 0.25, 0.0], "size": [1.4, 0.5, 0.7], "surface": "cloth"}
    prop("Hidden room trunk", "Props/Made/trunk_small.gltf", (10.35, 0, -27.55), -12.0)
    items[-1]["body"] = {"mass": 0, "center": [0.0, 0.2, 0.0], "size": [0.72, 0.38, 0.4], "surface": "wood"}
    prop("Hidden room table", "Props/tall_side_table/tall_side_table.gltf", (8.62, 0, -27.6), 8.0)
    items[-1]["body"] = {"mass": 0, "center": [0.0, 0.38, 0.0], "size": [0.38, 0.76, 0.38], "surface": "wood"}
    prop("Hidden room candle", "Props/candlestick.gltf", (8.71, 0.762, -27.68), 0.0)
    prop("Hidden room doll", "Props/Made/doll.gltf", (7.82, 0.62, -27.25), 70.0)
    prop("Hidden room books", "Props/Made/book_pile_0.gltf", (9.55, 0, -27.6), 170.0)
    prop("Hidden room blocks", "Props/Made/toy_blocks_0.gltf", (9.0, 0, -26.6), 35.0)
    prop("Hidden room cobweb", "Props/cobweb.gltf", (10.88, 2.68, -27.88), 0.0)
    prop(
        "Note Hidden room",
        "Props/paper.gltf",
        (8.57, 0.765, -27.52),
        -15.0,
        game={"kind": "examine", "file": "hiding_place"},
    )
    pickups = (
        (
            "Health Hidden room",
            "../Items/first_aid.gltf",
            (10.3, 0.42, -27.5),
            20.0,
            {"kind": "health", "glint": "0.03", "difficulty": "normal"},
        ),
        (
            "Rifle ammo Hidden room",
            "../Items/rifle_rounds.gltf",
            (10.55, 0.42, -27.6),
            -30.0,
            {"kind": "rifle_ammo", "glint": "0.02"},
        ),
    )
    for name, model, place, turn, game in pickups:
        put(name, "Pickups", place, turn=turn, model=model, game=game)


def main():
    path = MANOR / "Manor.level.json"
    text = path.read_text()
    level = json.loads(text)
    if any(item["name"] == "Heavy bookcase" for item in level["entities"]):
        print("The library is open already")
        return
    library = Model(ROOMS / "library.gltf")
    print("library.gltf")
    books = open_shell(library)
    model_like(library, ROOMS / "library_bookcase.gltf", bookcase(books), "library_bookcase")
    model_like(library, ROOMS / "hidden_room.gltf", room(), "hidden_room")
    library.save()
    scrapes(MANOR / "Decals" / "scrapes.png")
    entities(level)
    path.write_text(json.dumps(level, indent=2, ensure_ascii=False) + "\n")


if __name__ == "__main__":
    main()
