#!/usr/bin/env python3
"""Gives the manor's heroine a ponytail that swings (ADR-0231): bones along it, in her model.

    python scripts/make_heroine_hair.py

It starts each time from her as she was at SOURCE, taken from Git, so that it can be run again. Her shape, textures
and clips stay as they are. Needs numpy, scipy and Pillow.
"""

import json
import sys

import numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

import hair_bones
import make_dead_look as look

FILE = f"{look.CHARACTERS}/investigator/investigator.gltf"
LINKS = 7


class Heroine(look.Look):
    """Her model alone, to read and write as the dead's are."""

    def __init__(self):  # NOSONAR: not the dead's, whose textures and decay she has not.
        text = look.original(FILE).decode()
        self.ending = text[len(text.rstrip()) :]
        self.g, self.fleshed = json.loads(text), {}
        self.w = look.Writer(self.g, look.original(FILE.replace(".gltf", ".bin")))

    def tail(self, m):
        """Which vertices are the ponytail's: those of the pieces that go down behind her neck."""
        w = m.weld()
        edges = np.concatenate([w[m.tri[:, [0, 1]]], w[m.tri[:, [1, 2]]]])
        count = w.max() + 1
        _, piece = connected_components(coo_matrix((np.ones(len(edges)), edges.T), (count, count)), directed=False)
        lowest = np.full(piece.max() + 1, np.inf)
        np.minimum.at(lowest, piece[w], m.pos[:, 1])
        return lowest[piece[w]] < 1.45

    def make(self):
        skin = self.g["skins"][0]
        bones = hair_bones.Skeleton(self.g, self.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4))
        body = [self.mesh(q).pos for part in (".body", "casualsuit") for *_, q, _ in self.primitives(part)]
        head = [(0, 1.675, -0.080), (0, 1.675, -0.010), (0, 1.600, -0.030)]
        back = [(x, y) for y in (1.400, 1.310, 1.200) for x in (-0.110, -0.040, 0.040, 0.110)]
        number = 0
        for bone, places in (("head", head), ("neck_01", [(0, 1.520), (0, 1.470)]), ("spine_03", back)):
            for middle, wide in hair_bones.inside(np.concatenate(body), places):
                bones.ball(number, bone, middle, wide)
                number += 1
        for _, primitives, i, q, _ in list(self.primitives("ponytail01")):
            m = self.mesh(q)
            tail = self.tail(m)
            m.jt[tail], m.wt[tail] = hair_bones.along(bones, 0, m.pos[tail], LINKS)
            primitives[i] = self.w.primitive(m, q["material"])
        skin["inverseBindMatrices"] = self.w.add(bones.matrices(), "MAT4")
        self.w.write(look.ROOT / FILE, self.ending)


def main():
    Heroine().make()


if __name__ == "__main__":
    sys.exit(main())
