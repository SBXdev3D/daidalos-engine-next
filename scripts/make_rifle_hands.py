#!/usr/bin/env python3
"""Puts the pistol's hands on the bolt-action rifle (ADR-0237).

    python scripts/make_rifle_hands.py

Writes bolt_action_rifle_7_62_hands.gltf beside the rifle: the rifle's parts, the arms of pistol_9mm_hands.gltf
(ADR-0178) with their materials, its magazine as a part of its own, and the clips fire (the bolt worked), reload (the
magazine changed), reload_empty (and the bolt worked), draw, finger_trigger and finger_pull. Needs numpy and scipy, and no Blender.

Nothing is posed by eye. The rifle becomes a field of distances to its surface; a hand is laid near what it holds, and
least squares seat it: its pads on the surface, its flesh no deeper than flesh gives, its joints within what joints do.
The arms follow by two bones from shoulders under the eyes. The rifle's space has the barrel along +X, up +Y and the
right +Z. O is where the manor holds it (kRifleHandsOffset in FirstPerson.cpp): the clips are made for that place.

Both models of hands have her new gloves and skin since ADR-0244, and are in her folder. This made the clips that they
still have, on the arms of ADR-0178: to run it, take pistol_9mm_hands.* and its arms' textures as they were from the
commit before, and carry the clips over.
"""

import copy
import json
import os
from pathlib import Path

import numpy as np
from scipy import ndimage as nd
from scipy import sparse as sp
from scipy.ndimage import map_coordinates
from scipy.optimize import least_squares
from scipy.sparse.csgraph import connected_components
from scipy.spatial import cKDTree

