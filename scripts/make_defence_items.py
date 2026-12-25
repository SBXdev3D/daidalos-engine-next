#!/usr/bin/env python3
"""Makes the models of what frees her from a grab (ADR-0222): assets/Items/knife.gltf and flash_grenade.gltf.

    python scripts/make_defence_items.py

Everything is made here, from boxes, outlines and turned profiles: no file is read. Metres; the knife lies on its side
along X, the grenade stands. Needs numpy.
"""

import json
from pathlib import Path

import numpy as np

ITEMS = Path(__file__).resolve().parent.parent / "assets" / "Items"

STEEL = ("steel", [0.56, 0.57, 0.58], 1.0, 0.32, "metal")
DARK_STEEL = ("dark_steel", [0.20, 0.20, 0.21], 1.0, 0.5, "metal")
WOOD = ("wood", [0.16, 0.075, 0.035], 0.0, 0.55, "wood")
OLIVE = ("olive", [0.13, 0.15, 0.08], 0.0, 0.6, "metal")
WHITE = ("white", [0.72, 0.70, 0.62], 0.0, 0.6, "metal")


def faceted(quads):
    """Quads and triangles, each with its own normal."""
    points, normals, indices = [], [], []
    for face in quads:
        face = np.asarray(face, float)
        normal = np.cross(face[1] - face[0], face[2] - face[0])
        if np.linalg.norm(normal) < 1e-12:
            normal = np.cross(face[2] - face[0], face[-1] - face[0])
        normal = normal / max(np.linalg.norm(normal), 1e-12)
        first = len(points)
        points += list(face)
        normals += [normal] * len(face)
        for i in range(1, len(face) - 1):
            indices += [first, first + i, first + i + 1]
    return np.array(points), np.array(normals), np.array(indices)


def prism(low, high):
    """Between two outlines with as many points, seen counterclockwise from above."""
    low, high = np.asarray(low, float), np.asarray(high, float)
    count = len(low)
    sides = [[low[i], low[(i + 1) % count], high[(i + 1) % count], high[i]] for i in range(count)]
    return faceted([*sides, high, low[::-1]])


def box(x, y, z):
    corners = [(x[0], z[1]), (x[1], z[1]), (x[1], z[0]), (x[0], z[0])]
    return prism([(a, y[0], b) for a, b in corners], [(a, y[1], b) for a, b in corners])


def turned(profile, segments=32):
    """A profile of (radius, height) about the upright, smooth but where it is told twice."""
    points, normals, indices = [], [], []
    angles = np.linspace(0, 2 * np.pi, segments + 1)
    for (r0, y0), (r1, y1) in zip(profile, profile[1:]):
        if r0 == r1 and y0 == y1:
            continue
        out = np.array([y1 - y0, r0 - r1]) / np.hypot(y1 - y0, r0 - r1)
        first = len(points)
        for angle in angles:
            c, s = np.cos(angle), -np.sin(angle)
            for r, y in ((r0, y0), (r1, y1)):
                points.append([r * c, y, r * s])
                normals.append([out[0] * c, out[1], out[0] * s])
        for i in range(segments):
            a = first + 2 * i
            indices += [a, a + 2, a + 3, a, a + 3, a + 1]
    return np.array(points), np.array(normals), np.array(indices)


def moved(shape, by=(0, 0, 0), about_x=0.0):
    c, s = np.cos(np.radians(about_x)), np.sin(np.radians(about_x))
    turn = np.array([[1, 0, 0], [0, c, -s], [0, s, c]])
    points, normals, indices = shape
    return points @ turn.T + np.asarray(by, float), normals @ turn.T, indices


def ring(radius, thick, around=24, across=8):
    points, normals, indices = [], [], []
    for i in range(around + 1):
        a = 2 * np.pi * i / around
        out = np.array([np.cos(a), np.sin(a), 0])
        for j in range(across + 1):
            b = 2 * np.pi * j / across
            normal = out * np.cos(b) + np.array([0, 0, 1]) * np.sin(b)
            points.append(out * radius + normal * thick)
            normals.append(normal)
    for i in range(around):
        for j in range(across):
            a, b = i * (across + 1) + j, (i + 1) * (across + 1) + j
            indices += [a, b, b + 1, a, b + 1, a + 1]
    return np.array(points), np.array(normals), np.array(indices)


