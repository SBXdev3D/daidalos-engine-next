"""Bones for hair that hangs and swings (ADR-0231), for the scripts that make the manor's characters.

The engine finds them by name: "hair_<lock>_<link>", one under the other from the head, and "hair_ball_<n>", balls that
the hair stays out of, as wide as their scale (engine/scene/include/daidalos/scene/Hair.hpp).
"""

import numpy as np
from scipy.cluster.vq import kmeans2
from scipy.spatial import cKDTree


class Skeleton:
    """A model's bones as its one skin binds them, to which hair's are added."""

    def __init__(self, gltf, binds):
        """binds: the inverse bind matrices, one transposed matrix for each joint, as glTF holds them."""
        self.gltf, self.joints = gltf, gltf["skins"][0]["joints"]
        self.binds = [bind.T.astype(float) for bind in binds]
        self.named = {gltf["nodes"][node]["name"]: at for at, node in enumerate(self.joints)}

    def placed(self, bone):
        return np.linalg.inv(self.binds[self.named[bone]])

    def _node(self, above, name, **what):
        nodes = self.gltf["nodes"]
        nodes.append({"name": name, **what})
        nodes[above].setdefault("children", []).append(len(nodes) - 1)
        return len(nodes) - 1

    def hang(self, number, points, bone="head"):
        """Bones along these points, each from one to the next, and a node at the last. Returns the first's joint."""
        first, above = len(self.joints), self.joints[self.named[bone]]
        frame = self.placed(bone)
        before = frame
        for link, point in enumerate(points):
            here = frame.copy()
            here[:3, 3] = point
            at = np.linalg.inv(before) @ np.r_[point, 1]
            above = self._node(above, f"hair_{number}_{link}", translation=at[:3].round(6).tolist())
            if link + 1 < len(points):
                self.joints.append(above)
                self.binds.append(np.linalg.inv(here))
            before = here
        return first

    def ball(self, number, bone, middle, wide):
        frame = self.placed(bone)
        at = np.linalg.inv(frame) @ np.r_[middle, 1]
        wide = float(wide / np.linalg.norm(frame[:3, 0]))
        self._node(
            self.joints[self.named[bone]],
            f"hair_ball_{number}",
            translation=at[:3].round(6).tolist(),
            scale=[round(wide, 6)] * 3,
        )

    def matrices(self):
        return np.array([bind.T for bind in self.binds]).reshape(-1, 16).astype("f4")


def inside(points, places, across=0.022):
    """For each place on the front of a body, seen along Z: the middle of the body there, and how wide a ball fits."""
    tree, balls = cKDTree(points), []
    for place in places:
        near = np.abs(points[:, :2] - place[:2]).max(1) < across
        middle = np.array([*place[:2], (points[near, 2].min() + points[near, 2].max()) / 2])
        if len(place) > 2:
            middle[2] = place[2]
        balls.append((middle, tree.query(middle)[0]))
    return balls


def shares(u, links):
    """How much each bone moves what is at u, from 0 at a chain's first point to links - 1 at its last: the first
    column is the head's. Each has the most half way along, and they blend between."""
    middles = np.r_[-0.6, np.arange(links - 1) + 0.5]
    return np.stack([np.interp(u, middles, one) for one in np.eye(links)], -1)


def guides(lines, count, seed):
    """Of many lines of as many points, those that the others go with: the nearest to the middle of each group."""
    flat = lines.reshape(len(lines), -1)
    middles, _ = kmeans2(flat, count, seed=seed, minit="++")
    middles = middles[np.isfinite(middles).all(1)]
    return np.unique(cKDTree(flat).query(middles)[1])


def bound(skeleton, first, u, links, second=None, share=None):
    """Joints and weights, four for each vertex: of the chain that begins at the joint "first", and of a second one."""
    dense = shares(u, links)
    head = np.full(len(u), skeleton.named["head"])
    joints, weights = [head], [dense[:, 0]]
    share = np.zeros(len(u)) if second is None else share
    for chain, part in ((first, 1 - share), (first if second is None else second, share)):
        strongest = np.argsort(-dense[:, 1:], 1)[:, :2]
        for k in range(2):
            joints.append(chain + strongest[:, k])
            weights.append(np.take_along_axis(dense[:, 1:], strongest[:, k : k + 1], 1)[:, 0] * part)
    joints, weights = np.stack(joints, 1), np.stack(weights, 1)
    order = np.argsort(-weights, 1)[:, :4]
    return np.take_along_axis(joints, order, 1), np.take_along_axis(weights, order, 1)


def along(skeleton, number, pos, links):
    """Hangs one chain down the middle of what hangs as one, a braid or a ponytail, and gives its joints and weights."""
    top, end = np.quantile(pos[:, 1], [0.998, 0.002])
    heights = np.linspace(top, end, links)
    half = (top - end) / (links - 1) / 2
    middles = [pos[np.abs(pos[:, 1] - at) < half].mean(0) for at in heights]
    middles = np.array([[m[0], at, m[2]] for m, at in zip(middles, heights)])
    first = skeleton.hang(number, middles)
    return bound(skeleton, first, np.interp(-pos[:, 1], -heights, range(links)), links)
