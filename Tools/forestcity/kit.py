"""
LAST EXIT - forest city kit: building and prop generators (pure Python, no Blender).

A Mesh holds visual polygons with material slots and, separately, simple collision polygons: small details (pipes, frames,
cables) never catch a running player. Units are Unreal cm; local frame of a building: origin at the front-left corner on
the ground, +X along the street facade, +Y into the building, the facade faces -Y (same convention as gym_layout.py, whose
measured door, stair and window sizes the enterable houses use).
"""
import math
import random

FLOOR_H = 340.0
T = 30.0
SLOTS = ["Wall", "Siding", "Panel", "Brick", "Stone", "Concrete", "Trim", "RoofTile", "Metal", "Rust", "Wood", "Paint", "Glass", "GlassLit",
         "FloorTile", "FloorWood", "InteriorWall", "Sign", "SignLit", "Fabric", "Dark", "Lamp", "Pavement", "Cobble", "Asphalt", "Machine", "Copper", "LogBark", "Dial"]


# painted and varnished wood: along which axis of the picture the grain runs
GRAIN = {"WhiteWood": 0, "WhitePaint": 0, "TrimWhite": 0, "Paint": 0, "DarkWood": 1, "DoorWood": 1, "KitchenWood": 1, "KitchenDoor": 1, "RawWood": 0, "Parquet": 0}


def grain(verts, slot, dims, seed):
    """UVs of one side of a wooden piece: grain along its length, every piece from another place of the sheet."""
    uv = project(verts); a = max(range(3), key=lambda i: dims[i]); span = lambda q: max(q) - min(q); L = span([v[a] for v in verts]) / 100
    if L > .02 and dims[a] > 1.25 * sorted(dims)[1]:
        su, sv = abs(span([p[0] for p in uv]) - L), abs(span([p[1] for p in uv]) - L)
        if (0 if su < sv else 1) != GRAIN[slot]: uv = [(v, u) for u, v in uv]
    h = math.sin(seed[0] * 12.9898 + seed[1] * 78.233 + seed[2] * 37.719) * 43758.5453; h -= math.floor(h); return [(u + h, v + h * 7.13 % 1) for u, v in uv]


class Mesh:
    def __init__(self):
        self.polys = []   # (verts, slot, uvs)
        self.col = []     # verts lists

    # ---- primitives
    def poly(self, verts, slot, uvs=None, col=False):
        if uvs is None:
            uvs = project(verts)
        self.polys.append((verts, slot, uvs))
        if col:
            self.col.append(verts)

    def box(self, x0, y0, z0, x1, y1, z1, slot, col=True, vis=True, skip=""):
        if x1 < x0: x0, x1 = x1, x0
        if y1 < y0: y0, y1 = y1, y0
        if z1 - z0 < 0.4 or x1 - x0 < 0.4 or y1 - y0 < 0.4:
            return
        f = {"d": [(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)], "u": [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
             "f": [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], "b": [(x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)],
             "l": [(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)], "r": [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]}
        for k, v in f.items():
            if vis and k not in skip:
                self.poly(v, slot, grain(v, slot, (x1 - x0, y1 - y0, z1 - z0), (x0, y0, z0)) if slot in GRAIN else None)
            if col:
                self.col.append(v)

    def cyl(self, x, y, z0, z1, r, slot, n=8, col=False, r2=None, caps=True):
        r2 = r if r2 is None else r2
        a = [i * 2 * math.pi / n for i in range(n)]
        lo = [(x + r * math.cos(t), y + r * math.sin(t), z0) for t in a]
        hi = [(x + r2 * math.cos(t), y + r2 * math.sin(t), z1) for t in a]
        c = 2 * math.pi * max(r, r2) / 100
        for i in range(n):
            j = (i + 1) % n
            self.poly([lo[i], lo[j], hi[j], hi[i]], slot, [(i / n * c, z0 / 100), ((i + 1) / n * c, z0 / 100), ((i + 1) / n * c, z1 / 100), (i / n * c, z1 / 100)], col)
        if caps:
            if r2 > 0.5:
                self.poly(hi, slot, col=col)
            self.poly(lo[::-1], slot, col=col)

    def tube(self, pts, r, slot, n=5):
        """Pipe or cable along a polyline (not closed at the ends)."""
        rings = []
        for i, p in enumerate(pts):
            a, b = pts[max(0, i - 1)], pts[min(len(pts) - 1, i + 1)]
            d = norm(sub(b, a))
            u = norm(cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)))
            w = cross(u, d)
            rings.append([tuple(p[k] + r * (math.cos(t) * u[k] + math.sin(t) * w[k]) for k in range(3)) for t in (j * 2 * math.pi / n for j in range(n))])
        for a, b in zip(rings, rings[1:]):
            for j in range(n):
                k = (j + 1) % n
                self.poly([a[j], b[j], b[k], a[k]], slot, [(j / n, 0), (j / n, 1), ((j + 1) / n, 1), ((j + 1) / n, 0)])

    def beam(self, a, b, w, h, slot, col=True):
        """Box from point a to point b (centre line on top)."""
        d = norm(sub(b, a))
        s = norm(cross((0, 0, 1), d)) if abs(d[2]) < 0.99 else (1, 0, 0)
        up = cross(d, s)
        c = lambda p, i, j: tuple(p[k] + s[k] * i * w / 2 + up[k] * (0 if j else -h) for k in range(3))
        q = [c(a, -1, 0), c(a, 1, 0), c(a, 1, 1), c(a, -1, 1)]
        r = [c(b, -1, 0), c(b, 1, 0), c(b, 1, 1), c(b, -1, 1)]
        faces = [[q[3], q[2], q[1], q[0]], r, [q[0], q[1], r[1], r[0]], [q[2], q[3], r[3], r[2]], [q[1], q[2], r[2], r[1]], [q[3], q[0], r[0], r[3]]]
        L = math.dist(a, b) / 100
        for i, f in enumerate(faces):
            uv = None if i < 2 else [(0, 0), (w / 100, 0), (w / 100, L), (0, L)]
            self.poly(f, slot, uv, col)

    def merge(self, other, dx=0, dy=0, dz=0, yaw=0.0):
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        t = lambda v: (dx + v[0] * c - v[1] * s, dy + v[0] * s + v[1] * c, dz + v[2])
        self.polys += [([t(v) for v in vs], m, uv) for vs, m, uv in other.polys]
        self.col += [[t(v) for v in vs] for vs in other.col]