def write(name, parts):
    data, views, accessors, primitives, materials = bytearray(), [], [], [], []

    def store(values, kind, target):
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": values.nbytes, "target": target})
        accessor = {
            "bufferView": len(views) - 1,
            "componentType": 5126 if values.dtype == np.float32 else 5125,
            "count": len(values),
            "type": kind,
        }
        if target == 34962 and kind == "VEC3":
            accessor["min"], accessor["max"] = values.min(0).tolist(), values.max(0).tolist()
        data.extend(values.tobytes())
        accessors.append(accessor)
        return len(accessors) - 1

    for (label, color, metal, rough, surface), shapes in parts:
        points, normals, indices, count = [], [], [], 0
        for p, n, i in shapes:
            points.append(p)
            normals.append(n)
            indices.append(i + count)
            count += len(p)
        points, normals = np.concatenate(points).astype("<f4"), np.concatenate(normals).astype("<f4")
        across = np.cross(np.where(np.abs(normals[:, 1:2]) > 0.9, [[1.0, 0, 0]], [[0, 1.0, 0]]), normals)
        across /= np.linalg.norm(across, axis=1, keepdims=True)
        tangents = np.concatenate([across, np.ones((count, 1))], 1).astype("<f4")
        primitives.append(
            {
                "attributes": {
                    "POSITION": store(points, "VEC3", 34962),
                    "NORMAL": store(normals, "VEC3", 34962),
                    "TANGENT": store(tangents, "VEC4", 34962),
                    "TEXCOORD_0": store(points[:, [0, 2]].copy(), "VEC2", 34962),
                },
                "indices": store(np.concatenate(indices).astype("<u4"), "SCALAR", 34963),
                "material": len(materials),
            }
        )
        materials.append(
            {
                "name": label,
                "pbrMetallicRoughness": {
                    "baseColorFactor": [*color, 1.0],
                    "metallicFactor": metal,
                    "roughnessFactor": rough,
                },
                "extras": {"surface": surface},
            }
        )
    gltf = {
        "asset": {"version": "2.0", "generator": "daidalos make_defence_items.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": name, "mesh": 0}],
        "meshes": [{"name": name, "primitives": primitives}],
        "materials": materials,
        "bufferViews": views,
        "accessors": accessors,
        "buffers": [{"uri": f"{name}.bin", "byteLength": len(data)}],
    }
    (ITEMS / f"{name}.bin").write_bytes(data)
    (ITEMS / f"{name}.gltf").write_text(json.dumps(gltf, indent=1) + "\n", encoding="utf-8")
    print(f"{name}: {len(data)} bytes")


def knife():
    # A cook's knife: the blade's outline at its middle, thinned to an edge, its spine 2.4 mm thick.
    spine = [(0.0, -0.011), (0.10, -0.011), (0.15, -0.007), (0.185, 0.004)]
    edge = [(0.185, 0.004), (0.165, 0.016), (0.13, 0.024), (0.07, 0.027), (0.0, 0.026)]
    middle = 0.009
    faces = []
    steps = 14
    along = np.linspace(0.0, 0.185, steps + 1)
    top = np.interp(along, *zip(*spine))
    low = np.interp(along, *zip(*edge[::-1]))
    for side in (-1, 1):
        for i in range(steps):
            a = [along[i], middle + side * 0.0012 * (1 - 0.6 * i / steps), top[i]]
            b = [along[i + 1], middle + side * 0.0012 * (1 - 0.6 * (i + 1) / steps), top[i + 1]]
            c, d = [along[i + 1], middle, low[i + 1]], [along[i], middle, low[i]]
            faces.append([a, d, c, b] if side > 0 else [a, b, c, d])
    for i in range(steps):
        thick, after = 0.0012 * (1 - 0.6 * i / steps), 0.0012 * (1 - 0.6 * (i + 1) / steps)
        faces.append(
            [
                [along[i], middle - thick, top[i]],
                [along[i], middle + thick, top[i]],
                [along[i + 1], middle + after, top[i + 1]],
                [along[i + 1], middle - after, top[i + 1]],
            ]
        )
    outline = [(-0.118, 0.012), (-0.060, 0.008), (-0.004, 0.012), (-0.004, -0.011), (-0.060, -0.010), (-0.112, -0.012),
               (-0.121, 0.0)]
    inner = [(x * 0.985 - 0.001, z * 0.6) for x, z in outline]
    scales = [
        prism([(x, y0, z) for x, z in a], [(x, y1, z) for x, z in b])
        for a, b, y0, y1 in ((inner, outline, 0.0, 0.004), (outline, outline, 0.004, 0.014), (outline, inner, 0.014, 0.018))
    ]
    rivets = [moved(turned([(0.0028, 0.0), (0.0028, 0.0186), (0.0, 0.0188)], 12), (x, 0, 0)) for x in (-0.03, -0.06, -0.09)]
    write("knife", [(STEEL, [faceted(faces), box((-0.006, 0.004), (0.002, 0.016), (-0.012, 0.014)), *rivets]), (WOOD, scales)])


def flash_grenade():
    body = turned([(0.0, 0.0), (0.020, 0.0), (0.022, 0.002), (0.022, 0.088), (0.020, 0.090), (0.0, 0.090)])
    band = turned([(0.0222, 0.060), (0.0226, 0.0605), (0.0226, 0.0705), (0.0222, 0.071)])
    neck = turned([(0.012, 0.089), (0.012, 0.100), (0.015, 0.100), (0.015, 0.112), (0.013, 0.114), (0.0, 0.114)], 24)
    lever = [
        box((-0.006, 0.020), (0.114, 0.1165), (-0.006, 0.006)),
        prism(
            [(0.0265, 0.034, 0.006), (0.029, 0.034, 0.006), (0.029, 0.034, -0.006), (0.0265, 0.034, -0.006)],
            [(0.0175, 0.1165, 0.006), (0.020, 0.1165, 0.006), (0.020, 0.1165, -0.006), (0.0175, 0.1165, -0.006)],
        ),
    ]
    pin = [
        moved(turned([(0.0011, -0.018), (0.0011, 0.020)], 8), (0, 0.107, 0), 90),
        moved(ring(0.011, 0.0011), (0, 0.096, 0.021), -12),
    ]
    write("flash_grenade", [(OLIVE, [body]), (WHITE, [band]), (DARK_STEEL, [neck, *lever]), (STEEL, pin)])


if __name__ == "__main__":
    knife()
    flash_grenade()
