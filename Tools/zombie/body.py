"""
LAST EXIT - zombie bodies: shape. MakeHuman's CC0 base mesh and morph targets (github.com/makehumancommunity/mpfb2, data
folder, CC0 1.0) give a clean human topology; everything that makes it a zombie is done here: the wasted shape, the sculpted
ribs, spine, collar bones and sunken belly, the clothes, the hair, and the fit to the game's zombie skeleton.
Axes: x left, y up, z forward (cm).
"""
import collections
import ctypes
import gzip
import json
import os

import numpy as np

DATA = os.environ.get("MPFB_DATA", "/home/claude/work/mpfb/mpfb2-master/src/mpfb/data")
LIB = ctypes.CDLL(os.environ.get("CNOISE", "/home/claude/work/zombie/cnoise.so"))
F = ctypes.POINTER(ctypes.c_float)


def _f(a):
    return a.ctypes.data_as(F)


def fbm(p, f, octaves=5, ridged=False, seed=1):
    p = np.ascontiguousarray(p, np.float32)
    o = np.empty(len(p), np.float32)
    LIB.fbm(_f(p), _f(o), ctypes.c_long(len(p)), ctypes.c_float(f), octaves, int(ridged), ctypes.c_uint32(seed))
    return o


def cell(p, f, seed=1):
    p = np.ascontiguousarray(p, np.float32)
    a, b = np.empty(len(p), np.float32), np.empty(len(p), np.float32)
    LIB.cell(_f(p), _f(a), _f(b), ctypes.c_long(len(p)), ctypes.c_float(f), ctypes.c_uint32(seed))
    return a, b


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def bump(x, c, w):
    return np.exp(-((x - c) / w) ** 2)


# ------------------------------------------------------------------------------------------------ base mesh

class Base:
    def __init__(self):
        v, vt, g, cur = [], [], collections.OrderedDict(), None
        for line in open(os.path.join(DATA, "3dobjs", "base.obj")):
            p = line.split()
            if not p:
                continue
            if p[0] == "v":
                v.append([float(x) for x in p[1:4]])
            elif p[0] == "vt":
                vt.append([float(x) for x in p[1:3]])
            elif p[0] == "g":
                cur = p[1]
            elif p[0] == "f":
                q = [x.split("/") for x in p[1:]]
                g.setdefault(cur, []).append(([int(a[0]) - 1 for a in q], [int(a[1]) - 1 if len(a) > 1 and a[1] else 0 for a in q]))
        self.v, self.vt, self.groups = np.array(v), np.array(vt), g
        self.rig = json.load(open(os.path.join(DATA, "rigs/standard/rig.mixamo.json")))["bones"]
        self.weights = json.load(open(os.path.join(DATA, "rigs/standard/weights.mixamo.json")))["weights"]

    def target(self, v, name, w=1.0):
        path = os.path.join(DATA, "targets", name + ".target.gz")
        for line in gzip.open(path, "rt"):
            p = line.split()
            if len(p) == 4 and not line.startswith("#"):
                v[int(p[0])] += w * np.array([float(x) for x in p[1:]])

    def groups_body(self):
        return sorted({i for q in self.groups["body"] for i in q[0]})

    def joint(self, v, spec):
        s = spec["strategy"]
        if s == "MEAN":
            return v[spec["vertex_indices"]].mean(0)
        if s == "CUBE":
            i = sorted({a for q in self.groups[spec["cube_name"]] for a in q[0]})
            return v[i].mean(0)
        return v[spec["vertex_index"]]


BASE = None


def base():
    global BASE
    BASE = BASE or Base()
    return BASE


def both(name, w):
    return [(name.replace("#", s), w) for s in ("l", "r")]


def shape(spec):
    """MakeHuman verts (dm) with the character's morphs."""
    B = base()
    v = B.v.copy()
    race, sex = spec.get("race", "caucasian"), spec["sex"]
    young = 1 - spec.get("old", 0.6)
    for age, w in (("young", young), ("old", 1 - young)):
        if w > 0:
            B.target(v, "macrodetails/%s-%s-%s" % (race, sex, age), w)
            for m, mw in spec["build"]:  # (muscle-weight, share)
                B.target(v, "macrodetails/universal-%s-%s-%s" % (sex, age, m), w * mw)
    for name, w in spec["morphs"]:
        B.target(v, name, w)
    return v


