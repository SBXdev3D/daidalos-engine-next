#!/usr/bin/env python3
# Daidalos Engine Next
# Copyright (C) 2011-2026 Stéphane Baudoux
# SPDX-License-Identifier: MIT OR Apache-2.0
"""Makes what flies when a head bursts (ADR-0232): a lump of flesh and a shard of skull, as particles' meshes.

Usage: python3 scripts/make_gore.py
"""

import json
import pathlib
import struct

import numpy as np

OUT = pathlib.Path(__file__).resolve().parent.parent / "assets" / "Shared" / "Effects" / "Meshes"


def sphere(cuts):
    """An icosphere: its points and triangles."""
    t = (1 + 5**0.5) / 2
    points = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t)]
    points += [(0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    points = [np.array(p) / np.linalg.norm(p) for p in points]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2)]
    faces += [(10, 7, 6), (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5)]
    faces += [(2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    for _ in range(cuts):
        middles, cut = {}, []

        def middle(a, b):
            key = (min(a, b), max(a, b))
            if key not in middles:
                m = points[a] + points[b]
                middles[key] = len(points)
                points.append(m / np.linalg.norm(m))
            return middles[key]

        for a, b, c in faces:
            ab, bc, ca = middle(a, b), middle(b, c), middle(c, a)
            cut += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = cut
    return np.array(points), np.array(faces)


def flesh():
    """A torn lump, some 3 cm long."""
    points, faces = sphere(2)
    random = np.random.default_rng(7)
    bumps = sum(
        a * np.sin(points @ (random.normal(size=3) * f) + random.uniform(0, 6))[:, None]
        for f, a in ((2.5, 0.22), (4.5, 0.16), (8, 0.09))
        for _ in range(3)
    )
    return points * (1 + bumps) * [0.016, 0.008, 0.011], faces


def skull():
    """A shard of the skull, some 4 cm across: a plate bent as a head is, 5 mm thick, with a broken outline."""
    outline = np.array([(-0.020, -0.006), (-0.009, -0.016), (0.008, -0.013), (0.021, -0.003), (0.012, 0.011)])
    outline = np.concatenate([outline, [(-0.001, 0.008), (-0.013, 0.015)]])
    rings = np.concatenate([outline, outline * 0.5, [(0, 0)]])
    height = lambda p: 0.075 * (np.cos(np.linalg.norm(p, axis=1) / 0.075) - 1)
    top = np.column_stack([rings[:, 0], height(rings) + 0.0025, rings[:, 1]])
    count, whole = len(outline), len(rings)
    faces = []
    for a in range(count):
        b = (a + 1) % count
        faces += [(a, a + count, b), (b, a + count, b + count), (a + count, whole - 1, b + count)]
    under = [(a + whole, c + whole, b + whole) for a, b, c in faces]
    rim = []
    for a in range(count):
        b = (a + 1) % count
        rim += [(a, b, a + whole), (b, b + whole, a + whole)]
    return np.concatenate([top, top - [0, 0.005, 0]]), np.array(faces + under + rim)


def write(name, points, faces, smooth, colour, roughness):
    corners = points[faces]
    flat = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    # Outwards, whatever way the triangles were listed.
    inside = np.einsum("ij,ij->i", flat, corners.mean(1) - points.mean(0)).sum() < 0
    if inside:
        faces, flat = faces[:, ::-1], -flat
        corners = points[faces]
    if smooth:
        normals = np.zeros_like(points)
        for corner in range(3):
            np.add.at(normals, faces[:, corner], flat)
        positions, index = points, faces.ravel()
    else:
        positions, normals, index = corners.reshape(-1, 3), np.repeat(flat, 3, 0), np.arange(faces.size)
    normals = normals / np.linalg.norm(normals, axis=1, keepdims=True)
    parts = [positions.astype("<f4"), normals.astype("<f4"), (positions[:, [0, 2]] * 20).astype("<f4")]
    parts.append(index.astype("<u4"))
    views, accessors, data = [], [], b""
    for n, part in enumerate(parts):
        views.append({"buffer": 0, "byteOffset": len(data), "byteLength": part.nbytes, "target": 34963 - (n < 3)})
        kind = ("VEC3", "VEC3", "VEC2", "SCALAR")[n]
        accessors.append({"bufferView": n, "componentType": 5126 if n < 3 else 5125, "count": len(part), "type": kind})
        data += part.tobytes()
    accessors[0] |= {"min": parts[0].min(0).tolist(), "max": parts[0].max(0).tolist()}
    gltf = {
        "asset": {"version": "2.0", "generator": "scripts/make_gore.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"mesh": 0, "name": name}],
        "meshes": [
            {
                "name": name,
                "primitives": [
                    {"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}
                ],
            }
        ],
        "materials": [
            {
                "name": name,
                "pbrMetallicRoughness": {
                    "baseColorFactor": [*colour, 1.0],
                    "metallicFactor": 0.0,
                    "roughnessFactor": roughness,
                },
            }
        ],
        "buffers": [{"byteLength": len(data)}],
        "bufferViews": views,
        "accessors": accessors,
    }
    head = json.dumps(gltf, separators=(",", ":")).encode()
    head += b" " * (-len(head) % 4)
    whole = struct.pack("<4sII", b"glTF", 2, 28 + len(head) + len(data))
    whole += struct.pack("<I4s", len(head), b"JSON") + head + struct.pack("<I4s", len(data), b"BIN\0") + data
    (OUT / f"{name}.glb").write_bytes(whole)
    print(f"{name}.glb: {len(faces)} triangles, {len(whole)} bytes")


if __name__ == "__main__":
    write("flesh", *flesh(), True, [0.16, 0.012, 0.010], 0.35)
    write("skull", *skull(), False, [0.42, 0.24, 0.17], 0.5)