def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    l = math.sqrt(a[0] ** 2 + a[1] ** 2 + a[2] ** 2) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)


def project(vs):
    """World-scale UVs: 1 UV = 1 m, V up on walls, up the slope on roofs."""
    n = norm(cross(sub(vs[1], vs[0]), sub(vs[2], vs[0])))
    if abs(n[2]) > 0.98:
        return [(v[0] / 100, v[1] / 100) for v in vs]
    u = norm(cross((0, 0, 1), n))
    w = cross(n, u)
    return [((v[0] * u[0] + v[1] * u[1]) / 100, (v[0] * w[0] + v[1] * w[1] + v[2] * w[2]) / 100) for v in vs]


class Side:
    """One facade: u along the wall (left to right seen from outside), v outwards, z up."""

    def __init__(self, m, side, w, d):
        self.m, self.side, self.w, self.d = m, side, w, d
        self.len = w if side in "fb" else d

    def p(self, u, v, z):
        return {"f": (u, -v, z), "b": (self.w - u, self.d + v, z), "l": (-v, self.d - u, z), "r": (self.w + v, u, z)}[self.side]

    def box(self, u0, v0, z0, u1, v1, z1, slot, col=True, vis=True):
        a, b = self.p(u0, v0, z0), self.p(u1, v1, z1)
        self.m.box(a[0], a[1], z0, b[0], b[1], z1, slot, col, vis)

    def quad(self, pts, slot, uvs=None, col=False):
        self.m.poly([self.p(*q) for q in pts], slot, uvs, col)

    def pipe(self, u, z0, z1, r=5.5, slot="Metal", v=9):
        x, y, _ = self.p(u, v, 0)
        self.m.cyl(x, y, z0, z1, r, slot, 8, caps=False)
        z = z0 + 90
        while z < z1:
            self.box(u - r - 2, 0, z, u + r + 2, v + r + 1, z + 4, slot, False)
            z += 240


# ------------------------------------------------------------------------------------------------ facade parts

def wall_run(S, z0, z1, ops, slot, col, inner=False):
    """Wall with openings (centre, width, bottom, top), 30 thick; enterable walls get an interior lining.
    The side walls stop at the front and back walls (no coplanar faces at the corners)."""
    u0, u1 = (T, S.len - T) if S.side in "lr" else (0.0, S.len)
    layers = [(-T, -T + 9, "InteriorWall"), (-T + 9, 0, slot)] if inner else [(-T, 0, slot)]

    def put(a, b, h0, h1):
        if b - a < 0.5 or h1 - h0 < 0.5:
            return
        for (v0, v1, m) in layers:
            S.box(a, v0, h0, b, v1, h1, m, False)
        if col:
            S.box(a, -T, h0, b, 0, h1, slot, True, False)
    cur = u0
    for (c, w, b, t) in sorted(ops):
        put(cur, c - w / 2, z0, z1)
        put(c - w / 2, c + w / 2, z0, b)
        put(c - w / 2, c + w / 2, t, z1)
        cur = c + w / 2
    put(cur, u1, z0, z1)


def window(S, c, zb, w, h, kind, style, rnd):
    f = "Wood" if style["frame"] == "wood" else "Paint"
    if kind != "open":
        S.box(c - w / 2, -17, zb, c + w / 2, -15, zb + h, {"board": "Dark", "brick": "Brick"}.get(kind, "Glass"), False)
    if kind == "brick":
        S.box(c - w / 2, -17, zb, c + w / 2, -5, zb + h, "Brick", False)
    elif kind == "open":
        for (a, b, z0, z1) in ((c - w / 2, c - w / 2 + 4, zb, zb + h), (c + w / 2 - 4, c + w / 2, zb, zb + h), (c - w / 2, c + w / 2, zb + h - 5, zb + h)):
            S.box(a, -16, z0, b, -8, z1, f, False)
    else:
        for (a, b, z0, z1) in ((c - w / 2, c - w / 2 + 6, zb, zb + h), (c + w / 2 - 6, c + w / 2, zb, zb + h), (c - w / 2, c + w / 2, zb, zb + 6),
                               (c - w / 2, c + w / 2, zb + h - 6, zb + h), (c - 3, c + 3, zb, zb + h), (c - w / 2, c + w / 2, zb + h * 0.68, zb + h * 0.68 + 5)):
            S.box(a, -15, z0, b, -9, z1, f, False)
    if kind == "board":
        z = zb + 6
        while z < zb + h - 14:
            t = rnd.uniform(-4, 4)
            S.quad([(c - w / 2 - 8, 3, z - t), (c + w / 2 + 8, 3, z + t), (c + w / 2 + 8, 3, z + t + 17), (c - w / 2 - 8, 3, z - t + 17)], "Wood", [(0, 0), (0, w / 100), (0.16, w / 100), (0.16, 0)])
            z += rnd.uniform(24, 44)
    # sill, surround
    S.box(c - w / 2 - 8, -2, zb - 6, c + w / 2 + 8, 8, zb, "Trim", False)
    if style["surround"]:
        k = style["surround"]
        S.box(c - w / 2 - 13, 0, zb, c - w / 2, k, zb + h + 13, "Trim", False)
        S.box(c + w / 2, 0, zb, c + w / 2 + 13, k, zb + h + 13, "Trim", False)
        S.box(c - w / 2, 0, zb + h, c + w / 2, k, zb + h + 13, "Trim", False)
        if style["hood"]:
            S.box(c - w / 2 - 18, 0, zb + h + 13, c + w / 2 + 18, 11, zb + h + 20, "Trim", False)
    if style["louvre"] and kind in ("glass", "lit", "open") and rnd.random() < 0.8:
        for s in (-1, 1):
            if rnd.random() < 0.12:
                continue
            a = c + s * (w / 2 + 14) - (w / 2 - 4 if s < 0 else 0)
            S.box(a, 3, zb, a + w / 2 - 4, 5, zb + h, "Paint", False)
            n = int(h / 13)
            for i in range(n):
                z = zb + 5 + i * (h - 10) / n
                S.quad([(a + 5, 5, z + 8), (a + w / 2 - 9, 5, z + 8), (a + w / 2 - 9, 8, z), (a + 5, 8, z)][::-1], "Paint")
            for (e0, e1) in ((a, a + 5), (a + w / 2 - 9, a + w / 2 - 4)):
                S.box(e0, 5, zb, e1, 8, zb + h, "Paint", False)


