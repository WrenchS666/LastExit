"""LAST EXIT - looks for models that stand in each other and for things in the way: python3 check_overlap.py. Prints pairs; `find(L, fns)` is used by tidy()."""
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
COLS = os.environ.get("LE_COLS", "/home/claude/work/fc/cols.npz")
_scan = dict(np.load(COLS)) if os.path.exists(COLS) else {}
FLAT = {"SM_FC_TrashBag": (32, 30, 42), "SM_FC_Carton": (24, 20, 26)}      # no collision, but nobody wants them inside a wall


def solids(n, fns, cache={}):
    """Convex pieces of a mesh: list of (m, 3) corner arrays."""
    if n not in cache:
        if n in fns: P = [np.array(p, float) for p in fns[n]().col]
        elif n in _scan: P = [t for t in _scan[n]]
        elif n in FLAT: a, b, c = FLAT[n]; P = [np.array([(x, y, z) for x in (-a, a) for y in (-b, b) for z in (0, c)], float)]
        else: P = []
        cache[n] = P
    return cache[n]


def box(n, fns, cache={}):
    if n not in cache: P = solids(n, fns); q = np.concatenate(P) if P else np.zeros((1, 3)); cache[n] = (q.min(0), q.max(0))
    return cache[n]


def place(p, it):
    a = math.radians(it["yaw"]); c, s = math.cos(a), math.sin(a); return np.stack([p[..., 0] * c - p[..., 1] * s + it["x"], p[..., 0] * s + p[..., 1] * c + it["y"], p[..., 2] + it["z"]], -1)


def local(p, it):
    a = math.radians(it["yaw"]); c, s = math.cos(a), math.sin(a); d = p - np.array([it["x"], it["y"], it["z"]]); return np.stack([d[..., 0] * c + d[..., 1] * s, -d[..., 0] * s + d[..., 1] * c, d[..., 2]], -1)


def clip_depth(poly, lo, hi):
    """Is any part of a convex polygon inside the box? Sutherland-Hodgman."""
    P = [tuple(v) for v in poly]
    for k in range(3):
        for s, lim in ((1, hi[k]), (-1, lo[k])):
            if not P: return False
            Q = []
            for i, a in enumerate(P):
                b = P[i - 1]; da, db = s * (lim - a[k]), s * (lim - b[k])
                if da >= 0:
                    if db < 0: t = db / (db - da); Q.append(tuple(b[j] + (a[j] - b[j]) * t for j in range(3)))
                    Q.append(a)
                elif db >= 0: t = db / (db - da); Q.append(tuple(b[j] + (a[j] - b[j]) * t for j in range(3)))
            P = Q
    return bool(P)