CT = {5120: "i1", 5121: "u1", 5122: "<i2", 5123: "<u2", 5125: "<u4", 5126: "<f4"}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class G:
    def __init__(s, p):
        s.p = p
        s.j = json.load(open(p))
        # Its buffers lie beside it: only their names are read, never a path out of there.
        s.b = [(Path(p).parent / os.path.basename(b["uri"])).read_bytes() for b in s.j["buffers"]]

    def acc(s, i):
        a = s.j["accessors"][i]
        v = s.j["bufferViews"][a["bufferView"]]
        n = NC[a["type"]]
        d = np.dtype(CT[a["componentType"]])
        o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        st = v.get("byteStride", 0) or n * d.itemsize
        b = s.b[v["buffer"]]
        x = np.lib.stride_tricks.as_strided(
            np.frombuffer(b, d, offset=o, count=((a["count"] - 1) * st + n * d.itemsize) // d.itemsize),
            (a["count"], n),
            (st, d.itemsize),
        ).copy()
        if a.get("normalized"):
            x = x.astype(float) / np.iinfo(d).max
        return x


from scipy.spatial.transform import Rotation as Ro

ROOT_DIR = Path(__file__).resolve().parent.parent
A = str(ROOT_DIR / "assets/Shared") + "/"
P = G(A + "Weapons/pistol_9mm/pistol_9mm_hands.gltf")
RI = G(A + "Props/bolt_action_rifle_7_62/bolt_action_rifle_7_62.gltf")


def M(t=(0, 0, 0), q=(0, 0, 0, 1)):
    m = np.eye(4)
    m[:3, :3] = Ro.from_quat(q).as_matrix()
    m[:3, 3] = t
    return m


N = P.j["nodes"]
name = {n["name"]: i for i, n in enumerate(N)}
par = {c: i for i, n in enumerate(N) for c in n.get("children", [])}
SK = P.j["skins"][0]
JN = [N[i]["name"] for i in SK["joints"]]
IB = P.acc(SK["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1).astype(float)
ARMS0 = M(N[name["arms"]]["translation"], N[name["arms"]]["rotation"])
REST = {
    n["name"]: (np.array(n["translation"], float), np.array(n["rotation"], float))
    for n in N
    if n["name"] in JN
}
PAR = {b: (N[par[name[b]]]["name"]) for b in JN}
ORDER = sorted(
    JN, key=lambda b: len((lambda f: f(f, b))(lambda f, b: [b] + (f(f, PAR[b]) if b in PAR else [])))
)
KIDS = {b: [c for c in JN if PAR[c] == b] for b in JN}


def fk(rot, root):
    w = {"arms": root}
    for b in ORDER:
        w[b] = w[PAR[b]] @ M(REST[b][0], rot.get(b, REST[b][1]))
    return w


MESH = []
for mi in (6, 7):
    q = P.j["meshes"][mi]["primitives"][0]
    a = q["attributes"]
    MESH.append(
        dict(
            v=P.acc(a["POSITION"]).astype(float),
            n=P.acc(a["NORMAL"]).astype(float),
            j=P.acc(a["JOINTS_0"]).astype(int),
            w=P.acc(a["WEIGHTS_0"]).astype(float),
            f=P.acc(q["indices"]).reshape(-1, 3).astype(int),
        )
    )


def skin(w, m, sel=slice(None)):
    X = np.stack([w[b] for b in JN]) @ IB
    v = np.c_[m["v"][sel], np.ones(len(m["v"][sel]))]
    T = X[m["j"][sel]]
    return np.einsum("nk,nkij,nj->ni", m["w"][sel], T[:, :, :3, :], v)


def rifle(parts=range(5), move={}):
    out = []
    for i in parts:
        n = RI.j["nodes"][i]
        T = move.get(i, np.eye(4)) @ M(n["translation"], n.get("rotation", (0, 0, 0, 1)))
        for q in RI.j["meshes"][n["mesh"]]["primitives"]:
            v = RI.acc(q["attributes"]["POSITION"]).astype(float)
            out.append((i, (v @ T[:3, :3].T) + T[:3, 3], RI.acc(q["indices"]).reshape(-1, 3).astype(int)))
    return out


PO = np.array([0.083, -0.092, -0.34])
CAM = lambda p, o: np.stack([p[..., 2], p[..., 1], -p[..., 0]], -1) + o


def UNCAM(c, o):
    d = np.asarray(c) - o
    return np.stack([-d[..., 2], d[..., 1], d[..., 0]], -1)


LO = np.array([-0.5, -0.13, -0.07])
HI = np.array([0.3, 0.12, 0.07])
H = 0.002


def build(parts):
    rng = np.random.default_rng(1)
    pts = []
    for i, v, f in rifle(parts):
        t = v[f]
        ar = 0.5 * np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)
        n = np.maximum((ar / (0.0011**2) * 2.5).astype(int), 3)
        k = np.repeat(np.arange(len(f)), n)
        r = rng.random((len(k), 2))
        fl = r.sum(1) > 1
        r[fl] = 1 - r[fl]
        tt = t[k]
        pts.append(tt[:, 0] + r[:, :1] * (tt[:, 1] - tt[:, 0]) + r[:, 1:] * (tt[:, 2] - tt[:, 0]))
    pts = np.concatenate(pts)
    pts = pts[((pts > LO - 0.02) & (pts < HI + 0.02)).all(1)]
    s = np.ceil((HI - LO) / H).astype(int) + 1
    g = np.stack(np.meshgrid(*[LO[a] + np.arange(s[a]) * H for a in range(3)], indexing="ij"), -1)
    occ = np.zeros(s, bool)
    ix = np.round((pts - LO) / H).astype(int)
    ix = ix[((ix >= 0) & (ix < s)).all(1)]
    occ[tuple(ix.T)] = 1
    d = nd.distance_transform_edt(~occ, sampling=H)
    nr = d < 0.005
    d[nr] = cKDTree(pts).query(g[nr], eps=0.05)[0]
    out = nd.label(d > 0.0022)[0]
    o = out == out[2, 2, 2]
    o = nd.binary_dilation(o, iterations=1) & (d > 0.0002)
    return np.where(o, d, -d).astype("f4")


SD = {"body": build([1, 2, 4]), "all": build([0, 1, 2, 3, 4])}


def sdf(p, g="body"):
    return map_coordinates(SD[g], ((p - LO) / H).T, order=1, mode="nearest")


BIND = {b: np.linalg.inv(IB[i]) for i, b in enumerate(JN)}
BL = {b: (np.linalg.inv(BIND[PAR[b]]) @ BIND[b] if PAR[b] in BIND else BIND[b]) for b in JN}
# The bind pose is the pistol's hold: the second and third joints start straight, and bend about their own axis.
for b in JN:
    if "_02_" in b or "_03_" in b:
        if not b.startswith("thumb"):
            BL[b][:3, :3] = np.eye(3)


def bones(s):
    return [b for b in JN if b.endswith("_" + s) and not b.startswith(("clav", "upper", "lower"))]


class Hand:
    def __init__(h, s, n=1500):
        h.s = s
        h.b = bones(s)
        V = []
        rng = np.random.default_rng(2)
        vs = []
        for m in MESH:
            dom = m["j"][np.arange(len(m["j"])), m["w"].argmax(1)]
            ok = np.isin(dom, [JN.index(b) for b in h.b])
            idx = np.nonzero(ok)[0]
            vs.append((m, idx, dom[idx]))
        tot = sum(len(i) for _, i, _ in vs)
        v = []
        j = []
        w = []
        d0 = []
        for m, i, d in vs:
            k = rng.permutation(len(i))[: int(n * len(i) / tot)]
            i = i[k]
            v.append(m["v"][i])
            j.append(m["j"][i])
            w.append(m["w"][i])
            d0.append(d[k])
        h.v = np.concatenate(v)
        h.v = np.c_[h.v, np.ones(len(h.v))]
        h.j = np.concatenate(j)
        h.w = np.concatenate(w)
        h.d = np.concatenate(d0)
        J = [JN.index(b) for b in h.b]
        mp = np.full(len(JN), J.index(JN.index("hand_" + s)))
        mp[J] = np.arange(len(J))
        h.j = mp[h.j]
        h.dn = np.array([JN[k] for k in h.d])
        h.IB = IB[J]
        h.loc = np.einsum("nij,nj->ni", np.stack([IB[k] for k in h.d]), h.v)[:, :3]
        h.pads = {}
        for b in h.b:
            k = np.nonzero(h.dn == b)[0]
            if len(k) < 4:
                continue
            z = h.loc[k, 2]
            h.pads[b] = k[z > np.quantile(z, 0.7)]

    def world(h, root, fl):
        w = {"hand_" + h.s: root}
        for b in [x for x in ORDER if x in h.b and x != "hand_" + h.s]:
            m = BL[b].copy()
            if b in fl:
                m[:3, :3] = m[:3, :3] @ Ro.from_rotvec(fl[b]).as_matrix()
            w[b] = w[PAR[b]] @ m
        return w

    def cloud(h, w):
        X = np.stack([w[b] for b in h.b]) @ h.IB
        T = np.einsum("nk,nkij->nij", h.w, X[h.j])
        return np.einsum("nij,nj->ni", T, h.v)[:, :3]


def flex(h, x, fs, thumb=None):
    fl = {}
    s = h.s
    for n, f in enumerate(fs):
        a, sp, b, t = x[4 * n : 4 * n + 4]
        fl[f"{f}_01_{s}"] = np.array([a, 0, sp])
        fl[f"{f}_02_{s}"] = np.array([b, 0, 0])
        fl[f"{f}_03_{s}"] = np.array([b * t, 0, 0])
    if thumb is not None:
        fl[f"thumb_01_{s}"] = np.array(thumb[:3])
        fl[f"thumb_02_{s}"] = np.array([thumb[3], 0, 0])
        fl[f"thumb_03_{s}"] = np.array([thumb[4], 0, 0])
    return fl


def right_hold():
    h = Hand("r", 700)
    w = fk({}, ARMS0)
    H0 = w["hand_r"]

    def Rz(a):
        return M((0, 0, 0), Ro.from_euler("z", a, degrees=True).as_quat())

    def init(a, at=(-0.292, -0.008, 0)):
        return M(at) @ Rz(a) @ M((-0.058, 0.01, 0)) @ H0

    fs = ["middle", "ring", "pinky"]
    palm = h.pads["hand_r"]
    soft = np.where(h.dn == "thumb_01_r", 0.006, np.where(h.dn == "hand_r", 0.004, 0.0025))
    # the index: laid along the wood, over the guard
    P0 = np.array([0.1, 0, 1.0, 0.6, 0.1, 0, 1.0, 0.6, 0.15, 0, 1.0, 0.6, -0.1, 0, 0.3, 0.5])
    T0 = np.zeros(5)
    FA = np.array([0.72, 0.52, -0.46])
    FA /= np.linalg.norm(FA)

    def unpack(x, X0):
        R = X0.copy()
        R[:3, :3] = Ro.from_rotvec(x[3:6]).as_matrix() @ R[:3, :3]
        R[:3, 3] = X0[:3, 3] + x[:3] * 0.1
        fl = flex(h, x[6:22], fs + ["index"], x[22:27])
        return R, fl

    def res(x, X0, full=False):
        R, fl = unpack(x, X0)
        W = h.world(R, fl)
        c = h.cloud(W)
        d = sdf(c)
        r = [np.minimum(0, d + soft) * 250]
        for b in [
            "middle_02_r",
            "middle_03_r",
            "ring_02_r",
            "ring_03_r",
            "pinky_02_r",
            "pinky_03_r",
            "middle_01_r",
            "ring_01_r",
            "thumb_02_r",
            "thumb_03_r",
            "index_03_r",
            "index_02_r",
            "pinky_01_r",
        ]:
            k = h.pads[b]
            r.append(
                [
                    90
                    * (np.sort(d[k])[: max(3, len(k) // 3)].mean() + 0.0005)
                    * (0.5 if "01" in b or "index" in b else 1)
                ]
            )
        r.append([60 * (np.sort(d[palm])[: len(palm) // 2].mean() + 0.001)])
        # the finger that waits: on the right side, above the guard, pointing ahead
        tip = W["index_03_r"] @ np.array([0, 0.02, 0, 1])
        r.append([25 * (tip[0] + 0.262), 25 * (tip[1] - 0.004), 40 * min(0, tip[2] - 0.017)])
        # the others go under it and up its left side
        for b in ("middle_03_r", "ring_03_r", "pinky_03_r"):
            q = W[b] @ np.array([0, 0.015, 0, 1])
            r.append([35 * max(0, q[2] + (0.004 if b[0] == "p" else 0.011))])
        q = c[np.isin(h.dn, ["middle_01_r", "middle_02_r", "middle_03_r"])]
        r.append(60 * np.maximum(0, q[:, 0] + 0.306) * (q[:, 1] < -0.012))
        # the wrist bends no more than it can, from a forearm that comes from behind, below and the right
        r.append([3 * max(0, np.arccos(np.clip(R[:3, 1] @ FA, -1, 1)) - 0.55)])
        # the thumb over the top, to the left and ahead
        tt = W["thumb_03_r"] @ np.array([0, 0.02, 0, 1])
        r.append([10 * max(0, tt[2] + 0.004), 10 * min(0, tt[0] + 0.40)])
        r.append((x[6:22] - P0) * np.tile([0.12, 0.6, 0.12, 0.25], 4))
        r.append((x[22:27] - T0) * 0.25)
        r.append(x[3:6] * 0.25)
        for n in range(4):
            r.append(
                [
                    4 * min(0, x[6 + 4 * n] + 0.6),
                    4 * min(0, x[8 + 4 * n]),
                    4 * max(0, x[6 + 4 * n] - 1.6),
                    4 * max(0, x[8 + 4 * n] - 1.75),
                    4 * min(0, x[9 + 4 * n] - 0.3),
                    4 * max(0, x[9 + 4 * n] - 0.8),
                ]
            )
        return np.concatenate([np.ravel(a) for a in r])

    best = None
    for a in (-10, -25, -40, -55):
        X0 = init(a)
        s = least_squares(
            res, np.r_[np.zeros(6), P0, T0], args=(X0,), max_nfev=60, x_scale=1.0, diff_step=1e-3
        )
        R, fl = unpack(s.x, X0)
        d = sdf(h.cloud(h.world(R, fl)))
        print(
            a,
            "cost",
            s.cost.round(2),
            "deepest mm",
            {
                b: round(-1000 * d[h.dn == b].min(), 1)
                for b in h.b
                if (h.dn == b).any() and d[h.dn == b].min() < -0.001
            },
            "move",
            (s.x[:3] * 100).round(),
            (np.degrees(s.x[3:6])).round(),
            "f",
            np.degrees(s.x[6:27]).round(),
            flush=True,
        )
        if best is None or s.cost < best[0]:
            best = (s.cost, R, fl, a)
    return h, best[1], best[2]


def left_hold():
    h = Hand("l", 800)
    fs = ["index", "middle", "ring", "pinky"]
    palm = h.pads["hand_l"]
    soft = np.where(h.dn == "thumb_01_l", 0.005, np.where(h.dn == "hand_l", 0.004, 0.0025))
    P0 = np.array([-0.2, 0, 0.6, 0.6] * 4)
    T0 = np.zeros(5)
    FA = np.array([0.80, 0.52, 0.30])
    FA /= np.linalg.norm(FA)

    def init(x0, ang):
        Y = np.array([np.cos(ang), 0.15, np.sin(ang)])
        Y /= np.linalg.norm(Y)
        Z = np.array([0, 1, 0.0]) - Y * Y[1]
        Z /= np.linalg.norm(Z)
        R = np.eye(4)
        R[:3, :3] = np.c_[np.cross(Y, Z), Y, Z]
        R[:3, 3] = np.array([x0, 0.006, 0]) - 0.075 * Y - 0.03 * Z
        return R

    def unpack(x, X0):
        R = X0.copy()
        R[:3, :3] = Ro.from_rotvec(x[3:6]).as_matrix() @ R[:3, :3]
        R[:3, 3] = X0[:3, 3] + x[:3] * 0.1
        return R, flex(h, x[6:22], fs, x[22:27])

    def res(x, X0, x0):
        R, fl = unpack(x, X0)
        W = h.world(R, fl)
        d = sdf(h.cloud(W))
        r = [np.minimum(0, d + soft) * 250]
        for b in [f"{f}_0{k}_l" for f in fs + ["thumb"] for k in (2, 3)] + [
            "index_01_l",
            "middle_01_l",
            "ring_01_l",
        ]:
            k = h.pads[b]
            r.append(
                [90 * (np.sort(d[k])[: max(3, len(k) // 3)].mean() + 0.0005) * (0.5 if "01" in b else 1)]
            )
        r.append([60 * (np.sort(d[palm])[: len(palm) // 2].mean() + 0.001)])
        c = W["middle_01_l"][:3, 3]
        r.append([15 * (c[0] - x0 - 0.02)])
        for b in ("index_03_l", "middle_03_l", "ring_03_l", "pinky_03_l"):
            q = W[b] @ np.array([0, 0.012, 0, 1])
            r.append([35 * min(0, q[2] - 0.012), 25 * min(0, q[1] - 0.03)])
        q = W["thumb_03_l"] @ np.array([0, 0.015, 0, 1])
        r.append([35 * max(0, q[2] + 0.012), 25 * min(0, q[1] - 0.035), 10 * min(0, q[0] - c[0] + 0.02)])
        r.append([3 * max(0, np.arccos(np.clip(R[:3, 1] @ FA, -1, 1)) - 0.6)])
        r.append((x[6:22] - P0) * np.tile([0.12, 0.8, 0.12, 0.25], 4))
        r.append((x[22:27] - T0) * 0.2)
        r.append(x[3:6] * 0.2)
        for n in range(4):
            r.append(
                [
                    4 * min(0, x[6 + 4 * n] + 1.0),
                    4 * min(0, x[8 + 4 * n]),
                    4 * max(0, x[6 + 4 * n] - 0.8),
                    4 * max(0, x[8 + 4 * n] - 1.75),
                    4 * min(0, x[9 + 4 * n] - 0.3),
                    4 * max(0, x[9 + 4 * n] - 0.8),
                ]
            )
        return np.concatenate([np.ravel(a) for a in r])

    best = None
    for a in (0.35, 0.7, 1.05, 1.4):
        X0 = init(-0.02, a)
        s = least_squares(res, np.r_[np.zeros(6), P0, T0], args=(X0, -0.02), max_nfev=60, diff_step=1e-3)
        R, fl = unpack(s.x, X0)
        d = sdf(h.cloud(h.world(R, fl)))
        print(
            a,
            "cost",
            s.cost.round(2),
            "deepest",
            {b: float(round(-1000 * d[h.dn == b].min(), 1)) for b in h.b if d[h.dn == b].min() < -0.001},
            "f",
            np.degrees(s.x[6:27]).round().tolist(),
            flush=True,
        )
        if best is None or s.cost < best[0]:
            best = (s.cost, R, fl)
    return best[1:]


def first_finger(h, R, fl):
    ii = np.isin(h.dn, ["index_01_r", "index_02_r", "index_03_r"])
    out = {"hold": (R, fl)}
    for nm, tx in (("trigger", -0.280), ("pull", -0.2845)):

        def rr(x):
            f = dict(fl)
            f["index_01_r"] = np.array([x[0], x[3], x[1]])
            f["index_02_r"] = np.array([x[2], 0, 0])
            f["index_03_r"] = np.array([x[2] * x[4], 0, 0])
            W = h.world(R, f)
            c = h.cloud(W)[ii]
            d = sdf(c)
            r = [np.minimum(0, d + 0.0015) * 200]
            q = W["index_03_r"] @ np.array([0, 0.012, 0.006, 1])
            r.append(60 * (q[:3] - np.array([tx + 0.002, -0.016, 0.001])))
            r.append(
                (x - np.array([0.1, 0, 0.7, 0, 0.5]))
                * (np.array([0.08, 0.2, 0.08, 0.2, 0.3]) if nm != "pull" else 0.02)
            )
            return np.concatenate([np.ravel(a) for a in r]), f, d, q

        best = min(
            (
                least_squares(lambda x: rr(x)[0], s, max_nfev=80, diff_step=1e-3)
                for s in (
                    [x0]
                    if nm == "pull"
                    else [[0.1, 0, 0.7, 0, 0.5], [0.6, -0.2, 0.5, 0, 0.5], [0.3, 0.2, 1.0, 0, 0.5]]
                )
            ),
            key=lambda s: s.cost,
        )
        _, f, d, q = rr(best.x)
        print(
            nm,
            best.cost,
            np.degrees(best.x[:4]).round(),
            best.x[4],
            "tip",
            q.round(3),
            "deep",
            -1000 * d.min(),
        )
        out[nm] = (R, f)
        x0 = best.x
    return out


# where the rifle is held at the hip with hands, in the eye's space, and her shoulders there: the left one ahead
O = np.array([0.115, -0.165, -0.40])


def shoulders(o=O, yaw=24, at=(-0.02, -0.02, 0.03)):
    """the root of the arms, in the rifle's space: hers under the pistol, turned as one stands with a rifle"""
    C = np.eye(4)
    C[:3, :3] = np.array([[0, 0, 1], [0, 1, 0], [-1, 0, 0.0]])
    Cp = C.copy()
    Cp[:3, 3] = PO
    Cr = C.copy()
    Cr[:3, 3] = o
    root = Cp @ ARMS0
    p = np.eye(4)
    p[:3, 3] = [0, 0, 0.1]
    q = np.eye(4)
    q[:3, :3] = Ro.from_euler("y", -yaw, degrees=True).as_matrix()
    T = np.eye(4)
    T[:3, 3] = at
    return np.linalg.inv(Cr) @ T @ p @ q @ np.linalg.inv(p) @ root


L1 = np.linalg.norm(REST["lowerarm_r"][0])
L2 = np.linalg.norm(REST["hand_r"][0])


def arm(s, root, hand, pole):
    """two bones to the wrist, the elbow towards the pole (rifle's space); the forearm takes most of the hand's turn"""
    w = fk({}, root)
    cl = w["clavicle_" + s]
    S = w["upperarm_" + s][:3, 3]
    T = hand[:3, 3]
    d = T - S
    D = np.linalg.norm(d)
    short = max(0, D - (L1 + L2) * 0.985)
    d /= D
    if short:  # the shoulder comes with it
        S = S + d * short
        D -= short
    a = (L1 * L1 - L2 * L2 + D * D) / (2 * D)
    hh = np.sqrt(max(0, L1 * L1 - a * a))
    p = np.asarray(pole, float)
    p = p - d * (p @ d)
    p /= np.linalg.norm(p)
    E = S + d * a + p * hh

    def frame(y, ref):
        y = y / np.linalg.norm(y)
        x = ref - y * (ref @ y)
        x /= np.linalg.norm(x)
        return np.c_[x, y, np.cross(x, y)]

    up = w["upperarm_" + s]
    lo = w["lowerarm_" + s]
    # the hinge: the same side of each bone as in the bind
    B = BIND
    hinge = np.cross(B["lowerarm_" + s][:3, 1], B["upperarm_" + s][:3, 1])
    hinge /= np.linalg.norm(hinge)

    def bone(b, y, n):
        f0 = frame(B[b][:3, 1], hinge)
        f1 = frame(y, n)
        return f1 @ f0.T @ B[b][:3, :3]

    n = np.cross(T - E, E - S)
    n /= np.linalg.norm(n)
    U = np.eye(4)
    U[:3, :3] = bone("upperarm_" + s, E - S, n)
    U[:3, 3] = S
    Lo = np.eye(4)
    Lo[:3, :3] = bone("lowerarm_" + s, T - E, n)
    Lo[:3, 3] = E
    # what the hand turns about the forearm beyond the bind's
    rel = np.linalg.inv(Lo[:3, :3]) @ hand[:3, :3] @ np.linalg.inv(BL["hand_" + s][:3, :3])
    q = Ro.from_matrix(rel).as_quat()
    tw = 2 * np.arctan2(q[1], q[3])
    tw = (tw + np.pi) % (2 * np.pi) - np.pi
    Lo[:3, :3] = Lo[:3, :3] @ Ro.from_euler("y", tw * 0.75).as_matrix()
    U[:3, :3] = U[:3, :3] @ Ro.from_euler("y", tw * 0.12).as_matrix()
    v = np.linalg.inv(Lo[:3, :3]) @ hand[:3, :3] @ np.linalg.inv(BL["hand_" + s][:3, :3])
    return (
        U,
        Lo,
        dict(
            short=round(short * 100, 1),
            twist=round(float(np.degrees(tw))),
            wrist=round(float(np.degrees(Ro.from_matrix(v).magnitude()))),
            elbow=round(float(np.degrees(np.arccos(((S - E) @ (T - E)) / L1 / L2)))),
        ),
    )


HR, HL = Hand("r", 30), Hand("l", 30)


def body(R, L, root, pr=(-0.35, -1, 0.75), pl=(-0.1, -1, -0.35), info=False):
    w = fk({}, root)
    inf = {}
    for h, x, p in ((HR, R, pr), (HL, L, pl)):
        U, Lo, i = arm(h.s, root, x[0], p)
        inf[h.s] = i
        w["upperarm_" + h.s] = U
        w["lowerarm_" + h.s] = Lo
        w.update(h.world(*x))
    return (w, inf) if info else w


def grips():
    B = [v for i, v, f in rifle([3])][0]
    kn = B[B[:, 2] > 0.029]
    KN = (kn.min(0) + kn.max(0)) / 2
    KR = (kn.max(0) - kn.min(0)).max() / 2
    AX = np.array([-0.237, 0.051, 0])
    HD = {s: Hand(s, 900) for s in "rl"}
    fs = ["index", "middle", "ring", "pinky"]

    def grasp(
        Y,
        Z,
        at,
        targets,
        P0,
        T0,
        extra=None,
        grid="all",
        lim=(0.75, 0.4, -0.5),
        wr=1,
        rot=0.3,
        touch=(),
        keep=(0.25, 0.8, 0.25, 0.3),
        start=None,
        cost=False,
        s="r",
        on=None,
        pos=0,
        near=None,
    ):
        """targets: bone -> (point its pad is to touch, weight); extra: distance to what else is held; touch: bones -> weight
        whose pads are to lie on the surface, wherever"""
        h = HD[s]
        sf = np.where(h.dn == "hand_" + s, 0.004, 0.002)
        Y = np.array(Y, float)
        Y /= np.linalg.norm(Y)
        Z = np.array(Z, float)
        Z -= Y * (Z @ Y)
        Z /= np.linalg.norm(Z)
        X0 = np.eye(4)
        X0[:3, :3] = np.c_[np.cross(Y, Z), Y, Z]
        X0[:3, 3] = np.array(at) - 0.12 * Y - 0.03 * Z
        if start is not None:
            X0 = start.copy()
        lim = np.array(lim) / np.linalg.norm(lim)

        def un(x):
            R = X0.copy()
            R[:3, :3] = Ro.from_rotvec(x[3:6]).as_matrix() @ R[:3, :3]
            R[:3, 3] = X0[:3, 3] + x[:3] * 0.1
            return R, flex(h, x[6:22], fs, x[22:27])

        P0 = np.array(P0, float)
        T0 = np.array(T0, float)

        def res(x, full=False):
            R, fl = un(x)
            W = h.world(R, fl)
            c = h.cloud(W)
            d = sdf(c, grid) if grid else np.full(len(c), 0.05)
            if extra is not None:
                d = np.minimum(d, extra(c))
            r = [np.minimum(0, d + sf) * 220]
            if near is not None:  # the thumb's own side of what it closes on
                k = (h.dn == "thumb_02_" + s) | (h.dn == "thumb_03_" + s)
                r.append(150 * np.maximum(0, c[k, 2] - near))
                k = h.dn == "index_02_" + s
                r.append(150 * np.maximum(0, -0.1605 - c[k, 0]))  # and the first finger before its front edge
            for b, (p, k) in targets.items():
                r.append(70 * k * (c[h.pads[b]].mean(0) - np.asarray(p)))
            for b in touch:
                k = h.pads[b]
                r.append(
                    [
                        touch[b]
                        * 60
                        * (np.sort((on(c[k]) if on else d[k]))[: max(3, len(k) // 2)].mean() + 0.0005)
                    ]
                )
            r += [
                (x[6:22] - P0) * np.tile(keep, 4),
                (x[22:27] - T0) * 0.3,
                x[3:6] * rot,
                x[:3] * pos,
                [2.5 * wr * max(0, np.arccos(np.clip(R[:3, 1] @ lim, -1, 1)) - 0.7)],
            ]
            q = x[6:22].reshape(4, 4)
            r.append(((q[1:, [0, 2]] - q[:-1, [0, 2]]) * 0.35).ravel())  # neighbours bend alike
            for n in range(4):
                r.append(
                    [
                        4 * min(0, x[6 + 4 * n] + 0.5),
                        4 * min(0, x[8 + 4 * n] - 0.1),
                        4 * max(0, x[6 + 4 * n] - 1.3),
                        4 * max(0, x[8 + 4 * n] - 1.75),
                        4 * min(0, x[9 + 4 * n] - 0.25),
                        4 * max(0, x[9 + 4 * n] - 0.8),
                    ]
                )
            r.append(6 * np.maximum(0, abs(x[22:27]) - [0.6, 0.6, 0.6, 0.7, 0.5]))
            r.append(8 * np.minimum(0, x[25:27] - [0.05, 0.08]))  # a thumb does not bend back
            return (R, fl, d, W) if full else np.concatenate([np.ravel(a) for a in r])

        o = least_squares(res, np.r_[np.zeros(6), P0, T0], max_nfev=90, diff_step=1e-3)
        R, fl, d, W = res(o.x, True)
        c = h.cloud(W)
        print(
            "cost",
            round(o.cost, 2),
            "wrist",
            round(float(np.degrees(np.arccos(R[:3, 1] @ lim)))),
            "deep",
            {b: float(round(-1000 * d[h.dn == b].min(), 1)) for b in h.b if d[h.dn == b].min() < -0.0025},
            "miss",
            {
                b[:-5]: float(round(1000 * np.linalg.norm(c[h.pads[b]].mean(0) - p), 1))
                for b, (p, k) in targets.items()
            },
            "f",
            np.degrees(o.x[6:27]).round().astype(int).tolist(),
            flush=True,
        )
        return (R, fl, o.cost) if cost else (R, fl)

    curl = [0.1, 0, 0.8, 0.6, 0.2, 0, 1.0, 0.6, 0.3, 0, 1.1, 0.6, 0.3, 0, 1.1, 0.6]
    G = {}
    G["bolt"] = grasp(
        (0.55, 0.1, -0.75),
        (-0.35, 0.75, 0.0),
        KN,
        {
            "index_02_r": (KN + [0.002, -KR, 0.0], 1),
            "middle_02_r": (KN + [-0.016, -KR, 0.002], 0.5),
            "thumb_03_r": (KN + [-0.004, KR, 0.002], 1),
        },
        curl,
        [0.1, 0, 0, 0.2, 0.2],
    )
    # The bolt goes home under the heel of the thumb, behind the knob, the first finger still at its side.
    G["push"] = grasp(
        (0.55, 0.1, -0.75),
        (-0.35, 0.75, 0.0),
        KN,
        {
            "thumb_03_r": (KN + [-KR * 0.9, KR * 0.4, 0.002], 1.2),
            "index_02_r": (KN + [0.004, -KR * 0.8, 0.005], 0.5),
        },
        [0.0, 0, 0.6, 0.5, 0.15, 0, 0.7, 0.5, 0.3, 0, 0.8, 0.5, 0.35, 0, 0.9, 0.5],
        [0.1, 0, 0, 0.1, 0.1],
        start=G["bolt"][0],
        rot=0.6,
    )
    # The magazine by its bottom, across the inside of the left hand, as one holds a short one: the first bones of the
    # four fingers under its floor, the rest of them hooked up its far side, the thumb clamped along its near one.
    MG = np.array([-0.201, -0.024, 0])

    def slab(p):
        q = np.abs(p - [-0.201, -0.015, 0]) - [0.040, 0.026, 0.009]
        return np.linalg.norm(np.maximum(q, 0), axis=1) + np.minimum(q.max(1), 0)

    tg = dict(
        hand_l=1.6,
        index_02_l=0.6,
        middle_02_l=0.4,
        index_03_l=0.8,
        middle_03_l=1,
        ring_03_l=1,
        pinky_03_l=0.6,
        thumb_03_l=1.4,
        thumb_02_l=0.6,
    )

    def tryit(a):
        Y, back, th, xc = a
        Y = np.array(Y, float)
        Y /= np.linalg.norm(Y)
        Z = np.array([0, 1, -0.25])
        Z -= Y * (Z @ Y)
        Z /= np.linalg.norm(Z)
        X0 = np.eye(4)
        X0[:3, :3] = np.c_[np.cross(Y, Z), Y, Z]
        X0[:3, 3] = [xc, -0.041, 0] - Y * back - Z * 0.026
        hold = {
            "thumb_03_l": ((-0.196 + xc + 0.201, -0.017, -0.0095), 0.8),
            "index_03_l": ((-0.166 + (xc + 0.201) * 0.4, -0.010, 0.0095), 0.6),
            "middle_03_l": ((-0.176 + xc + 0.201, -0.018, 0.0095), 0.7),
            "ring_03_l": ((-0.192 + xc + 0.201, -0.024, 0.0095), 0.6),
            "pinky_03_l": ((-0.208 + xc + 0.201, -0.029, 0.0095), 0.4),
        }
        return grasp(
            Y,
            Z,
            MG,
            hold,
            [0.6, 0.05, 1.3, 0.5, 0.7, 0, 1.3, 0.5, 0.8, 0, 1.3, 0.5, 0.9, -0.03, 1.3, 0.5],
            th,
            extra=slab,
            lim=(0.6, 0.65, 0.45),
            keep=(0.3, 3, 0.3, 0.4),
            cost=True,
            s="l",
            on=slab,
            touch=tg,
            start=X0,
            rot=0.8,
            wr=0.6,
            pos=2,
            near=-0.009,
        )

    best = tryit(((0.62, 0.3, 0.72), 0.052, (0.5, -0.5, 0.5, 0.5, 0.2), -0.215))
    G["mag"] = best[:2]
    h = HD["l"]
    c = h.cloud(h.world(*G["mag"]))
    print(
        "kept",
        best[2].round(2),
        {b: round(1000 * float(np.sort(slab(c[h.pads[b]]))[:4].mean()), 1) for b in tg},
        "share of the palm on it",
        round(float((slab(c[h.pads["hand_l"]]) < 0.006).mean()), 2),
    )
    return G, KN, AX, MG


HR_, R_, F_ = right_hold()
RA = first_finger(HR_, R_, F_)
LH = left_hold()
G, KN, AX, MG = grips()
HOLD = RA["hold"]
ROOT = shoulders()


def T(v):
    m = np.eye(4)
    m[:3, 3] = v
    return m


def RX(a, seq="x"):
    m = np.eye(4)
    m[:3, :3] = Ro.from_euler(seq, a, degrees=True).as_matrix()
    return m


def ease(u):
    u = np.clip(u, 0, 1)
    return u * u * u * (10 + u * (6 * u - 15))


def ramp(t, *k):
    """k: (time, value) pairs, eased from one to the next"""
    if t <= k[0][0]:
        return np.asarray(k[0][1], float)
    for (a, x), (b, y) in zip(k, k[1:]):
        if t < b:
            return np.asarray(x, float) + (np.asarray(y, float) - np.asarray(x, float)) * ease(
                (t - a) / (b - a)
            )
    return np.asarray(k[-1][1], float)


def mix(a, b, u, arc=(0, 0, 0)):
    R = np.eye(4)
    R[:3, :3] = (
        Ro.from_matrix(a[0][:3, :3])
        * Ro.from_rotvec((Ro.from_matrix(a[0][:3, :3]).inv() * Ro.from_matrix(b[0][:3, :3])).as_rotvec() * u)
    ).as_matrix()
    R[:3, 3] = a[0][:3, 3] * (1 - u) + b[0][:3, 3] * u + np.asarray(arc) * np.sin(np.pi * u)
    # the fingers go a little before the hand, not all at once
    fl = {
        k: np.asarray(a[1].get(k, np.zeros(3))) * (1 - f) + np.asarray(b[1].get(k, np.zeros(3))) * f
        for k in a[1]
        for f in [
            ease(
                np.clip(
                    u * 1.35
                    - {"thumb": 0.05, "index": 0.0, "middle": 0.12, "ring": 0.2, "pinky": 0.28}[
                        k.split("_")[0]
                    ],
                    0,
                    1,
                )
            )
        ]
    }
    return R, fl


def moved(p, m):
    return m @ p[0], p[1]


def loose(p, k=0.68, open=0.07, thumb=(0, 0, 0)):
    """the hand about to take or just letting go: its fingers less bent, a little apart, no two alike"""
    fl = {}
    for b, v in p[1].items():
        f = b.split("_")[0]
        v = np.array(v, float)
        if f == "thumb":
            fl[b] = v * 0.8
        else:
            i = ("index", "middle", "ring", "pinky").index(f)
            w = v * (k + 0.10 * i)
            w[2] = v[2] * 0.6 + (open * (1.2 - 0.8 * i) if "_01_" in b else 0)
            fl[b] = w
    return p[0], fl


def alive(p, t, a=0.05):
    """no finger is ever quite still"""
    fl = {}
    for b, v in p[1].items():
        i = ("thumb", "index", "middle", "ring", "pinky").index(b.split("_")[0])
        v = np.array(v, float)
        v[0] += a * (0.3 + 0.25 * i) * (np.sin(5.1 * t + 1.3 * i) + 0.6 * np.sin(8.7 * t + 2.1 * i))
        fl[b] = v
    return p[0], fl


def bolt(phi, back):
    return T((-back, 0, 0)) @ T(AX) @ RX(-phi) @ T(-AX)


def onbolt(phi, back, home=0):
    k = (bolt(phi, back) @ np.r_[KN, 1])[:3]
    return moved(mix(G["bolt"], G["push"], home) if home else G["bolt"], T(k) @ RX(-0.12 * phi) @ T(-KN))


def path(t, *k):
    """k: (time, pose or a function of the time, arc on the way to it)"""
    ev = lambda p: p(t) if callable(p) else p
    if t <= k[0][0]:
        return ev(k[0][1])
    for a, b in zip(k, k[1:]):
        if t < b[0]:
            return mix(
                ev(a[1]), ev(b[1]), ease((t - a[0]) / (b[0] - a[0])), b[2] if len(b) > 2 else (0, 0, 0)
            )
    return ev(k[-1][1])


PIV = np.array([-0.58, -0.05, 0])


def body_at(shift, roll, pitch, yaw=0):
    return T(shift) @ T(PIV) @ RX(yaw, "y") @ RX(pitch, "z") @ RX(roll) @ T(-PIV)


UP, LIFT, BACK = 0, 68, 0.088
HIDE = 1e-4


def fire(t):
    kick = np.exp(-t * 11) * np.sin(min(t * 60, np.pi / 2))
    S = ((0.0, 0), (0.22, 0), (0.45, 1), (0.98, 1), (1.25, 0))
    s = float(ramp(t, *S))
    Mr = body_at(
        (0.085 * s - 0.012 * kick, -0.012 * s, -0.07 * s),
        -20 * s,
        2.0 * kick + 2.5 * s + 1.2 * float(ramp(t, (0.55, 0), (0.68, 1), (0.78, 0))),
        -3 * s,
    )
    phi = float(ramp(t, (0.40, 0), (0.53, LIFT), (0.90, LIFT), (1.02, 0)))
    b = float(ramp(t, (0.53, 0), (0.67, BACK), (0.74, BACK), (0.89, 0)))
    home = float(ramp(t, (0.67, 0), (0.75, 1), (0.90, 1), (0.98, 0.35)))
    near = lambda t: loose(moved(onbolt(phi, b), T((-0.006, 0.012, 0.018))))
    R = path(
        t,
        (0.12, HOLD),
        (0.30, near, (0, 0.0, 0.02)),
        (0.39, lambda t: onbolt(phi, b)),
        (1.02, lambda t: onbolt(phi, b, home)),
        (1.11, lambda t: loose(moved(HOLD, T((0.01, 0.01, 0.03)))), (0, 0, 0.015)),
        (1.25, HOLD),
    )
    tr = float(ramp(t, (0, 1), (0.06, 1), (0.2, 0)))
    return dict(M=Mr, bolt=bolt(phi, b), R=R, L=LH, trigger=tr)


def out_of(c):
    return UNCAM(np.array(c), O)


BELT = T(out_of((-0.20, -0.50, -0.16)) - MG) @ T(MG) @ RX(-25, "z") @ RX(20) @ T(-MG)  # at her left hip
WELL = 0.058  # how far the magazine comes down to be out of the stock


def reload(t, empty=False):
    """the magazine changed by the left hand; from an empty rifle, faster, and the bolt worked after it"""
    k = 0.80 if empty else 1.0
    w = t / k
    end = 3.0
    s = float(ramp(t, (0, 0), (0.34 * k, 1), (2.02 * k, 1), (2.02 * k + 0.36, 0)))
    tap = float(ramp(w, (1.82, 0), (1.89, 1), (2.02, 0)))
    pull = float(ramp(w, (0.45, 0), (0.54, 1), (0.74, 0)))
    q = float(ramp(t, (1.72, 0), (1.98, 1), (2.56, 1), (3.0, 0))) if empty else 0
    phi = b = home = 0.0
    if empty:
        phi = float(ramp(t, (2.00, 0), (2.12, LIFT), (2.42, LIFT), (2.52, 0)))
        b = float(ramp(t, (2.12, 0), (2.25, BACK), (2.29, BACK), (2.42, 0)))
        home = float(ramp(t, (2.25, 0), (2.30, 1), (2.42, 1), (2.49, 0.35)))
    Mr = body_at(
        (0.05 * s + 0.085 * q, 0.075 * s - 0.004 * q + 0.018 * tap - 0.016 * pull, -0.035 * s - 0.07 * q),
        34 * s - 21 * q + 2 * tap,
        13 * s + 2.5 * q + 3.2 * tap - 3.2 * pull,
        -6 * s - 3 * q,
    )
    MRi = np.linalg.inv(Mr)
    L0 = G["mag"]
    down = (
        lambda d: T((-0.10 * d, -d, 0)) @ T(MG) @ RX(-60 * d, "z") @ T(-MG)
    )  # out of the well, its front a little first

    # where the magazine is, in the rifle's space: seated, drawn out, at her belt, a full one brought up, pushed home
    def mag(t):
        w = t / k
        if w <= 0.46:
            return np.eye(4)
        rock = T(MG) @ RX(-9, "z") @ T(-MG)
        ways = (
            (0.46, down(0)),
            (0.52, down(0.010) @ rock),
            (0.62, down(WELL * 1.25) @ rock),
            (0.95, MRi @ BELT),
            (1.50, down(WELL * 1.1) @ rock),
            (1.60, down(WELL * 0.72) @ rock),
            (1.66, down(WELL * 0.72)),
            (1.76, down(0.010)),
            (1.83, down(0.012)),
            (1.88, down(0)),
        )
        for (a, x), (c, y) in zip(ways, ways[1:]):
            if w < c:
                m, _ = mix(
                    (x, {}),
                    (y, {}),
                    ease((w - a) / (c - a)),
                    (0, -0.02, -0.05) if (a, c) in ((0.62, 0.95), (0.95, 1.50)) else (0, 0, 0),
                )
                return m
        return np.eye(4)

    m = mag(t)
    squeeze = float(
        ramp(w, (0.36, 0.0), (0.44, 1), (0.60, 0.4), (1.45, 0.4), (1.60, 1), (1.90, 1), (1.98, 0))
    )
    held = lambda t: (
        moved(L0, mag(t))[0],
        {
            b: np.asarray(v, float) * (1 + (0.05 * squeeze if not b.startswith("thumb") else 0))
            for b, v in L0[1].items()
        },
    )
    reach = lambda t: loose(moved(L0, T((0.012, -0.060, -0.018))), 0.32, 0.12)
    away = lambda t: loose(moved(L0, T((0.015, -0.060, -0.018))), 0.32, 0.12)
    back = lambda t: loose(moved(LH, T((0, -0.03, -0.015))), 0.6, 0.09)
    f = 2.40 * k + (0.0 if not empty else 0.06)
    L = path(
        t,
        (0.06 * k, LH),
        (0.27 * k, reach, (0, -0.02, -0.05)),
        (0.38 * k, held),
        (1.94 * k, held),
        (2.06 * k, away),
        (f - 0.10, back, (0, -0.02, -0.02)),
        (f, LH),
    )
    R = HOLD
    if empty:
        near = lambda t: loose(moved(onbolt(phi, b), T((-0.006, 0.012, 0.018))))
        R = path(
            t,
            (1.74, HOLD),
            (1.91, near, (0, 0, 0.02)),
            (1.99, lambda t: onbolt(phi, b)),
            (2.53, lambda t: onbolt(phi, b, home)),
            (2.66, lambda t: loose(moved(HOLD, T((0.01, 0.01, 0.035)))), (0, 0, 0.02)),
            (2.84, HOLD),
        )
    # the old one goes with what is left in it; the new one's top round is seen
    return dict(
        M=Mr,
        bolt=bolt(phi, b),
        R=R,
        L=L,
        trigger=0,
        mag=m,
        rounds=m if (w > 0.98 or not empty) and 0.5 < w < 1.9 else None,
    )


def draw(t):
    away = (T(out_of((-0.12, -0.42, -0.22)) - LH[0][:3, 3]) @ LH[0], {k: v * 0.35 for k, v in LH[1].items()})
    u = float(ramp(t, (0.08, 0), (0.45, 1)))
    return dict(
        M=body_at((0, 0, 0), -14 * (1 - u), -9 * (1 - u)),
        bolt=np.eye(4),
        R=HOLD,
        L=mix(away, LH, u, (0, -0.03, -0.02)),
        trigger=0,
    )


CLIPS = {
    "fire": (fire, 1.25),
    "reload": (reload, 3.0),
    "reload_empty": (lambda t: reload(t, True), 3.0),
    "draw": (draw, 0.45),
}


def world(p):
    M = p["M"]
    return body(moved(p["R"], M), moved(p["L"], M), ROOT, p.get("pr", (-0.35, -1, 0.75)), info=True)


def magazine_faces(v, f):
    """which of the body's faces are its magazine: the pieces that hang whole between the trigger's guard and the fore-end"""
    q, inv = np.unique(np.round(v, 5), axis=0, return_inverse=True)
    F = inv.ravel()[f]
    n, l = connected_components(
        sp.coo_matrix(
            (np.ones(len(F) * 2), (np.r_[F[:, 0], F[:, 1]], np.r_[F[:, 1], F[:, 2]])), shape=(len(q),) * 2
        ),
        False,
    )
    out = np.zeros(len(f), bool)
    for k in range(n):
        p = q[l == k]
        if p[:, 0].min() > -0.243 and p[:, 0].max() < -0.159 and p[:, 1].min() < -0.03:
            out |= l[F[:, 0]] == k
    return out


def lathe(prof, c, n=16):
    v = []
    f = []
    m = len(prof)
    for k in range(n):
        a = 2 * np.pi * k / n
        for x, r in prof:
            v.append(c + np.array([x, r * np.cos(a), r * np.sin(a)]))
    for k in range(n):
        for i in range(m - 1):
            a, b = k * m + i, ((k + 1) % n) * m + i
            f += [(a, b, b + 1), (a, b + 1, a + 1)]
    return np.array(v), np.array(f)


def slab(lo, hi, B, c):
    v = np.array([[x, y, z] for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])])
    f = [
        (0, 1, 3),
        (0, 3, 2),
        (4, 6, 7),
        (4, 7, 5),
        (0, 4, 5),
        (0, 5, 1),
        (2, 3, 7),
        (2, 7, 6),
        (0, 2, 6),
        (0, 6, 4),
        (1, 5, 7),
        (1, 7, 3),
    ]
    v = v[np.array(f).ravel()]
    return c + v @ B.T, np.arange(len(v)).reshape(-1, 3)


def join(l):
    V = []
    F = []
    o = 0
    for v, f in l:
        V.append(v)
        F.append(f + o)
        o += len(v)
    return np.concatenate(V), np.concatenate(F)


CASE = [
    (-0.0385, 0),
    (-0.0385, 0.0070),
    (-0.0378, 0.0072),
    (-0.0370, 0.0072),
    (-0.0365, 0.0062),
    (-0.0355, 0.0062),
    (0.0010, 0.0058),
    (0.0060, 0.0043),
    (0.0152, 0.0043),
    (0.0152, 0.0040),
]
BUL = [(0.0150, 0.0040), (0.0230, 0.0039), (0.0300, 0.0030), (0.0355, 0.0016), (0.0385, 0)]


def cartridges(at):
    """the two rounds seen at the top of a magazine"""
    cs = [np.array(at) + [0, -0.003, 0], np.array(at) + [0, -0.0145, 0]]
    slim = lambda p: [
        (x, r * 0.78) for x, r in p
    ]  # they are to pass between the grooves pressed into its sides
    return join([lathe(slim(CASE), c) for c in cs]), join([lathe(slim(BUL), c) for c in cs])


OUT = A + "Props/bolt_action_rifle_7_62/"
NAME = "bolt_action_rifle_7_62_hands"
g = copy.deepcopy(RI.j)
blob = bytearray(RI.b[0])
BV = g["bufferViews"]
AC = g["accessors"]


def add(x, ct, ty, target=None, mm=False, norm=False):
    x = np.ascontiguousarray(x, dtype=CT[ct])
    while len(blob) % 4:
        blob.append(0)
    v = {"buffer": 0, "byteOffset": len(blob), "byteLength": x.nbytes}
    if target:
        v["target"] = target
    blob.extend(x.tobytes())
    BV.append(v)
    a = {"bufferView": len(BV) - 1, "componentType": ct, "count": len(x), "type": ty}
    if norm:
        a["normalized"] = True
    if mm:
        r = x.reshape(len(x), -1)
        a["min"] = [float(q) for q in r.min(0)]
        a["max"] = [float(q) for q in r.max(0)]
    AC.append(a)
    return len(AC) - 1


def copyacc(i, target=None):
    a = P.j["accessors"][i]
    v = P.j["bufferViews"][a["bufferView"]]
    n = NC[a["type"]]
    d = np.dtype(CT[a["componentType"]])
    st = v.get("byteStride", 0) or n * d.itemsize
    o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    x = np.lib.stride_tricks.as_strided(
        np.frombuffer(
            P.b[v["buffer"]], d, offset=o, count=((a["count"] - 1) * st + n * d.itemsize) // d.itemsize
        ),
        (a["count"], n),
        (st, d.itemsize),
    ).copy()
    return add(x, a["componentType"], a["type"], target, mm="min" in a, norm=a.get("normalized", False))


# the arms' materials, with the pistol's own textures of them
smp = len(g["samplers"])
g["samplers"].append(P.j["samplers"][0])
tex = {}


def usetex(i):
    if i not in tex:
        t = copy.deepcopy(P.j["textures"][i])
        src = t["extensions"]["KHR_texture_basisu"]["source"]
        g["images"].append(
            {"mimeType": "image/ktx2", "uri": "../../Weapons/pistol_9mm/" + P.j["images"][src]["uri"]}
        )
        t["extensions"]["KHR_texture_basisu"]["source"] = len(g["images"]) - 1
        t["sampler"] = smp
        g["textures"].append(t)
        tex[i] = len(g["textures"]) - 1
    return tex[i]


mats = {}
for mi in (6, 7):
    k = P.j["meshes"][mi]["primitives"][0]["material"]
    m = copy.deepcopy(P.j["materials"][k])
    for o in (m, m["pbrMetallicRoughness"]):
        for q in o.values():
            if isinstance(q, dict) and "index" in q:
                q["index"] = usetex(q["index"])
    g["materials"].append(m)
    mats[mi] = len(g["materials"]) - 1


def mat(n, c, r):
    g["materials"].append(
        {
            "name": n,
            "pbrMetallicRoughness": {"baseColorFactor": [*c, 1], "metallicFactor": 1.0, "roughnessFactor": r},
            "extras": {"surface": "metal"},
        }
    )
    return len(g["materials"]) - 1


brass, copper = mat("cartridge_brass", (0.80, 0.58, 0.26), 0.32), mat(
    "bullet_copper", (0.72, 0.38, 0.24), 0.35
)


def solid(name, parts):
    pr = []
    for (v, f), m in parts:
        n = np.zeros_like(v)
        fn = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
        for k in range(3):
            np.add.at(n, f[:, k], fn)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        pr.append(
            {
                "attributes": {
                    "POSITION": add(v - MG, 5126, "VEC3", 34962, True),
                    "NORMAL": add(n, 5126, "VEC3", 34962),
                    "TEXCOORD_0": add(np.zeros((len(v), 2)), 5126, "VEC2", 34962),
                },
                "indices": add(f.ravel(), 5125, "SCALAR", 34963),
                "material": m,
            }
        )
    g["meshes"].append({"name": name, "primitives": pr})
    return len(g["meshes"]) - 1


def outward(v, f, center):
    c = v[f].mean(1)
    n = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    bad = np.einsum("ij,ij->i", n, c - center(c)) < 0
    f = f.copy()
    f[bad] = f[bad][:, ::-1]
    return v, f


TOP = np.array([-0.201, 0.012, 0])
case, bul = cartridges(TOP)
cs = np.array([TOP + [0, -0.003, 0], TOP + [0, -0.0145, 0]])


def axis(c):
    k = np.linalg.norm((c[:, None, 1:] - cs[None, :, 1:]), axis=2).argmin(1)
    o = cs[k].copy()
    o[:, 0] = np.clip(c[:, 0], o[:, 0] - 0.030, o[:, 0] + 0.030)
    return o


case = outward(*case, axis)
bul = outward(*bul, axis)
NN = g["nodes"]
HID = [1e-4] * 3
# the magazine out of the body's mesh, a part of its own: the same vertices, its own faces
q = g["meshes"][NN[2]["mesh"]]["primitives"]
assert len(q) == 1
q = q[0]
bv = [(v, f) for i, v, f in rifle([2])][0]
cut = magazine_faces(*bv)
assert cut.any()
mq = dict(q, indices=add(bv[1][cut].ravel(), 5125, "SCALAR", 34963))
q["indices"] = add(bv[1][~cut].ravel(), 5125, "SCALAR", 34963)
g["meshes"].append({"name": "magazine", "primitives": [mq]})
BODY = M(NN[2].get("translation", (0, 0, 0)), NN[2].get("rotation", (0, 0, 0, 1)))


def tq(m):
    return m[:3, 3], Ro.from_matrix(m[:3, :3]).as_quat()


a, b = tq(BODY)
NN.append(
    {"name": "magazine", "mesh": len(g["meshes"]) - 1, "translation": a.tolist(), "rotation": b.tolist()}
)
NN.append(
    {
        "name": "rounds",
        "mesh": solid("rounds", [(case, brass), (bul, copper)]),
        "translation": MG.tolist(),
        "scale": HID,
    }
)
iC, iR = len(NN) - 2, len(NN) - 1
NN.append({"name": "rifle", "children": [0, 1, 2, 3, 4, iC, iR]})
iB = len(NN) - 1
base = len(NN)
ids = {}
for b in ORDER[::-1]:
    ids[b] = len(NN)
    NN.append({"name": b})
for b in ORDER:
    if KIDS[b]:
        NN[ids[b]]["children"] = [ids[c] for c in KIDS[b]]
sk = len(g.setdefault("skins", []))
ib = copyacc(SK["inverseBindMatrices"])
sm = []
for mi in (6, 7):
    q = P.j["meshes"][mi]["primitives"][0]
    g["meshes"].append(
        {
            "name": P.j["meshes"][mi]["name"],
            "primitives": [
                {
                    "attributes": {k: copyacc(v, 34962) for k, v in q["attributes"].items()},
                    "indices": copyacc(q["indices"], 34963),
                    "material": mats[mi],
                }
            ],
        }
    )
    NN.append({"name": P.j["meshes"][mi]["name"], "mesh": len(g["meshes"]) - 1, "skin": sk})
    sm.append(len(NN) - 1)
rt, rq = tq(ROOT)
NN.append(
    {
        "name": "arms",
        "children": [*sm, ids["clavicle_l"], ids["clavicle_r"]],
        "translation": rt.tolist(),
        "rotation": rq.tolist(),
    }
)
g["skins"].append(
    {"name": "arms", "joints": [ids[b] for b in JN], "inverseBindMatrices": ib, "skeleton": ids["clavicle_r"]}
)
del g["skins"][-1]["skeleton"]
g["scenes"][0]["nodes"] = [iB, len(NN) - 1]


def local(w):
    return {b: tq(np.linalg.inv(w[PAR[b]]) @ w[b]) for b in JN}


HP = dict(M=np.eye(4), bolt=np.eye(4), R=HOLD, L=LH, trigger=0)
rest = local(world(HP)[0])
for b in JN:
    NN[ids[b]].update(translation=[float(x) for x in rest[b][0]], rotation=[float(x) for x in rest[b][1]])
# the trigger, about its pin
TN = M(RI.j["nodes"][4]["translation"])
PIN = np.array([-0.290, 0.006, 0])
trig = lambda k: T(PIN) @ RX(13 * k, "z") @ T(-PIN) @ TN
BN = M(RI.j["nodes"][3]["translation"])


def write_clip(name, f, length, rate=60):
    n = int(round(length * rate)) + 1
    ts = np.linspace(0, length, n)
    tr = {}

    def put(node, path, v):
        tr.setdefault((node, path), []).append(np.asarray(v, float))

    for t in ts:
        p = f(t)
        w, _ = world(p)
        l = local(w)
        for b in JN:
            put(ids[b], "translation", l[b][0])
            put(ids[b], "rotation", l[b][1])
        for i, m in ((iB, p["M"]), (3, p["bolt"] @ BN), (4, trig(p["trigger"]))):
            a, q = tq(m)
            put(i, "translation", a)
            put(i, "rotation", q)
        g0 = p.get("mag", np.eye(4))
        a, q = tq(g0 @ BODY)
        put(iC, "translation", a)
        put(iC, "rotation", q)
        a, q = tq(g0 @ T(MG))
        put(iR, "translation", a)
        put(iR, "rotation", q)
        put(iR, "scale", [1] * 3 if p.get("rounds") is not None else HID)
    write(name, ts, tr)


def write(name, ts, tr):
    ti = add(ts[:, None], 5126, "SCALAR", mm=True)
    an = {"name": name, "samplers": [], "channels": []}
    for (node, path), v in tr.items():
        v = np.array(v)
        if path == "rotation":
            for k in range(1, len(v)):
                if v[k] @ v[k - 1] < 0:
                    v[k] = -v[k]
        r = np.array(
            NN[node].get(path, {"translation": [0, 0, 0], "rotation": [0, 0, 0, 1], "scale": [1, 1, 1]}[path])
        )
        if path == "rotation" and v[0] @ r < 0:
            v = -v
        if abs(v - r).max() < 2e-5:
            continue
        an["samplers"].append(
            {
                "input": ti,
                "output": add(v, 5126, "VEC4" if path == "rotation" else "VEC3"),
                "interpolation": "STEP" if path == "scale" else "LINEAR",
            }
        )
        an["channels"].append({"sampler": len(an["samplers"]) - 1, "target": {"node": node, "path": path}})
    g["animations"].append(an)
    print(name, len(an["channels"]), "channels", ts[-1])


g["animations"] = []
for n, (f, l) in CLIPS.items():
    write_clip(n, f, l)
IX = ["index_01_r", "index_02_r", "index_03_r"]


def finger(name, ts, ks):
    tr = {}
    for a, b, u in ks:
        fl = {k: a[1][k] * (1 - u) + b[1][k] * u for k in IX}
        for k in IX:
            tr.setdefault((ids[k], "rotation"), []).append(
                Ro.from_matrix(BL[k][:3, :3] @ Ro.from_rotvec(fl[k]).as_matrix()).as_quat()
            )
    write(name, np.array(ts), tr)


finger("finger_trigger", [0, 0.1], [(RA["trigger"], RA["pull"], 0)] * 2)
finger("finger_pull", [0, 0.06, 0.12, 0.25], [(RA["trigger"], RA["pull"], u) for u in (1, 1, 0.6, 0)])
g["asset"] = {
    "version": "2.0",
    "generator": "Daidalos make_rifle_hands.py",
    "copyright": "Rifle: Poly Haven (CC0). Arms: MakeHuman's base mesh and skin (CC0) through MPFB2, cut, gloved and textured by the project's scripts; its clips and the rounds: made for Daidalos Engine Next by its author, MIT OR Apache-2.0",
}
while len(blob) % 4:
    blob.append(0)
g["buffers"] = [{"uri": NAME + ".bin", "byteLength": len(blob)}]
open(OUT + NAME + ".bin", "wb").write(blob)
json.dump(g, open(OUT + NAME + ".gltf", "w"), separators=(",", ":"))
print(len(blob) / 1e6, "MB")