def ac_unit(S, c, z):
    S.box(c - 40, 6, z, c + 40, 34, z + 54, "Paint", False)
    x, y, _ = S.p(c - 8, 35, 0)
    n = 14
    ring = [(c - 8 + 21 * math.cos(i * 2 * math.pi / n), 34.6, z + 27 + 21 * math.sin(i * 2 * math.pi / n)) for i in range(n)]
    S.quad(ring, "Dark")
    for s in (-28, 28):
        S.box(c + s - 2, 0, z - 4, c + s + 2, 34, z, "Rust", False)
    S.pipe(c + 36, max(0, z - 160), z + 10, 1.6, "Dark", 4)


def balcony(S, c, z, w, depth=95, col=True):
    S.box(c - w / 2, 0, z - 14, c + w / 2, depth, z, "Concrete", col)
    S.box(c - w / 2 - 3, 0, z - 19, c + w / 2 + 3, depth + 3, z - 13, "Trim", False)
    for (a, b, v0, v1) in ((c - w / 2, c + w / 2, depth - 4, depth), (c - w / 2, c - w / 2 + 4, 0, depth), (c + w / 2 - 4, c + w / 2, 0, depth)):
        S.box(a, v0, z + 96, b, v1, z + 100, "Metal", False)
        S.box(a, v0, z + 8, b, v1, z + 11, "Metal", False)
        if col:
            S.box(a, v0, z, b, v1, z + 100, "Metal", True, False)
    u = c - w / 2 + 2
    while u < c + w / 2:
        S.box(u - 0.8, depth - 3, z, u + 0.8, depth - 1.4, z + 97, "Metal", False)
        u += 13
    v = 8
    while v < depth:
        for e in (c - w / 2 + 2, c + w / 2 - 2):
            S.box(e - 0.8, v, z, e + 0.8, v + 1.6, z + 97, "Metal", False)
        v += 13


def door(S, c, w, h, rnd, kind="wood"):
    S.box(c - w / 2, -20, 0, c + w / 2, -14, h, "Wood" if kind == "wood" else "Metal", False)
    for i in range(2):
        for j in range(3):
            S.box(c - w / 2 + 9 + i * (w / 2 - 3), -14, 14 + j * h * 0.32, c - 9 + i * (w / 2 - 1), -11, 6 + (j + 1) * h * 0.31, "Wood" if kind == "wood" else "Metal", False)
    S.box(c - 2, -14, 0, c + 2, -9, h, "Dark", False)
    S.box(c + 6, -14, 96, c + 9, -6, 118, "Rust", False)


def roller(S, u0, u1, z0, z1, v=-10):
    """Closed roller shutter: curved slats."""
    z = z0
    while z < z1 - 1:
        t = min(z + 9, z1)
        S.quad([(u0, v, z), (u1, v, z), (u1, v + 2.4, (z + t) / 2), (u0, v + 2.4, (z + t) / 2)], "Metal")
        S.quad([(u0, v + 2.4, (z + t) / 2), (u1, v + 2.4, (z + t) / 2), (u1, v, t), (u0, v, t)], "Metal")
        z = t
    S.box(u0 - 4, v - 3, z0, u0, v + 5, z1, "Rust", False)
    S.box(u1, v - 3, z0, u1 + 4, v + 5, z1, "Rust", False)
    S.box(u0, v - 2, z0, u1, v + 4, z0 + 9, "Rust", False)


SIGNS = ["ECZANE", "BAKKAL", "OTEL", "BERBER", "KASAP", "TAMIRCI", "CAY EVI", "TERZI", "KUYUMCU", "LOKANTA", "FIRIN", "NALBUR", "SAHAF", "ELEKTRIK"]   # the last row of the atlas is the hospital board


def sign(S, u0, u1, z0, z1, v, idx, lit, depth=8):
    """Board with one cell of the 2 x 8 sign atlas."""
    S.box(u0, v - depth, z0, u1, v, z1, "Dark", False)
    cx, cy = idx % 2, idx // 2
    # The kit frame is mirrored on its way into Unreal (left-handed): lettering is laid out mirrored here.
    a = [((cx + 1) / 2, 1 - (cy + 1) / 8), (cx / 2, 1 - (cy + 1) / 8), (cx / 2, 1 - cy / 8), ((cx + 1) / 2, 1 - cy / 8)]
    S.quad([(u0 + 2, v + 0.6, z0 + 2), (u1 - 2, v + 0.6, z0 + 2), (u1 - 2, v + 0.6, z1 - 2), (u0 + 2, v + 0.6, z1 - 2)], "Sign", a)


def awning(S, u0, u1, z, depth, rnd):
    n = max(2, int((u1 - u0) / 60))
    for i in range(n):
        a, b = u0 + (u1 - u0) * i / n, u0 + (u1 - u0) * (i + 1) / n
        q = [(a, 2, z), (a, depth, z - 48), (b, depth, z - 48), (b, 2, z)]
        S.quad(q[::-1], "Fabric", [(i * 0.5, 1), (i * 0.5 + 0.5, 1), (i * 0.5 + 0.5, 0), (i * 0.5, 0)])
        S.quad(q, "Fabric", [(i * 0.5, 1), (i * 0.5, 0), (i * 0.5 + 0.5, 0), (i * 0.5 + 0.5, 1)])
        S.quad([(a, depth, z - 48), (a, depth, z - 66), (b, depth, z - 66), (b, depth, z - 48)][::-1], "Fabric", [(i * .5 + .5, 1), (i * .5 + .5, .8), (i * .5, .8), (i * .5, 1)])
    for u in (u0 + 4, u1 - 4):
        S.m.tube([S.p(u, 2, z - 60), S.p(u, depth, z - 50)], 1.6, "Rust")