class World:
    """All placed pieces, in a grid."""
    C = 500.0

    def __init__(self, items, fns):
        self.items, self.fns, self.grid = items, fns, {}; self.bb = {}
        for i, it in enumerate(items): self.put(i, it, False)

    def put(self, i, it, old=True):
        """Item i stands here (now)."""
        if old:
            for c in self.bb.get(i, ()): self.grid[c] = [e for e in self.grid[c] if e[0] != i]
        cells = set()
        for p in solids(it["mesh"], self.fns):
            w = place(p, it); a, b = w.min(0), w.max(0)
            for x in range(int(a[0] // self.C), int(b[0] // self.C) + 1):
                for y in range(int(a[1] // self.C), int(b[1] // self.C) + 1): self.grid.setdefault((x, y), []).append((i, w, a, b)); cells.add((x, y))
        self.bb[i] = cells

    def hits(self, lo, hi, it, skip=(), grow=0.0):
        """Items with a piece in the box lo..hi given in the frame of `it`."""
        lo, hi = np.array(lo, float) - grow, np.array(hi, float) + grow; c = np.array([(x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]); w = place(c, it); a, b = w.min(0), w.max(0); out = set()
        for x in range(int(a[0] // self.C), int(b[0] // self.C) + 1):
            for y in range(int(a[1] // self.C), int(b[1] // self.C) + 1):
                for i, p, pa, pb in self.grid.get((x, y), ()):
                    if i in out or i in skip or (pa > b).any() or (pb < a).any(): continue
                    if clip_depth(local(p, it), lo, hi): out.add(i)
        return out


HOLLOW = ("Subway", "MarketRoof", "Tent", "Container", "Crane", "Frame", "Ruin", "Gang", "Beam", "Landing", "RoofStair", "LadderFoot", "Scaffold", "Pipe", "Bus", "Barricade", "Stall", "RoofCamp", "YardGate", "BlastWall", "Plank", "FireEscape", "StreetLamp", "Tarp", "Bamboo", "PhoneBooth", "Cart")
hollow = lambda n: n.split("_", 2)[-1].startswith(HOLLOW)


def pierce(P, Q, eps=5.0):
    """Do the edges of polygon P (drawn in by eps) go through polygon Q?"""
    n = np.cross(Q[1] - Q[0], Q[2] - Q[0]); l = np.linalg.norm(n)
    if l < 1: return False
    n /= l; c = P.mean(0); P = P + (c - P) * np.minimum(1, eps / np.maximum(np.linalg.norm(P - c, axis=1), 1e-6))[:, None]; h = (P - Q[0]) @ n
    if h.min() > -eps / 2 or h.max() < eps / 2: return False
    e = np.roll(Q, -1, 0) - Q; m = np.cross(n, e); m /= np.maximum(np.linalg.norm(m, axis=1), 1e-6)[:, None]
    for i in range(len(P)):
        a, b, ha, hb = P[i - 1], P[i], h[i - 1], h[i]
        if ha * hb < 0:
            q = a + (b - a) * ha / (ha - hb); d = ((q - Q) * m).sum(1)
            if (d > 2).all() or (d < -2).all(): return True
    return False


def touching(W, i, it=None):
    """Everything item i stands in."""
    it = it or W.items[i]; lo, hi = box(it["mesh"], W.fns)
    if (hi - lo).max() < 1: return set()
    out = set() if hollow(it["mesh"]) else W.hits(lo + (4, 4, 6), np.maximum(hi - (4, 4, 4), lo + 7), it, (i,))
    mine = [(w, w.min(0), w.max(0)) for w in (place(p, it) for p in solids(it["mesh"], W.fns))]; c = np.array([m[1] for m in mine]).min(0), np.array([m[2] for m in mine]).max(0)
    if (c[1] - c[0]).max() < 1500:                             # and what stands in the body of a neighbour
        near = {e[0] for x in range(int(c[0][0] // W.C), int(c[1][0] // W.C) + 1) for y in range(int(c[0][1] // W.C), int(c[1][1] // W.C) + 1) for e in W.grid.get((x, y), ())} - out - {i}
        for j in near:
            q = W.items[j]
            if hollow(q["mesh"]) or q["folder"].startswith(("Build", "Ground", "Land", "Neon", "Overhead")): continue
            a, b = box(q["mesh"], W.fns)
            if (b - a).max() > 700 or (b - a).max() < 1: continue
            if any(clip_depth(local(w, q), a + (4, 4, 6), np.maximum(b - (4, 4, 4), a + 7)) for w, _l, _h in mine): out.add(j)
    if not hollow(it["mesh"]): return out
    for p in solids(it["mesh"], W.fns):
        w = place(p, it); a, b = w.min(0), w.max(0)
        for x in range(int(a[0] // W.C), int(b[0] // W.C) + 1):
            for y in range(int(a[1] // W.C), int(b[1] // W.C) + 1):
                for j, q, qa, qb in W.grid.get((x, y), ()):
                    if j == i or j in out or (qa > b).any() or (qb < a).any(): continue
                    if pierce(w, q) or pierce(q, w): out.add(j)
    return out


def find(items, fns, loose):
    W = World(items, fns); out = set()
    for i, it in enumerate(items):
        if loose(it): out |= {(min(i, j), max(i, j)) for j in touching(W, i)}
    keep = []
    for a, b in out:                                           # the box of a prop may reach into the hollow of the other: ask the shapes
        A, B = items[a], items[b]
        keep.append((a, b))
    return keep


if __name__ == "__main__":
    from collections import Counter
    import layout as CT
    L = CT.build_level(); f = CT.all_meshes(L); big = ("Build", "Ground", "Land", "Overhead", "Neon"); hard = lambda i: not i["folder"].startswith(big)
    R = find(L.items, f, hard); n = lambda i: "%s/%s" % (L.items[i]["mesh"][3:], L.items[i]["folder"].split("/")[0]); c = Counter(tuple(sorted((n(a), n(b)))) for a, b in R)
    print("pairs", len(R)); [print(v, k) for k, v in c.most_common(int(sys.argv[1]) if len(sys.argv) > 1 else 90)]