# ------------------------------------------------------------------------------------------------ skeleton fit

def unit(a):
    return a / (np.linalg.norm(a) + 1e-12)


def minrot(a, b):
    a, b = unit(a), unit(b)
    c = np.cross(a, b)
    d = float(np.dot(a, b))
    if d > 0.999999:
        return np.eye(3)
    k = np.array([[0, -c[2], c[1]], [c[2], 0, -c[0]], [-c[1], c[0], 0]])
    return np.eye(3) + k + k @ k / (1 + d)


CHILD = {"Hips": "Spine", "Spine": "Spine1", "Spine1": "Spine2", "Spine2": "Neck", "Neck": "Head"}
for s in ("Left", "Right"):
    CHILD.update({s + "Shoulder": s + "Arm", s + "Arm": s + "ForeArm", s + "ForeArm": s + "Hand", s + "Hand": s + "HandMiddle1", s + "UpLeg": s + "Leg", s + "Leg": s + "Foot", s + "Foot": s + "ToeBase"})
    for f in ("Thumb", "Index", "Middle", "Ring", "Pinky"):
        for j in (1, 2):
            CHILD[s + "Hand%s%d" % (f, j)] = s + "Hand%s%d" % (f, j + 1)


def fit(v, skel, thick=1.06):
    """Poses and scales the body (cm) so that its joints lie on the game skeleton; returns verts and the weight matrix."""
    B = base()
    v = v * 10.0
    short = lambda n: n.split(":")[-1]
    J = {short(n): B.joint(v, b["head"]) for n, b in B.rig.items()}
    tail = {short(n): B.joint(v, b["tail"]) for n, b in B.rig.items()}
    parent = {short(n): short(b["parent"]) for n, b in B.rig.items()}
    names = [n for n in J if n in skel]
    W = np.zeros((len(v), len(names)), np.float32)
    for n, lst in B.weights.items():
        if short(n) in names:
            i = np.array([a[0] for a in lst])
            W[i, names.index(short(n))] = [a[1] for a in lst]
    # Where the flesh goes differs from the bones in three places: a shorter neck, flat feet, one smooth map for the trunk.
    skel = dict(skel)
    arm = lambda K: (K["LeftArm"] + K["RightArm"]) / 2
    skel["Neck"] = np.array([0, arm(skel)[1] + (J["Neck"] - arm(J))[1] * 1.1, -8.4])
    skel["Head"] = skel["Neck"] + (J["Head"] - J["Neck"]) * np.array([1, 1.05, 1.05])
    sole = v[B.groups_body()][:, 1].min()
    for s_ in ("Left", "Right"):
        skel[s_ + "Foot"] = np.array([skel[s_ + "Foot"][0], (J[s_ + "Foot"][1] - sole) * thick, skel[s_ + "Foot"][2]])
    R, M = {}, {}
    TRUNK = ("Hips", "Spine", "Spine1", "Spine2")
    dj, dk = arm(J) - J["Hips"], arm(skel) - skel["Hips"]
    trunk = np.diag([1.13, dk[1] / dj[1], 1.10])
    trunk[2, 1] = (dk[2] - 1.10 * dj[2]) / dj[1]

    def solve(n):
        if n in M:
            return
        p = parent[n]
        if p and p in names:
            solve(p)
        Rp = R.get(p, np.eye(3))
        c = CHILD.get(n)
        if n in TRUNK:
            R[n], M[n] = np.eye(3), (trunk, skel["Hips"] - trunk @ J["Hips"])
            return
        if n in ("Head", "LeftFoot", "RightFoot", "LeftToeBase", "RightToeBase"):
            if n.endswith("ToeBase"):
                R[n], M[n] = R[parent[n]], M[parent[n]]
                return
            Rn, L = np.eye(3), 1.0
            th = thick * 1.0
            A = np.eye(3) * th
        else:
            ds = (J[c] - J[n]) if c in J else (tail[n] - J[n])
            dt = (skel[c] - skel[n]) if c in skel else Rp @ ds
            Rn = minrot(Rp @ ds, dt) @ Rp
            if n.endswith("Hand"):  # twist: the row of knuckles too
                a = Rn @ (J[n + "Index1"] - J[n + "Pinky1"])
                b = skel[n + "Index1"] - skel[n + "Pinky1"]
                ax = unit(dt)
                a, b = a - ax * (a @ ax), b - ax * (b @ ax)
                Rn = minrot(a, b) @ Rn
            L = np.linalg.norm(dt) / np.linalg.norm(ds)
            if n[-1:] == "3":
                L = thick
            L = np.clip(L, 0.7, 1.45)
            th = thick
            u = unit(ds)
            A = Rn @ (th * np.eye(3) + (L - th) * np.outer(u, u))
        R[n], M[n] = Rn, (A, skel[n] - A @ J[n])
    for n in names:
        solve(n)
    s = W.sum(1, keepdims=True)
    bad = s[:, 0] < 1e-4
    W = np.where(s > 1e-4, W / np.maximum(s, 1e-4), 0)
    out = np.zeros_like(v)
    for k, n in enumerate(names):
        A, t = M[n]
        out += W[:, k:k + 1] * (v @ A.T + t)
    return out, W, names, bad