STYLES = {   # nobody has painted anything here for thirty years
    "plaster": dict(slot="Wall", frame="wood", surround=4, hood=True, louvre=False, band=True, cornice=3, win=(100, 170), bays=0.0, balcony=0.0),
    "siding": dict(slot="Siding", frame="wood", surround=8, hood=False, louvre=True, band=False, cornice=2, win=(95, 150), bays=0.0, balcony=0.0),
    "brick": dict(slot="Brick", frame="wood", surround=5, hood=True, louvre=False, band=True, cornice=3, win=(110, 170), bays=0.0, balcony=0.0),
    "modern": dict(slot="Panel", frame="pvc", surround=0, hood=False, louvre=False, band=True, cornice=1, win=(140, 150), bays=0.0, balcony=0.6),
}


def columns(length, spacing, margin=120):
    n = max(1, int((length - 2 * margin) // spacing) + 1)
    if n == 1:
        return [length / 2]
    return [margin + 20 + i * (length - 2 * margin - 40) / (n - 1) for i in range(n)]


def ground_floor(S, spec, st, rnd, H0=FLOOR_H):
    L = S.len
    if spec["ground"] == "shop":
        doorw = 105
        shops = [(35, L - doorw - 75)] if L < 1100 else [(35, (L - doorw - 75) / 2 - 15), ((L - doorw - 75) / 2 + 15, L - doorw - 75)]
        du = L - doorw / 2 - 40
        ops = [((a + b) / 2, b - a, 0 if i % 2 else 0, 262) for i, (a, b) in enumerate(shops)] + [(du, doorw, 0, 230)]
        wall_run(S, 0, H0, ops, "Stone" if rnd.random() < 0.4 else st["slot"], False)
        door(S, du, doorw, 230, rnd)
        for (a, b) in shops:
            k = rnd.random()
            if k < 0.6:
                roller(S, a, b, 0, 262)
            else:
                S.box(a, -18, 0, b, -10, 45, "Metal", False)
                lit = rnd.random() < 0.3
                S.box(a, -15, 45, b, -13, 262, "Glass", False)
                u = a
                while u < b + 1:
                    S.box(u - 3, -16, 45, u + 3, -8, 262, "Metal", False)
                    u += (b - a) / max(1, round((b - a) / 110))
                S.box(a, -16, 205, b, -8, 211, "Metal", False)
            sign(S, a - 6, b + 6, 268, 326, 14, rnd.randrange(14), rnd.random() < 0.4)
            if rnd.random() < 0.45:
                awning(S, a - 4, b + 4, 264, rnd.choice((90, 110)), rnd)
        if rnd.random() < 0.5:
            i = rnd.randrange(14)   # projecting sign
            u = shops[0][0] + 12
            z = 400
            cx, cy = i % 2, i // 2
            for s in (-1, 1):
                q = [(u + s * 4, 14, z), (u + s * 4, 124, z), (u + s * 4, 124, z + 40), (u + s * 4, 14, z + 40)]
                uv = [((cx + 1) / 2, 1 - (cy + 1) / 8), (cx / 2, 1 - (cy + 1) / 8), (cx / 2, 1 - cy / 8), ((cx + 1) / 2, 1 - cy / 8)]
                S.quad(q if s < 0 else [q[1], q[0], q[3], q[2]], "Sign", uv)
            S.box(u - 3.5, 12, z - 2, u + 3.5, 126, z, "Metal", False)
            S.box(u - 3.5, 12, z + 40, u + 3.5, 126, z + 42, "Metal", False)
            S.box(u - 2, 0, z + 42, u + 2, 100, z + 46, "Metal", False)
    else:
        cols = columns(L, 290)
        dc = cols[len(cols) // 2]
        ops, wins = [], []
        for c in cols:
            if c == dc:
                gw = 250 if spec["ground"] == "garage" else 130
                ops.append((c, gw, 0, 250))
            elif spec["ground"] != "garage" or abs(c - dc) > 230:
                wins.append(c)
                ops.append((c, 90, 120, 255))
        wall_run(S, 0, H0, ops, "Stone" if st is STYLES["plaster"] else st["slot"], False)
        if spec["ground"] == "garage":
            roller(S, dc - 125, dc + 125, 0, 250)
        else:
            door(S, dc, 130, 205, rnd, "wood" if rnd.random() < 0.6 else "metal")
            S.box(dc - 65, -16, 205, dc + 65, -12, 250, "Glass", False)
            for k in range(6):
                S.box(dc - 60 + k * 22, -11, 206, dc - 58 + k * 22, -9, 249, "Rust", False)
            S.box(dc - 85, 0, 256, dc + 85, 60, 266, "Trim", False)
            S.box(dc - 80, 0, -2, dc + 80, 32, 12, "Stone", True)
        for c in wins:
            window(S, c, 120, 90, 135, rnd.choice(("glass", "board", "board", "brick")), st, rnd)
            for k in range(7):   # window bars
                S.box(c - 42 + k * 14 - 0.8, 2, 118, c - 42 + k * 14 + 0.8, 4, 257, "Rust", False)
            S.box(c - 46, 2, 180, c + 46, 4.5, 183, "Rust", False)


def upper_floor(S, f, st, rnd, spec, bays, lit):
    z0 = f * FLOOR_H
    cols = [c for c in columns(S.len, 250) if not any(a - 60 < c < b + 60 for a, b in bays)]
    ww, wh = st["win"]
    ops, todo = [], []
    for c in cols:
        r = rnd.random()
        k = "lit" if r < lit else "board" if r < lit + 0.08 else "brick" if r < lit + 0.11 else "glass"
        bal = st["balcony"] > 0 and (spec["seed"] + int(c)) % 100 < st["balcony"] * 100
        if bal and k in ("glass", "lit"):
            ops.append((c, 100, z0 + 2, z0 + 235))
            todo.append((c, z0 + 2, 100, 233, k, True))
        else:
            ops.append((c, ww, z0 + 92, z0 + 92 + wh))
            todo.append((c, z0 + 92, ww, wh, k, False))
    wall_run(S, z0, z0 + FLOOR_H, ops, st["slot"], False)
    for (c, zb, w, h, k, bal) in todo:
        window(S, c, zb, w, h, k, st, rnd)
        if bal:
            balcony(S, c, z0, 190)
        elif rnd.random() < 0.14:
            ac_unit(S, c + ww / 2 + 62, z0 + 60)


def bay(S, u0, u1, f0, f1, st, rnd, lit, depth=80):
    """Enclosed bay window over the street, on brackets."""
    z0, z1 = f0 * FLOOR_H, f1 * FLOOR_H + 20
    m = S.m
    outer = st["slot"]
    S.box(u0, 0, z0 - 10, u1, depth, z0, "Trim", False)
    for i, k in enumerate((0.72, 0.42, 0.18)):
        S.box(u0 + 12, 0, z0 - 26 - i * 18, u0 + 28, depth * k, z0 - 10 - i * 18, "Wood", False)
        S.box(u1 - 28, 0, z0 - 26 - i * 18, u1 - 12, depth * k, z0 - 10 - i * 18, "Wood", False)
    S.box(u0, 0, z0 - 10, u1, depth, z1, outer, True, False)
    n = max(1, round((u1 - u0) / 105))
    for f in range(f0, f1):
        z = f * FLOOR_H
        zb, h = z + 88, st["win"][1]
        cw = (u1 - u0) / n
        for (a, b) in ((z, zb), (zb + h, z + FLOOR_H)):
            S.box(u0, 0, a, u1, depth, b, outer, False)
        for i in range(n + 1):
            u = u0 + i * cw
            S.box(max(u0, u - 9), depth - 14, zb, min(u1, u + 9), depth, zb + h, outer, False)
        for u in (u0, u1 - 14):
            S.box(u, 0, zb, u + 14, 16, zb + h, outer, False)
        for i in range(n):
            a, b = u0 + i * cw + (9 if i else 9), u0 + (i + 1) * cw - 9
            k = "Glass"
            S.box(a, depth - 9, zb, b, depth - 8, zb + h, k, False)
            for (p, q, r, s) in ((a, b, zb, zb + 5), (a, b, zb + h - 5, zb + h), ((a + b) / 2 - 2.5, (a + b) / 2 + 2.5, zb, zb + h), (a, b, zb + h * 0.66, zb + h * 0.66 + 5)):
                S.box(p, depth - 10, r, q, depth - 4, s, "Paint", False)
            S.box(a - 6, depth, zb - 5, b + 6, depth + 7, zb, "Trim", False)
        for u, s in ((u0, -1), (u1, 1)):   # side lights
            S.box(u + (0 if s < 0 else -9) + (8 if s < 0 else 0), 16, zb, u + (9 if s < 0 else -8), depth - 14, zb + h, "Glass", False)
            S.box(u + (3 if s < 0 else -7), 16, zb + h * 0.66, u + (7 if s < 0 else -3), depth - 14, zb + h * 0.66 + 5, "Paint", False)
    S.box(u0 - 8, 0, z1 - 20, u1 + 8, depth + 10, z1 - 8, "Trim", False)
    top = z1 + 34
    S.quad([(u0 - 12, 0, top), (u0 - 12, depth + 16, z1 - 8), (u1 + 12, depth + 16, z1 - 8), (u1 + 12, 0, top)][::-1], "RoofTile")
    S.quad([(u0 - 12, 0, z1 - 8), (u0 - 12, depth + 16, z1 - 8), (u0 - 12, 0, top)], "Trim")
    S.quad([(u1 + 12, 0, z1 - 8), (u1 + 12, 0, top), (u1 + 12, depth + 16, z1 - 8)], "Trim")


def cornice(m, w, d, z, n, sides):
    for s in sides:
        S = Side(m, s, w, d)
        for i in range(n):
            S.box(0, 0, z - 14 * (n - i), S.len, 8 + i * 8, z - 14 * (n - i - 1), "Trim", False)


def flat_roof(m, w, d, z, rnd, parapet=90, hatch=None, gaps=(), slot="Wall", dress=True):
    if hatch:
        slab_holes(m, 1, 1, w - 1, d - 1, z - 25, z, [hatch], "Concrete")
    else:
        m.box(1, 1, z - 25, w - 1, d - 1, z, "Concrete")
    for s in "fblr":
        S = Side(m, s, w, d)
        cur = 0.0
        for (a, b) in sorted((g[1], g[2]) for g in gaps if g[0] == s) + [(S.len, S.len)]:
            e0, e1 = (25.0 if s in "lr" and cur < 25 else 0.0), (25.0 if s in "lr" and a > S.len - 25 else 0.0)      # the side walls stop at the front and back
            S.box(cur + e0, -25, z, a - e1, 0, z + parapet - 6, slot)
            S.box(cur + e0 * 1.12, -28, z + parapet - 6, a - e1 * 1.12, 4, z + parapet, "Trim")
            cur = b
    if not dress:
        return
    keep = [(hatch[0] - 140, hatch[1] - 340, hatch[2] + 80, hatch[3] + 60)] if hatch else []

    def spot(hx, hy):
        for _ in range(20):
            x, y = rnd.uniform(60 + hx, w - 60 - hx), rnd.uniform(60 + hy, d - 60 - hy)
            if all(x + hx < k[0] or x - hx > k[2] or y + hy < k[1] or y - hy > k[3] for k in keep):
                keep.append((x - hx - 60, y - hy - 60, x + hx + 60, y + hy + 60))
                return x, y
        return None
    for _ in range(rnd.randint(1, 2)):     # chimneys
        p = spot(35, 35)
        if p:
            h = rnd.uniform(130, 210)
            m.box(p[0] - 30, p[1] - 30, z, p[0] + 30, p[1] + 30, z + h, "Brick")
            m.box(p[0] - 35, p[1] - 35, z + h, p[0] + 35, p[1] + 35, z + h + 8, "Concrete")
            for s in (-12, 12):
                m.cyl(p[0] + s, p[1], z + h + 8, z + h + 36, 9, "Rust", 8)
    if rnd.random() < 0.6:                 # water tank on a stand
        p = spot(75, 75)
        if p:
            for sx in (-50, 50):
                for sy in (-50, 50):
                    m.box(p[0] + sx - 4, p[1] + sy - 4, z, p[0] + sx + 4, p[1] + sy + 4, z + 50, "Rust", False)
            m.cyl(p[0], p[1], z + 50, z + 190, 68, "Paint", 14)
            m.cyl(p[0], p[1], z + 190, z + 212, 68, "Paint", 14, r2=20)
            m.box(p[0] - 60, p[1] - 60, z, p[0] + 60, p[1] + 60, z + 200, "Paint", True, False)
    for _ in range(rnd.randint(1, 3)):     # dishes, antennas
        p = spot(30, 30)
        if p:
            m.cyl(p[0], p[1], z, z + rnd.uniform(110, 230), 2.2, "Rust", 6)
            n = 12
            c = (p[0], p[1] - 14, z + 100)
            rim = [(c[0] + 38 * math.cos(i * 2 * math.pi / n), c[1] - 12, c[2] + 38 * math.sin(i * 2 * math.pi / n)) for i in range(n)]
            for i in range(n):
                m.poly([c, rim[i], rim[(i + 1) % n]], "Paint")
                m.poly([c, rim[(i + 1) % n], rim[i]], "Paint")
    for _ in range(rnd.randint(1, 3)):
        p = spot(55, 35)
        if p:
            m.box(p[0] - 48, p[1] - 26, z + 12, p[0] + 48, p[1] + 26, z + 90, "Paint")
            m.box(p[0] - 48, p[1] - 28, z, p[0] - 40, p[1] + 28, z + 12, "Rust", False)
            m.box(p[0] + 40, p[1] - 28, z, p[0] + 48, p[1] + 28, z + 12, "Rust", False)


def tile_roof(m, w, d, z, rnd, rise=170, eave=38):
    y0, y1, xm = -eave, d + eave, 8
    r = [(-xm, d / 2, z + rise), (w + xm, d / 2, z + rise)]
    a = [(-xm, y0, z - 6), (w + xm, y0, z - 6)]
    b = [(-xm, y1, z - 6), (w + xm, y1, z - 6)]
    m.poly([a[0], a[1], r[1], r[0]], "RoofTile", col=True)
    m.poly([b[1], b[0], r[0], r[1]], "RoofTile", col=True)
    lo = lambda p: (p[0], p[1], p[2] - 12)
    m.poly([lo(a[1]), lo(a[0]), lo(r[0]), lo(r[1])], "Wood")
    m.poly([lo(b[0]), lo(b[1]), lo(r[1]), lo(r[0])], "Wood")
    for i, x in ((0, -1), (1, 1)):         # verges: the ends of the roof
        for e in (a, b):
            q = [lo(e[i]), lo(r[i]), r[i], e[i]]; m.poly(q if (x > 0) == (e is a) else q[::-1], "Wood")
    for p, q in ((a[0], a[1]), (b[1], b[0])):
        m.poly([lo(p), lo(q), q, p], "Wood")
        s = -1 if p[1] < 0 else 1
        m.tube([(-xm, p[1] + s * 7, p[2] - 3), (w + xm, p[1] + s * 7, p[2] - 3)], 7, "Metal", 6)
    for x in (0, w):
        t = [(x, 0, z), (x, d / 2, z + rise * 0.92), (x, d, z)]
        m.poly(t if x else t[::-1], "Brick", col=True)
        m.poly(t[::-1] if x else t, "Brick")
    m.tube([(r[0][0], r[0][1], r[0][2] + 1), (r[1][0], r[1][1], r[1][2] + 1)], 9, "RoofTile", 6)
    for _ in range(2):
        x, y = rnd.uniform(120, w - 120), d / 2 + rnd.choice((-1, 1)) * rnd.uniform(90, 200)
        m.box(x - 28, y - 28, z, x + 28, y + 28, z + rise + 70, "Brick")
        m.box(x - 33, y - 33, z + rise + 70, x + 33, y + 33, z + rise + 78, "Concrete")


def slab_holes(m, x0, y0, x1, y1, z0, z1, holes, slot):
    """Floor slab with openings; thick slabs get a plastered ceiling underneath."""
    def piece(a, b, c, d):
        ceiling = z1 - z0 > 15 and c - a > 1 and d - b > 1
        m.box(a, b, z0, c, d, z1, slot, skip="d" if ceiling else "")
        if ceiling:
            m.poly([(a, b, z0), (a, d, z0), (c, d, z0), (c, b, z0)], "InteriorWall")
    ys = sorted({y0, y1} | {h[1] for h in holes} | {h[3] for h in holes})
    ys = [y for y in ys if y0 <= y <= y1]
    for ya, yb in zip(ys, ys[1:]):
        cur = x0
        for (a, b) in sorted((h[0], h[2]) for h in holes if h[1] < yb and h[3] > ya):
            piece(cur, ya, max(cur, a), yb)
            cur = max(cur, b)
        piece(cur, ya, x1, yb)


def cables(S, rnd, H):
    for _ in range(rnd.randint(1, 3)):
        z = rnd.uniform(330, 345)
        n, pts = 9, []
        for i in range(n):
            pts.append(S.p(S.len * i / (n - 1), 5 + rnd.uniform(0, 3), z - 9 * math.sin(math.pi * ((i * 2.0 / (n - 1)) % 1))))
        S.m.tube(pts, 1.3, "Dark", 4)
    u = rnd.uniform(60, S.len - 60)
    S.box(u - 18, 0, 150, u + 18, 14, 205, "Metal", False)
    S.pipe(u, 205, 335, 2.0, "Dark", 5)


# ------------------------------------------------------------------------------------------------ buildings

def shell(spec):
    """Closed building: full facades, one solid collision block. Corner variants also have a side facade."""
    rnd = random.Random(spec["seed"])
    m = Mesh()
    w, d, F = spec["w"], spec["d"], spec["floors"]
    st = STYLES[spec["style"]]
    H = F * FLOOR_H
    lit = spec.get("lit", 0.12)
    m.box(0, 0, 0, w, d, H, "Dark", True, False)
    faces = {"f": "street", "b": "yard", "l": "street" if spec["corner"] == "L" else "blank", "r": "street" if spec["corner"] == "R" else "blank"}
    for s, kind in faces.items():
        S = Side(m, s, w, d)
        if kind == "blank":
            wall_run(S, 0, H, [], "Brick" if rnd.random() < 0.5 else st["slot"], False)
            continue
        bays = []
        if kind == "street" and rnd.random() < st["bays"] and F >= 3:
            bw = rnd.choice((240, 300, 340)) if S.len > 760 else 240
            c = S.len / 2 if rnd.random() < 0.6 else rnd.choice((bw / 2 + 60, S.len - bw / 2 - 60))
            bays = [(c - bw / 2, c + bw / 2)]
        if kind == "street" and s == "f":
            ground_floor(S, spec, st, rnd)
        else:
            cols = columns(S.len, 330)
            z = 130
            ops = [(c, 80, z, z + 110) for c in cols]
            wall_run(S, 0, FLOOR_H, ops, "Brick" if kind == "yard" else st["slot"], False)
            for c in cols:
                window(S, c, z, 80, 110, rnd.choice(("board", "brick", "glass")), st, rnd)
        for f in range(1, F):
            here = bays if f < F - (1 if F > 3 and rnd.random() < 0.5 else 0) else []
            upper_floor(S, f, st, rnd, spec, bays, lit)
        for (a, b) in bays:
            bay(S, a, b, 1, F if F <= 4 else F - 1, st, rnd, lit)
            if F > 4:
                pass
        if st["band"]:
            for f in range(1, F):
                S.box(0, 0, f * FLOOR_H - 16, S.len, 5, f * FLOOR_H, "Trim", False)
        S.box(0, 0, 0, S.len, 5, 55, "Stone", False) if kind == "street" and spec["ground"] != "shop" and s != "f" else None
        S.pipe(26, 0, H, 5.5, "Metal")
        if kind == "street":
            cables(S, rnd, H)
        elif rnd.random() < 0.7:
            S.pipe(S.len - 60, 0, H + 60, 8, "Rust", 12)
            ac_unit(S, S.len / 2 + 130, FLOOR_H * rnd.randint(1, F - 1) + 70)
    sides = "f" + ("l" if spec["corner"] == "L" else "r" if spec["corner"] == "R" else "")
    cornice(m, w, d, H, st["cornice"], sides)
    if spec["roof"] == "tile":
        tile_roof(m, w, d, H, rnd)
    else:
        flat_roof(m, w, d, H, rnd, spec.get("parapet", 90), slot=st["slot"])
    return m


def stair_origin(w):
    return (w - T - 250.0, 300.0)


def penthouse(m, w, d, z, slot, rnd):
    """The stair comes out on the roof in its own little house with a steel door that stands open."""
    x0, y0 = stair_origin(w); a, b, c, e = x0 - 26, y0 - 150, x0 + 254, y0 + 426; h = 246
    door = (x0 + 128, x0 + 238)
    m.box(a, b, z, door[0], b + 14, z + h, slot); m.box(door[1], b, z, c, b + 14, z + h, slot); m.box(door[0], b, z + 218, door[1], b + 14, z + h, slot)
    m.box(a, b + 14, z, a + 14, e, z + h, slot); m.box(c - 14, b + 14, z, c, e, z + h, slot); m.box(a + 14, e - 14, z, c - 14, e, z + h, slot)
    m.box(a - 16, b - 22, z + h, c + 16, e + 16, z + h + 14, "Concrete"); m.box(a - 20, b - 26, z + h + 14, c + 20, e + 20, z + h + 19, "Metal", False)
    for x in door: m.box(x - 5, b - 4, z, x + 5, b + 16, z + 222, "Metal", False)
    m.box(door[0] - 5, b - 4, z + 216, door[1] + 5, b + 16, z + 224, "Metal", False)
    m.box(door[1] - 2, b - 106, z + 3, door[1] + 3, b - 2, z + 214, "Rust"); m.box(door[1] - 6, b - 96, z + 98, door[1] - 2, b - 78, z + 102, "Metal", False)
    m.box(x0, y0 - 5, z, x0 + 118, y0, z + 100, "InteriorWall")            # breast wall above the lower flight
    m.box(door[0] + 20, b - 6, z + 232, door[1] - 20, b, z + 244, "Metal", False)
    m.cyl(a + 60, y0 + 330, z + h + 18, z + h + 66, 13, "Metal", 12, False); m.cyl(a + 60, y0 + 330, z + h + 66, z + h + 78, 22, "Metal", 12, False, 6)


def stairwell(w):
    x0, y0 = stair_origin(w)
    return (x0, y0, x0 + 240, y0 + 400)


def stairs(m, w, f):
    """Two flights per floor (20 risers of 17), same sizes as the traversal gym."""
    x0, y0 = stair_origin(w)
    base, rise, tread, run = f * FLOOR_H, 17.0, 28.0, 280.0
    for i in range(10):
        t = base + (i + 1) * rise
        m.box(x0, y0 + i * tread, max(base, t - 40), x0 + 120, y0 + (i + 1) * tread, t, "Concrete")
        t = base + 170 + (i + 1) * rise
        m.box(x0 + 120, y0 + run - (i + 1) * tread, t - 40, x0 + 240, y0 + run - i * tread, t, "Concrete")
    m.box(x0, y0 + run, base + 145, x0 + 240, y0 + run + 120, base + 170, "Concrete")
    z1 = base + FLOOR_H - 25
    m.box(x0, y0 + 400, base, x0 + 240, y0 + 412, z1, "InteriorWall")
    m.box(x0 - 12, y0 + 120, base, x0, y0 + 412, z1, "InteriorWall")


def furnish(m, x0, y0, x1, y1, z, rnd, keep):
    def spot(hx, hy):
        for _ in range(14):
            x, y = rnd.uniform(x0 + hx, x1 - hx), rnd.uniform(y0 + hy, y1 - hy)
            if x1 - x0 > 2 * hx and y1 - y0 > 2 * hy and all(x + hx < k[0] or x - hx > k[2] or y + hy < k[1] or y - hy > k[3] for k in keep):
                keep.append((x - hx - 75, y - hy - 75, x + hx + 75, y + hy + 75))
                return x, y
    for kind in rnd.sample(("table", "sofa", "wardrobe", "bed", "crate"), 3):
        if kind == "table":
            p = spot(75, 45)
            if p:
                m.box(p[0] - 70, p[1] - 40, z + 71, p[0] + 70, p[1] + 40, z + 75, "Wood", False)
                m.box(p[0] - 70, p[1] - 40, z, p[0] + 70, p[1] + 40, z + 75, "Wood", True, False)
                for sx in (-64, 64):
                    for sy in (-34, 34):
                        m.box(p[0] + sx - 3, p[1] + sy - 3, z, p[0] + sx + 3, p[1] + sy + 3, z + 71, "Wood", False)
        elif kind == "sofa":
            p = spot(95, 45)
            if p:
                m.box(p[0] - 90, p[1] - 40, z + 8, p[0] + 90, p[1] + 40, z + 42, "Fabric")
                m.box(p[0] - 90, p[1] + 18, z + 42, p[0] + 90, p[1] + 40, z + 84, "Fabric")
                for s in (-90, 70):
                    m.box(p[0] + s, p[1] - 40, z + 42, p[0] + s + 20, p[1] + 18, z + 62, "Fabric", False)
        elif kind == "wardrobe":
            p = spot(62, 32)
            if p:
                m.box(p[0] - 60, p[1] - 28, z, p[0] + 60, p[1] + 28, z + 195, "Wood")
                m.box(p[0] - 1, p[1] - 30, z + 8, p[0] + 1, p[1] - 27, z + 190, "Dark", False)
        elif kind == "bed":
            p = spot(105, 50)
            if p:
                m.box(p[0] - 100, p[1] - 45, z + 14, p[0] + 100, p[1] + 45, z + 30, "Rust")
                m.box(p[0] - 98, p[1] - 43, z + 30, p[0] + 98, p[1] + 43, z + 50, "Fabric")
                m.box(p[0] - 104, p[1] - 45, z, p[0] - 100, p[1] + 45, z + 95, "Rust", False)
        else:
            p = spot(45, 45)
            if p:
                m.box(p[0] - 38, p[1] - 38, z, p[0] + 38, p[1] + 38, z + 72, "Wood")


def house(spec):
    """Enterable house with the measured interior: hallway, stairs on the right, side rooms; the stairs go on up to a stair house on the roof."""
    rnd = random.Random(spec["seed"])
    m = Mesh()
    w, d, F = spec["w"], spec["d"], spec["floors"]
    st = dict(STYLES[spec["style"]], louvre=False)
    H = F * FLOOR_H
    for s, ops in spec["openings"].items():
        S = Side(m, s, w, d)
        for f in range(F):
            z = f * FLOOR_H
            o = [(q["u"], 110, z, z + 220) if q["kind"] == "door" else (q["u"], 120, z + 90, z + 300) for q in ops if q["floor"] == f]
            wall_run(S, z, z + FLOOR_H, o, "Stone" if f == 0 and s == "f" else st["slot"], True, True)
            for q in ops:
                if q["floor"] != f:
                    continue
                if q["kind"] == "door":
                    for e in (-1, 1):
                        S.box(q["u"] + e * 61 - 6, -20, z, q["u"] + e * 61 + 6, 5, z + 226, "Trim", False)
                    S.box(q["u"] - 67, -20, z + 220, q["u"] + 67, 5, z + 232, "Trim", False)
                    if s == "f":
                        S.box(q["u"] - 90, 0, z + 252, q["u"] + 90, 70, z + 262, "Trim", False)
                else:
                    window(S, q["u"], z + 90, 120, 210, "open", st, rnd)
        for f in range(1, F):
            S.box(0, 0, f * FLOOR_H - 16, S.len, 5, f * FLOOR_H, "Trim", False)
        S.pipe(18, 0, H, 5.5, "Metal")
    S = Side(m, "f", w, d)
    cables(S, rnd, H)
    if spec.get("sign") is not None:
        sign(S, w * 0.5 - 150, w * 0.5 + 150, 268, 322, 12, spec["sign"], True)
    cornice(m, w, d, H, 2, "f")
    m.box(T, T, -8, w - T, d - T, 1, "FloorTile")
    sw = stairwell(w)
    for f in range(1, F):
        slab_holes(m, T, T, w - T, d - T, f * FLOOR_H - 25, f * FLOOR_H, [sw], "FloorWood" if f % 2 else "FloorTile")
    for f in range(F):
        stairs(m, w, f)
    if not spec.get("flat"):                    # flats of their own: interior.py
        sx = stair_origin(w)[0]
        py = d * 0.5
        for f in range(F):
            z0, z1 = f * FLOOR_H, (f + 1) * FLOOR_H - 25
            cur = T
            for c in (w * 0.25, w * 0.5):
                m.box(cur, py - 6, z0, c - 60, py + 6, z1, "InteriorWall")
                m.box(c - 60, py - 6, z0 + 230, c + 60, py + 6, z1, "InteriorWall")
                cur = c + 60
            m.box(cur, py - 6, z0, sx - 14, py + 6, z1, "InteriorWall")
            keep = [(w * 0.5 - 100, 0, w * 0.5 + 100, d), (w * 0.25 - 80, py - 130, w * 0.25 + 80, py + 130), (sx - 130, 0, w, d)]
            furnish(m, T + 40, T + 120, w * 0.5 - 100, py - 40, z0, rnd, list(keep))
            furnish(m, T + 40, py + 40, w * 0.5 - 100, d - T - 120, z0, rnd, list(keep))
    flat_roof(m, w, d, H, rnd, 100, hatch=sw, gaps=spec.get("gaps", ()), slot=st["slot"])
    penthouse(m, w, d, H, st["slot"], rnd)
    return m