# ------------------------------------------------------------------------------------------------ geometry helpers

class Part:
    """Triangles with their own corner UVs, one material."""

    def __init__(self, name, faces, uvs, v, W):
        """faces: list of vertex index lists, uvs: list of (n, 2) arrays; v and W of the whole body."""
        used = sorted({i for f in faces for i in f})
        m = {a: b for b, a in enumerate(used)}
        self.name = name
        self.faces = [[m[i] for i in f] for f in faces]
        self.uvs = uvs
        self.v, self.W, self.src = v[used].copy(), W[used].copy(), np.array(used)

    def tris(self):
        t, u = [], []
        for f, q in zip(self.faces, self.uvs):
            for k in range(1, len(f) - 1):
                t.append((f[0], f[k], f[k + 1]))
                u.append((q[0], q[k], q[k + 1]))
        return np.array(t), np.array(u, np.float32)

    def normals(self):
        t, _ = self.tris()
        n = np.zeros_like(self.v)
        a, b, c = (self.v[t[:, i]] for i in range(3))
        fn = np.cross(b - a, c - a)
        for i in range(3):
            np.add.at(n, t[:, i], fn)
        return n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-9)

    def neighbours(self):
        e = set()
        for f in self.faces:
            for a, b in zip(f, f[1:] + f[:1]):
                e.add((a, b)); e.add((b, a))
        e = np.array(sorted(e))
        return e

    def smooth(self, n, k=0.5, keep=None):
        e = self.neighbours()
        cnt = np.bincount(e[:, 0], minlength=len(self.v))[:, None]
        for _ in range(n):
            s = np.zeros_like(self.v)
            np.add.at(s, e[:, 0], self.v[e[:, 1]])
            q = self.v + k * (s / np.maximum(cnt, 1) - self.v)
            self.v = q if keep is None else self.v * keep[:, None] + q * (1 - keep[:, None])

    def subdivide(self):
        """One linear split of every quad / triangle into quads."""
        edge, V, WW, F2, U2 = {}, [*self.v], [*self.W], [], []

        def mid(a, b):
            k = (min(a, b), max(a, b))
            if k not in edge:
                edge[k] = len(V)
                V.append((V[a] + V[b]) / 2); WW.append((WW[a] + WW[b]) / 2)
            return edge[k]
        for f, u in zip(self.faces, self.uvs):
            n = len(f)
            c = len(V)
            V.append(self.v[f].mean(0)); WW.append(self.W[f].mean(0))
            u = np.asarray(u)
            uc = u.mean(0)
            m = [mid(f[i], f[(i + 1) % n]) for i in range(n)]
            for i in range(n):
                F2.append([f[i], m[i], c, m[i - 1]])
                U2.append(np.array([u[i], (u[i] + u[(i + 1) % n]) / 2, uc, (u[i] + u[i - 1]) / 2]))
        self.v, self.W, self.faces, self.uvs = np.array(V), np.array(WW), F2, U2


def body_part(v, W, group="body", name="Skin", keep=None):
    B = base()
    fs, us = [], []
    for f, t in B.groups[group]:
        if keep is None or keep(f):
            fs.append(f)
            us.append(B.vt[t])
    return Part(name, fs, us, v, W)
