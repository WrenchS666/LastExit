"""
LAST EXIT - the inside of the enterable houses: real flats instead of empty rooms.

One plan per floor (frame of kit.house, cm): a hall from the front door to the back door, stairs on its right, two rooms on the left,
a wet room behind the stairs. Every room gets its own walls (paper, tiles, paint), floor, skirting, doors, curtains, radiators and
furniture: what is built of flat parts and smooth lofts is modelled here, the rest are scans placed by build_interiors.py.
interior(spec, f) -> (Mesh, [(scan, x, y, z, yaw, solid)])
"""
import math
import random

from kit import FLOOR_H, GRAIN, T, Mesh, grain, stair_origin

HALLW, DOOR, DH = 100.0, 120.0, 230.0


# -------------------------------------------------------------------------------------------- pieces
def bevel(m, x0, y0, z0, x1, y1, z1, slot, b=1.2, col=False, bottom=False):
    """Box with its edges broken: catches the light like a real one."""
    if x1 < x0: x0, x1 = x1, x0
    if y1 < y0: y0, y1 = y1, y0
    b = min(b, (x1 - x0) / 3, (y1 - y0) / 3, (z1 - z0) / 3); start = len(m.polys)
    X, Y, Z = (x0, x0 + b, x1 - b, x1), (y0, y0 + b, y1 - b, y1), (z0, z0, z1 - b, z1)
    q = m.poly
    q([(X[1], Y[0], Z[1]), (X[2], Y[0], Z[1]), (X[2], Y[0], Z[2]), (X[1], Y[0], Z[2])], slot); q([(X[2], Y[3], Z[1]), (X[1], Y[3], Z[1]), (X[1], Y[3], Z[2]), (X[2], Y[3], Z[2])], slot)
    q([(X[3], Y[1], Z[1]), (X[3], Y[2], Z[1]), (X[3], Y[2], Z[2]), (X[3], Y[1], Z[2])], slot); q([(X[0], Y[2], Z[1]), (X[0], Y[1], Z[1]), (X[0], Y[1], Z[2]), (X[0], Y[2], Z[2])], slot)
    q([(X[1], Y[1], Z[3]), (X[2], Y[1], Z[3]), (X[2], Y[2], Z[3]), (X[1], Y[2], Z[3])], slot)
    if bottom: q([(X[1], Y[0], Z[0]), (X[0], Y[1], Z[0]), (X[0], Y[2], Z[0]), (X[1], Y[3], Z[0]), (X[2], Y[3], Z[0]), (X[3], Y[2], Z[0]), (X[3], Y[1], Z[0]), (X[2], Y[0], Z[0])], slot)
    # edges: four upright, four on top
    q([(X[2], Y[0], Z[1]), (X[3], Y[1], Z[1]), (X[3], Y[1], Z[2]), (X[2], Y[0], Z[2])], slot); q([(X[3], Y[2], Z[1]), (X[2], Y[3], Z[1]), (X[2], Y[3], Z[2]), (X[3], Y[2], Z[2])], slot)
    q([(X[1], Y[3], Z[1]), (X[0], Y[2], Z[1]), (X[0], Y[2], Z[2]), (X[1], Y[3], Z[2])], slot); q([(X[0], Y[1], Z[1]), (X[1], Y[0], Z[1]), (X[1], Y[0], Z[2]), (X[0], Y[1], Z[2])], slot)
    q([(X[1], Y[0], Z[2]), (X[2], Y[0], Z[2]), (X[2], Y[1], Z[3]), (X[1], Y[1], Z[3])], slot); q([(X[2], Y[3], Z[2]), (X[1], Y[3], Z[2]), (X[1], Y[2], Z[3]), (X[2], Y[2], Z[3])], slot)
    q([(X[3], Y[1], Z[2]), (X[3], Y[2], Z[2]), (X[2], Y[2], Z[3]), (X[2], Y[1], Z[3])], slot); q([(X[0], Y[2], Z[2]), (X[0], Y[1], Z[2]), (X[1], Y[1], Z[3]), (X[1], Y[2], Z[3])], slot)
    if slot in GRAIN: m.polys[start:] = [(v, s, grain(v, s, (x1 - x0, y1 - y0, z1 - z0), (x0, y0, z0))) for v, s, _ in m.polys[start:]]
    if col: m.box(x0, y0, z0, x1, y1, z1, slot, True, False)


def loft(m, rings, slot, close0=False, close1=False):
    """Skin through rings of equal length (each counter-clockwise from above, going up): smooth ware."""
    n = len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for i in range(n): j = (i + 1) % n; m.poly([a[i], a[j], b[j], b[i]], slot)
    if close0: m.poly(list(reversed(rings[0])), slot)
    if close1: m.poly(list(rings[-1]), slot)


def oval(cx, cy, z, rx, ry, n=20, p=2.0, back=None):
    """Super-ellipse; back: flattens the side towards -y at this distance."""
    out = []
    for i in range(n):
        a = 2 * math.pi * i / n; c, s = math.cos(a), math.sin(a)
        x, y = cx + rx * math.copysign(abs(c) ** (2 / p), c), cy + ry * math.copysign(abs(s) ** (2 / p), s)
        out.append((x, max(y, cy - back) if back is not None else y, z))
    return out


class Place:
    """Local frame against a wall: u along the wall (to the right when one looks at it from the room), v into the room."""

    def __init__(self, m, o, side):
        self.m, self.o, self.side = m, o, side

    def p(self, u, v, z):
        x, y = self.o
        return {"y0": (x - u, y + v, z), "y1": (x + u, y - v, z), "x0": (x + v, y + u, z), "x1": (x - v, y - u, z)}[self.side]

    def yaw(self): return {"y0": 0.0, "y1": 180.0, "x0": -90.0, "x1": 90.0}[self.side]

    def box(self, u0, v0, z0, u1, v1, z1, slot, b=1.2, col=False):
        a, c = self.p(u0, v0, z0), self.p(u1, v1, z1); bevel(self.m, *a, *c, slot, b, col, True)

    def flat(self, u0, v0, z0, u1, v1, z1, slot, col=False):
        a, c = self.p(u0, v0, z0), self.p(u1, v1, z1); self.m.box(min(a[0], c[0]), min(a[1], c[1]), z0, max(a[0], c[0]), max(a[1], c[1]), z1, slot, col)

    def tube(self, pts, r, slot, n=6): self.m.tube([self.p(*q) for q in pts], r, slot, n)

    def loft(self, rings, slot, c0=False, c1=False):
        R = [[self.p(*q) for q in r] for r in rings]
        # u is mirrored on two of the walls' frames: keep the rings counter-clockwise.
        (ax, ay, _), (bx, by, _), (cx, cy, _) = R[0][0], R[0][len(R[0]) // 3], R[0][2 * len(R[0]) // 3]
        if (bx - ax) * (cy - ay) - (by - ay) * (cx - ax) < 0: R = [list(reversed(r)) for r in R]
        loft(self.m, R, slot, c0, c1)


def door(m, axis, c, at, z, rnd, ajar=None, w=DOOR, slot="DoorWood"):
    """Frame in a 12 cm wall and a panelled leaf that stands open. axis "x": wall runs along x at y = at."""
    P = (lambda u, v, h: (c + u, at + v, h)) if axis == "x" else (lambda u, v, h: (at + v, c + u, h))
    def bx(u0, v0, z0, u1, v1, z1, s, b=.8): bevel(m, *P(u0, v0, z0), *P(u1, v1, z1), s, b, False, True)
    h = w / 2; bx(-h, -7.6, z - 1, h, 7.6, z + 1.2, "DarkWood", .5)
    for e in (-1, 1):
        bx(e * h, -7, z, e * (h - 3), 7, z + DH, "WhiteWood"); bx(e * (h - 2), -8.4, z, e * (h + 7), -6, z + DH - 1, "WhiteWood"); bx(e * (h - 2), 6, z, e * (h + 7), 8.4, z + DH - 1, "WhiteWood")
    bx(-h, -7, z + DH - 3, h, 7, z + DH, "WhiteWood")
    for v in ((-8.4, -6), (6, 8.4)): bx(-h - 7, v[0], z + DH - 1, h + 7, v[1], z + DH + 7, "WhiteWood")
    if ajar is None or ajar == 0: return
    s, hinge = (1 if ajar > 0 else -1), (-h + 4 if rnd.random() < .5 else h - 4); d = 1 if hinge < 0 else -1; L = w - 10
    a = math.radians(abs(ajar)); du, dv = d * math.cos(a), s * math.sin(a); nu, nv = -dv, du
    W = lambda t, n, q: P(hinge + du * t + nu * n, s * 6 + dv * t + nv * n, q)
    def slab(t0, t1, n0, n1, z0, z1, sl):
        A = [W(t0, n0, z0), W(t1, n0, z0), W(t1, n1, z0), W(t0, n1, z0)]; B = [(x, y, z1) for x, y, _ in A]
        if (A[1][0] - A[0][0]) * (A[2][1] - A[0][1]) - (A[1][1] - A[0][1]) * (A[2][0] - A[0][0]) < 0: A.reverse(); B.reverse()
        for i in range(4): j = (i + 1) % 4; m.poly([A[i], A[j], B[j], B[i]], sl)
        m.poly(B, sl); m.poly(A[::-1], sl)
    slab(0, L, -2, 2, z + 1, z + DH - 5, slot)
    for (t0, t1, z0, z1) in ((12, L / 2 - 4, 20, 92), (L / 2 + 4, L - 12, 20, 92), (12, L / 2 - 4, 106, 206), (L / 2 + 4, L - 12, 106, 206)):
        for n0, n1 in ((2, 3), (-3, -2)):
            slab(t0, t1, n0, n1, z + z0, z + z0 + 3, slot); slab(t0, t1, n0, n1, z + z1 - 3, z + z1, slot); slab(t0, t0 + 3, n0, n1, z + z0 + 3, z + z1 - 3, slot); slab(t1 - 3, t1, n0, n1, z + z0 + 3, z + z1 - 3, slot)
    for n in (-1, 1): m.tube([W(L - 6, n * 2, z + 100), W(L - 6, n * 6.5, z + 100), W(L - 17, n * 6.5, z + 100)], .9, "Chrome", 6)


def lining(m, side, at, a0, a1, z0, z1, holes, slot, tile=None):
    """Thin skin on one wall of a room with holes (centre, width, bottom, top) along the wall."""
    def put(p, q, h0, h1):
        if q - p < 1 or h1 - h0 < 1: return
        f = {"y0": [(q, at, h0), (p, at, h0), (p, at, h1), (q, at, h1)], "y1": [(p, at, h0), (q, at, h0), (q, at, h1), (p, at, h1)], "x0": [(at, p, h0), (at, q, h0), (at, q, h1), (at, p, h1)], "x1": [(at, q, h0), (at, p, h0), (at, p, h1), (at, q, h1)]}[side]
        k = 0 if side in ("y0", "y1") else 1; m.poly(f, slot, [(v[k] / 100, v[2] / 100) for v in f])
    cur = a0
    for (c, w, b, t) in sorted(holes):
        l, r = max(c - w / 2, a0), min(c + w / 2, a1)
        if r <= a0 or l >= a1: continue
        put(cur, l, z0, z1); put(l, r, z0, min(max(b, z0), z1)); put(l, r, max(min(t, z1), z0), z1); cur = r
    put(cur, a1, z0, z1)


# -------------------------------------------------------------------------------------------- furniture that is not scanned
def radiator(P, u, z, rnd):
    n = 11
    for i in range(n): a = u - n * 4 + i * 8; P.box(a + .8, 6, z + 14, a + 7.2, 16, z + 72, "WhitePaint", 2.2)
    for h in (20, 66): P.tube([(u - n * 4 - 2, 11, z + h), (u + n * 4 + 2, 11, z + h)], 2.2, "WhitePaint")
    P.tube([(u + n * 4 + 2, 11, z + 20), (u + n * 4 + 7, 11, z + 20), (u + n * 4 + 7, 11, z)], 1.3, "WhitePaint")


def curtains(P, u, z, w, rnd, slot):
    """Rail and two lengths of cloth, one of them half torn down."""
    top = z + 312; P.tube([(u - w / 2 - 26, 13, top), (u + w / 2 + 26, 13, top)], 1.4, "Brass")
    for s in (-1, 1):
        wide, low = rnd.uniform(26, 58), z + rnd.uniform(6, 60); n = 22; sag = rnd.uniform(0, 34) if rnd.random() < .35 else 0; a = u + s * (w / 2 + 22)
        c = [(a - s * wide * i / n, 13 + 4.2 * math.sin(i * 1.9 + s) + 1.4 * math.sin(i * .7)) for i in range(n + 1)]
        for i in range(n):
            (u0, v0), (u1, v1) = c[i], c[i + 1]; t0, t1 = top - 2 - sag * i / n, top - 2 - sag * (i + 1) / n
            f = [P.p(u0, v0 * 1.12, low), P.p(u1, v1 * 1.12, low), P.p(u1, v1, t1), P.p(u0, v0, t0)]; uv = [(i / n * wide * 1.6 / 100, 0), ((i + 1) / n * wide * 1.6 / 100, 0), ((i + 1) / n * wide * 1.6 / 100, 3), (i / n * wide * 1.6 / 100, 3)]
            P.m.poly(f, slot, uv); P.m.poly(f[::-1], slot, uv[::-1])


def kitchen(P, u0, u1, z, rnd, things):
    """Run of base units with a worktop, wall units, sink, room for the scanned stove. Returns the stove's place."""
    n = max(3, int((u1 - u0) // 60)); W = (u1 - u0) / n; stove = rnd.randrange(1, n) if n > 3 else n - 1; sink = 0 if stove > 1 else n - 1
    for i in range(n):
        a, b = u0 + i * W, u0 + (i + 1) * W
        if i != stove:
            P.flat(a, 5, z, b, 52, z + 9, "Dark"); P.box(a, 0, z + 9, b, 56, z + 87, "KitchenWood", .4)
            if i != sink and rnd.random() < .4:                                        # drawers
                for q, h in ((11, 20), (33, 24), (59, 26)): o = rnd.choice((0, 0, 0, 14)); P.box(a + 1.2, 54 + (o and -20), z + q, b - 1.2, 58.2 + o, z + q + h, "KitchenDoor", .9); P.tube([(a + W / 2 - 7, 58 + o, z + q + h - 6), (a + W / 2 - 7, 61 + o, z + q + h - 6), (a + W / 2 + 7, 61 + o, z + q + h - 6), (a + W / 2 + 7, 58 + o, z + q + h - 6)], .6, "Chrome")
            else:
                P.box(a + 1.2, 56, z + 11, b - 1.2, 58.2, z + 85, "KitchenDoor", .9); P.box(a + 7, 58, z + 18, b - 7, 58.9, z + 78, "KitchenDoor", .5); P.tube([(b - 6, 58, z + 62), (b - 6, 61, z + 62), (b - 6, 61, z + 78), (b - 6, 58, z + 78)], .6, "Chrome")
            if i == sink:
                P.box(a, 0, z + 87, b, 9, z + 91, "Worktop", .8); P.box(a, 51, z + 87, b, 61, z + 91, "Worktop", .8); P.box(a, 9, z + 87, a + 7, 51, z + 91, "Worktop", .3); P.box(b - 7, 9, z + 87, b, 51, z + 91, "Worktop", .3)
                c = (a + b) / 2; r = [oval(c, 30, z + h, (W / 2 - 7) * k, 21 * k, 20, 5) for h, k in ((91.6, 1.04), (91.8, 1.0), (91, .97), (79, .90), (75.5, .80), (75, .3))]; P.loft([list(reversed(q)) for q in r], "Steel")
                P.loft([list(reversed(oval(c, 30, z + 75, (W / 2 - 7) * .3, 6.3, 20, 2))), list(reversed(oval(c, 30, z + 74.6, 2, 2, 20)))], "Dark", False, True)
                P.tube([(c, 6, z + 90), (c, 6, z + 113), (c, 10, z + 118), (c, 21, z + 116), (c, 23, z + 111)], 1.3, "Chrome", 8)
                for e in (-1, 1): P.tube([(c + e * 8, 6, z + 90), (c + e * 8, 6, z + 95)], 1.9, "Chrome", 8)
            else: P.box(a, 0, z + 87, b, 61, z + 91, "Worktop", .8)
        else: things.append(("electric_stove", *P.p((a + b) / 2, 31, z)[:2], z, P.yaw(), True))
        if i == stove:
            P.loft([oval((a + b) / 2, 22, z + h, W / 2 * k, 22 * k2, 16, 8) for h, k, k2 in ((158, 1, 1), (164, 1, 1), (184, .35, .4), (300, .35, .4))], "Steel", True)
        elif rnd.random() < .85:
            P.box(a, 0, z + 145, b, 31, z + 218, "KitchenWood", .4); o = rnd.random() < .2
            if o: P.flat(a + 2, 2, z + 147, b - 2, 30.8, z + 216, "Dark"); P.box(a, 31, z + 146, a + 2.2, 31 + W - 3, z + 217, "KitchenDoor", .6)
            else: P.box(a + 1.2, 31, z + 146.5, b - 1.2, 33.2, z + 216.5, "KitchenDoor", .9); P.box(a + 7, 33, z + 154, b - 7, 33.8, z + 209, "KitchenDoor", .5); P.tube([(a + 6, 33, z + 152), (a + 6, 36, z + 152), (a + 6, 36, z + 166), (a + 6, 33, z + 166)], .6, "Chrome")
    P.m.box(*[f(q) for f in (min, max) for q in ()], *(lambda a, c: (min(a[0], c[0]), min(a[1], c[1]), z, max(a[0], c[0]), max(a[1], c[1]), z + 91))(P.p(u0, 0, z), P.p(u1, 60, z)), "Wood", True, False)
    for _ in range(3): u = rnd.uniform(u0 + 14, u1 - 14); things.append((rnd.choice(("pot_enamel_01", "brass_pan_01", "russian_food_cans_01", "bleach_bottle", "vintage_electric_kettle", "all_purpose_cleaner")), *P.p(u, rnd.uniform(18, 38), z)[:2], z + 91.2, rnd.uniform(0, 360), False)) if abs(u - (u0 + (stove + .5) * W)) > W * .8 and abs(u - (u0 + (sink + .5) * W)) > W * .7 else None


def fridge(P, u, z, rnd):
    P.box(u - 32, 3, z + 5, u + 32, 58, z + 172, "Enamel", 3, True); P.flat(u - 28, 6, z, u + 28, 52, z + 5, "Dark")
    a = rnd.random() < .5
    if a: P.flat(u - 28, 56, z + 12, u + 28, 58.6, z + 116, "Dark"); P.box(u + 31, 59, z + 8, u + 36, 59 + 60, z + 120, "Enamel", 2.4)
    else: P.box(u - 32, 59, z + 8, u + 32, 64, z + 120, "Enamel", 2.4); P.box(u - 28, 64, z + 78, u - 25, 67.5, z + 112, "Chrome", 1)
    P.box(u - 32, 59, z + 122, u + 32, 64, z + 172, "Enamel", 2.4); P.box(u - 28, 64, z + 126, u - 25, 67.5, z + 146, "Chrome", 1)


def toilet(P, u, z):
    b = [(0, .52, .66, 26), (3, .56, .70, 26), (12, .44, .60, 27), (24, .60, .72, 28), (34, .92, .94, 31), (39, 1, 1, 32)]
    P.loft([oval(u, y, z + h, 18 * k, 25 * q, 24, 2.3) for h, k, q, y in b], "Ceramic")
    P.loft([oval(u, 32, z + h, 18 * k, 25 * k, 24, 2.3) for h, k in ((39, 1), (40, .97), (39.5, .74), (32, .62), (24, .34))], "Ceramic")
    P.loft([oval(u, 32, z + 23.9 + 1.8, 6.6, 9, 24, 2.3), oval(u, 32, z + 26, .4, .4, 24)], "Dark")
    for h0, h1 in ((40.4, 42.6),): P.loft([oval(u, 32, z + h0, 19, 26, 24, 2.3), oval(u, 32, z + h1, 18.6, 25.6, 24, 2.3), oval(u, 33, z + h1, 11.5, 17, 24, 2.2), oval(u, 33, z + h0, 11.5, 17, 24, 2.2)], "WhitePlastic")
    P.box(u - 18, 1, z + 43, u + 18, 5, z + 82, "WhitePlastic", 1.6); P.box(u - 20, 0, z + 62, u + 20, 17, z + 98, "Ceramic", 3); P.box(u - 21, 0, z + 98, u + 21, 18.4, z + 101.5, "Ceramic", 1.6)
    P.tube([(u, 9, z + 101), (u, 9, z + 103.6)], 2.2, "Chrome", 10); P.m.box(*(lambda a, c: (min(a[0], c[0]), min(a[1], c[1]), z, max(a[0], c[0]), max(a[1], c[1]), z + 44))(P.p(u - 18, 0, z), P.p(u + 18, 56, z)), "Ceramic", True, False)


def basin(P, u, z, things):
    P.loft([oval(u, 24, z + h, 29 * k, 22 * q, 24, 3.2, 24) for h, k, q in ((68, .42, .5), (74, .78, .8), (80, .97, .97), (84, 1, 1))], "Ceramic", True)
    P.loft([oval(u, 25, z + h, 29 * k, 22 * k, 24, 3.2, 24) for h, k in ((84, 1), (85, .97), (83.5, .84), (76, .66), (73, .3))], "Ceramic", False, True)
    P.loft([oval(u, 16, z + h, 9 * k, 8 * k, 16, 2.4) for h, k in ((0, 1.2), (4, 1), (50, .8), (70, 1.2))], "Ceramic")
    P.tube([(u, 7, z + 84), (u, 7, z + 97), (u, 11, z + 100), (u, 18, z + 98)], 1.4, "Chrome", 8)
    for e in (-1, 1): P.tube([(u + e * 10, 7, z + 84), (u + e * 10, 7, z + 90)], 2, "Chrome", 8)
    P.box(u - 27, 0, z + 118, u + 27, 1.4, z + 188, "WhiteWood", .6); P.flat(u - 25, 1.4, z + 120, u + 25, 1.8, z + 186, "Mirror"); P.box(u - 25, 0, z + 106, u + 25, 12, z + 107.6, "GlassShelf", .4)


def tub(P, u, z, L=160):
    c, r = 37, []
    for h, k, q in ((2, .90, .84), (20, .95, .92), (48, 1.0, 1.0), (55, 1.0, 1.0)): r.append(oval(u, c, z + h, L / 2 * k, 36 * q, 28, 7))
    P.loft(r, "Ceramic", True)
    P.loft([oval(u, c, z + h, (L / 2 - i) * 1.0, 36 - i, 28, p) for h, i, p in ((55, 0, 7), (57, 1.2, 7), (57, 5, 7), (54, 7, 6), (36, 10, 5), (20, 15, 4.4), (16, 22, 4), (15.5, 32, 3))], "Ceramic", False, True)
    P.tube([(u - L / 2 + 14, 2, z + 72), (u - L / 2 + 14, 13, z + 74), (u - L / 2 + 14, 15, z + 70)], 1.8, "Chrome", 8)
    for e in (-9, 9): P.tube([(u - L / 2 + 14 + e, 1, z + 76), (u - L / 2 + 14 + e, 6, z + 76)], 2.4, "Chrome", 8)
    P.tube([(u - L / 2 + 14, 1, z + 78), (u - L / 2 + 14, 3, z + 180), (u - L / 2 + 14, 22, z + 194), (u - L / 2 + 14, 30, z + 188)], .9, "Chrome", 6)
    P.m.box(*(lambda a, k: (min(a[0], k[0]), min(a[1], k[1]), z, max(a[0], k[0]), max(a[1], k[1]), z + 56))(P.p(u - L / 2, 0, z), P.p(u + L / 2, 73, z)), "Ceramic", True, False)


def bed(P, u, z, rnd, double):
    """Head at the wall: board, box, mattress, crumpled blanket, pillows."""
    w, L = (150, 200) if double else (94, 198); h = w / 2; cloth = rnd.choice(("LinenBlue", "LinenRed", "LinenGrey"))
    P.box(u - h - 3, 1, z, u + h + 3, 6, z + 104, "DarkWood", 1.4); P.box(u - h + 4, 6, z + 44, u + h - 4, 7.6, z + 96, "DarkWood", 1)
    P.box(u - h - 3, L + 4, z, u + h + 3, L + 9, z + 52, "DarkWood", 1.4)
    for e in (-1, 1): P.box(u + e * (h + 2), 6, z + 18, u + e * h, L + 4, z + 36, "DarkWood", .8)
    P.box(u - h + .5, 7, z + 26, u + h - .5, L + 3, z + 50, "Mattress", 5)
    for i in range(2 if double else 1):
        c = u + ((-1, 1)[i] * w / 4 if double else rnd.uniform(-8, 8)); v = 30 + rnd.uniform(-3, 8)
        P.loft([oval(c, v, z + 49 + q, 32 * k, 20 * k, 20, 3.4) for q, k in ((0, .9), (4, 1.0), (9, .93), (12.5, .66), (13.6, .3))], "Mattress", False, True)
    n, k = 16, 14; v0 = rnd.uniform(62, 96); r = [rnd.uniform(0, 6.28) for _ in range(8)]
    def q(i, j):
        s, t = i / n, j / k; a = (s - .5) * (w + 26); v = v0 + (L + 1 - v0) * t + 6 * math.sin(3.1 * s * 2 + r[0]) * (1 - t)
        z1 = z + 51.6 + 2.4 * math.sin(9 * s + 5 * t + r[1]) + 1.8 * math.sin(14 * t - 6 * s + r[2]) + 5 * math.exp(-((t - .06) / .05) ** 2)
        over = max(0, abs(a) - h + 1); return (u + math.copysign(min(abs(a), h + 3 + over * .10), a), v, z1 - over * 1.55)
    G = [[P.p(*q(i, j)) for j in range(k + 1)] for i in range(n + 1)]
    for i in range(n):
        for j in range(k):
            f = [G[i][j], G[i + 1][j], G[i + 1][j + 1], G[i][j + 1]]; uv = [(i / n * 1.6, j / k * 1.4), ((i + 1) / n * 1.6, j / k * 1.4), ((i + 1) / n * 1.6, (j + 1) / k * 1.4), (i / n * 1.6, (j + 1) / k * 1.4)]
            (ax, ay, _), (bx, by, _), (cx, cy, _) = f[0], f[1], f[2]
            if (bx - ax) * (cy - ay) - (by - ay) * (cx - ax) < 0: f.reverse(); uv.reverse()
            P.m.poly(f, cloth, uv)
    P.m.box(*(lambda a, c: (min(a[0], c[0]), min(a[1], c[1]), z, max(a[0], c[0]), max(a[1], c[1]), z + 54))(P.p(u - h - 3, 0, z), P.p(u + h + 3, L + 9, z)), "Wood", True, False)


def wardrobe(P, u, z, rnd, w=150):
    P.box(u - w / 2, 2, z, u + w / 2, 58, z + 214, "DarkWood", 1.2, True); P.box(u - w / 2 - 3, 0, z + 214, u + w / 2 + 3, 62, z + 219, "DarkWood", 1.2)
    n = 3; W = w / n
    for i in range(n):
        a = u - w / 2 + i * W
        if i == 1 and rnd.random() < .6:
            P.flat(a + 3, 56, z + 13, a + W - 1, 58.5, z + 208, "Dark"); P.box(a, 58, z + 10, a + 2.4, 58 + W - 3, z + 210, "DarkWood", .7)
        else:
            P.box(a + 1, 58, z + 10, a + W - 1, 60.6, z + 210, "DarkWood", .8); P.box(a + 7, 60.4, z + 18, a + W - 7, 61.4, z + 120, "DarkWood", .5); P.box(a + 7, 60.4, z + 128, a + W - 7, 61.4, z + 202, "DarkWood", .5); P.tube([(a + W - 5, 60, z + 104), (a + W - 5, 63, z + 104)], 1.3, "Brass", 8)


def rug(m, cx, cy, z, w, d, rnd):
    a = rnd.uniform(-7, 7); c, s = math.cos(math.radians(a)), math.sin(math.radians(a)); n = 10; g = {}
    for i in range(n + 1):
        for j in range(n + 1):
            x, y = (i / n - .5) * w, (j / n - .5) * d; g[i, j] = (cx + x * c - y * s, cy + x * s + y * c, z + 1.1 + .5 * math.sin(i * 1.7 + j) + (3.4 if (i, j) == (n, n) else 0))
    for i in range(n):
        for j in range(n): m.poly([g[i, j], g[i + 1, j], g[i + 1, j + 1], g[i, j + 1]], "Rug", [(p / n, q / n) for p, q in ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))])


def lamp(m, x, y, ztop, on, rnd):
    m.cyl(x, y, ztop - 3, ztop, 6, "WhitePlastic", 12, False); m.tube([(x, y, ztop - 3), (x + 1, y, ztop - 46)], .5, "Dark", 4)
    prof = ((46, 4), (49, 10), (58, 19), (66, 23)); r = [[(x + 1 + q * math.cos(a * math.pi / 9), y + q * math.sin(a * math.pi / 9), ztop - h) for a in range(18)] for h, q in reversed(prof)]
    loft(m, r, "Enamel"); loft(m, [list(reversed(q)) for q in reversed(r)], "Enamel"); m.cyl(x + 1, y, ztop - 62, ztop - 52, 4, "Lamp" if on else "WhitePlastic", 10, False, 2.4)


def litter(m, x0, y0, x1, y1, z, rnd, n):
    """Papers and plaster that came down."""
    for _ in range(n):
        x, y, a = rnd.uniform(x0 + 20, x1 - 20), rnd.uniform(y0 + 20, y1 - 20), rnd.uniform(0, 6.28); w, h = (14.8, 21) if rnd.random() < .6 else (30, 21); c, s = math.cos(a), math.sin(a); f = [(x + p * c - q * s, y + p * s + q * c, z + .5 + rnd.uniform(0, .9)) for p, q in ((-w, -h), (w, -h), (w, h), (-w, h))]
        m.poly([(p[0] * .5 + x * .5, p[1] * .5 + y * .5, p[2]) for p in f], "Paper", [(0, 0), (1, 0), (1, 1), (0, 1)])
    for _ in range(n):
        x, y, r, k = rnd.uniform(x0 + 15, x1 - 15), rnd.uniform(y0 + 15, y1 - 15), rnd.uniform(2, 9), rnd.randint(4, 6); b = rnd.uniform(0, 6); p = [(x + r * rnd.uniform(.6, 1.1) * math.cos(b + i * 6.283 / k), y + r * rnd.uniform(.6, 1.1) * math.sin(b + i * 6.283 / k)) for i in range(k)]; h = rnd.uniform(1, 3.4)
        loft(m, [[(*q, z) for q in p], [(x + (q[0] - x) * .86, y + (q[1] - y) * .86, z + h) for q in p]], "InteriorWall", False, True)


# -------------------------------------------------------------------------------------------- the flat
def interior(spec, f):
    """Everything inside one floor of a house except the shell, the stairs and the slabs."""
    rnd = random.Random(spec["seed"] * 31 + f * 7); m, things = Mesh(), []; w, d, F = spec["w"], spec["d"], spec["floors"]
    z, top = f * FLOOR_H + 1.0, (f + 1) * FLOOR_H - 25.0 if f < F - 1 else (f + 1) * FLOOR_H - 25.0
    sx = stair_origin(w)[0]; cl, cr = w / 2 - HALLW, w / 2 + HALLW; yc = d * .5 + rnd.choice((-30, 10, 40))
    # openings of the outer walls per side in room coordinates (position along x or y, width, bottom, top)
    ops = {s: [] for s in "fblr"}
    for s, os_ in spec["openings"].items():
        for o in os_:
            if o["floor"] != f: continue
            c = {"f": o["u"], "b": w - o["u"], "l": d - o["u"], "r": o["u"]}[s]; ops[s].append((c, 110, z, z + 219) if o["kind"] == "door" else (c, 120, z + 89, z + 299))
    # partitions
    def wall_x(y, x0, x1, doors):
        cur = x0
        for c in sorted(doors): m.box(cur, y - 6, z - 1, c - DOOR / 2, y + 6, top, "InteriorWall"); m.box(c - DOOR / 2, y - 6, z + DH, c + DOOR / 2, y + 6, top, "InteriorWall"); cur = c + DOOR / 2
        m.box(cur, y - 6, z - 1, x1, y + 6, top, "InteriorWall")
    def wall_y(x, y0, y1, doors):
        cur = y0
        for c in sorted(doors): m.box(x - 6, cur, z - 1, x + 6, c - DOOR / 2, top, "InteriorWall"); m.box(x - 6, c - DOOR / 2, z + DH, x + 6, c + DOOR / 2, top, "InteriorWall"); cur = c + DOOR / 2
        m.box(x - 6, cur, z - 1, x + 6, y1, top, "InteriorWall")
    d1, d2, d3 = yc - rnd.uniform(110, 190), yc + rnd.uniform(110, 190), 890.0
    wall_y(cl, T, d - T, [d1, d2]); wall_x(yc, T, cl - 6, []); wall_y(cr, 700, d - T, [d3]); wall_x(706, cr + 6, sx - 12, [])
    door(m, "y", d1, cl, z, rnd, -rnd.uniform(70, 100)); door(m, "y", d2, cl, z, rnd, -rnd.uniform(60, 105)); door(m, "y", d3, cr, z, rnd, rnd.uniform(70, 95) if rnd.random() < .8 else 0)
    H = lambda c: (c, DOOR + 14, z, z + DH + 7)
    main = ("living", "kitchen") if f == 0 else rnd.choice((("bedroom", "living"), ("bedroom", "study"), ("bedroom", "bedroom")))
    rooms = [(main[0], T, T, cl - 6, yc - 6, dict(y0=ops["f"], y1=[], x0=ops["l"], x1=[H(d1)])), (main[1], T, yc + 6, cl - 6, d - T, dict(y0=[], y1=ops["b"], x0=ops["l"], x1=[H(d2)])),
             ("bath", cr + 6, 712, w - T, d - T, dict(y0=[], y1=ops["b"], x0=[H(d3)], x1=ops["r"]))]
    lamps = []
    for kind, x0, y0, x1, y1, holes in rooms:
        wet = kind in ("bath", "kitchen"); paper = {"living": rnd.choice(("PaperA", "PaperB")), "bedroom": rnd.choice(("PaperC", "PaperB", "PaperA")), "study": "PaintGreen", "kitchen": "PaintCream", "bath": "PaintCream"}[kind]
        for side, at, a0, a1 in (("y0", y0 + .7, x0, x1), ("y1", y1 - .7, x0, x1), ("x0", x0 + .7, y0, y1), ("x1", x1 - .7, y0, y1)):
            tz = z + (205 if kind == "bath" else 150 if kind == "kitchen" else 0)
            if wet: lining(m, side, at, a0, a1, z, tz, holes[side], "WallTile")
            lining(m, side, at, a0, a1, tz, top, holes[side], paper)
            P = Place(m, {"y0": (x1, y0), "y1": (x0, y1), "x0": (x0, y0), "x1": (x1, y1)}[side], side); L = a1 - a0
            U = (lambda c, s=side: {"y0": x1 - c, "y1": c - x0, "x0": c - y0, "x1": y1 - c}[s])
            if not wet:                                                       # skirting and a rail under the ceiling
                cur = 0
                for (c, ww, b, t) in sorted(((U(h[0]), *h[1:]) for h in holes[side] if h[2] < z + 10 and a0 < h[0] < a1)): P.box(cur, 0, z, c - ww / 2, 2.4, z + 12, "WhiteWood", .8); cur = c + ww / 2
                P.box(cur, 0, z, L, 2.4, z + 12, "WhiteWood", .8)
            P.box(0, 0, top - 7, L, 5, top, "WhiteWood", 2)
            for (c, ww, b, t) in holes[side]:
                if b > z + 40 and a0 + 40 < c < a1 - 40:
                    if kind != "bath" and not (kind == "kitchen" and side == "y1"): radiator(P, U(c), z, rnd)
                    if kind not in ("bath", "kitchen") and rnd.random() < .85: curtains(P, U(c), z, 120, rnd, rnd.choice(("CurtainA", "CurtainB")))
                    P.box(U(c) - 66, 0, z + 86, U(c) + 66, 14, z + 89.4, "WhiteWood", 1)
        fl = {"living": "Parquet", "bedroom": rnd.choice(("Parquet", "Carpet")), "study": "Parquet", "kitchen": "Lino", "bath": "FloorTile"}[kind]
        m.poly([(x0, y0, z + .4), (x1, y0, z + .4), (x1, y1, z + .4), (x0, y1, z + .4)], fl); m.poly([(x0, y1, top - .4), (x1, y1, top - .4), (x1, y0, top - .4), (x0, y0, top - .4)], "Ceiling")
        on = rnd.random() < (.62 if spec.get('style') == 'farm' else .33); lamp(m, (x0 + x1) / 2, (y0 + y1) / 2, top, on, rnd)
        if on: lamps.append(((x0 + x1) / 2, (y0 + y1) / 2, top - 75))
        furnish(m, things, kind, x0, y0, x1, y1, z, rnd, holes, d1 if y0 < yc - 10 else d2)
        litter(m, x0, y0, x1, y1, z + .4, rnd, 4 if kind != "bath" else 2)
    # hall and stairwell: panelling below, paper above, a ceiling, boards; then runner, coats, pictures, meter box
    paper, xl, xr, zt = rnd.choice(("PaperB", "PaperA", "PaintGreen")), cl + 6.7, w - T - .7, top + 25 if f < F - 1 else top
    def panelled(side, at, a0, a1, holes, zt=top):
        lining(m, side, at, a0, a1, z + 98, zt, holes, paper); lining(m, side, at, a0, a1, z, z + 98, holes, "KitchenDoor")
        P = Place(m, {"y0": (a1, at), "y1": (a0, at), "x0": (at, a0), "x1": (at, a1)}[side], side); U = {"y0": lambda c: a1 - c, "y1": lambda c: c - a0, "x0": lambda c: c - a0, "x1": lambda c: a1 - c}[side]
        for e in (-.7, a1 - a0 - .9): P.box(e, -.75, z, e + 1.6, .9, zt - 1, "WhiteWood", .3)                         # bead over the edge of the panelling
        cur, cuts = 0.0, sorted((U(h[0]) - h[1] / 2, U(h[0]) + h[1] / 2, h[2]) for h in holes)
        for (p0, p1, bot) in cuts + [(a1 - a0, a1 - a0, 0)]:
            if p0 - cur > 4:
                P.box(cur, 0, z + 95, p0, 4, z + 99, "WhiteWood", 1); P.box(cur, 0, z, p0, 2.4, z + 14, "WhiteWood", .8); k = max(1, round((p0 - cur) / 62)); g = (p0 - cur) / k
                for i in range(k): (g > 24) and P.box(cur + i * g + 7, 0, z + 21, cur + (i + 1) * g - 7, 1.5, z + 88, "KitchenDoor", 1.4)
            cur = max(cur, p1)
    panelled("x0", xl, T, d - T, [H(d1), H(d2)]); panelled("y0", T + .7, xl, xr, [o for o in ops["f"] if xl < o[0] < xr]); panelled("y1", d - T - .7, xl, cr - 6, [o for o in ops["b"] if xl < o[0] < cr])
    panelled("x1", xr, T, 700, [o for o in ops["r"] if o[0] < 700], zt); panelled("x1", cr - 6.7, 712, d - T, [H(d3)]); panelled("y1", 699.3, cr + 6, sx - 12, []); panelled("x1", sx - 12.7, 424, 700, [])
    for r in ((xl - 1, T, sx, d - T), (sx, T, xr + .7, 300)):
        r = (r[0], r[1], min(r[2], cr - 6) if r[3] > 712 else r[2], r[3]); m.poly([(r[0], r[3], top - .4), (r[2], r[3], top - .4), (r[2], r[1], top - .4), (r[0], r[1], top - .4)], "Ceiling"); m.poly([(r[0], r[1], z + .4), (r[2], r[1], z + .4), (r[2], r[3], z + .4), (r[0], r[3], z + .4)], "Parquet" if f or spec.get("style") == "farm" else "FloorTile")
    m.poly([(cr - 6, 700, top - .4), (sx - 12, 700, top - .4), (sx - 12, T, top - .4), (cr - 6, T, top - .4)], "Ceiling"); m.poly([(cr - 6, T, z + .4), (sx - 12, T, z + .4), (sx - 12, 700, z + .4), (cr - 6, 700, z + .4)], "Parquet" if f or spec.get("style") == "farm" else "FloorTile")
    rug(m, w / 2, d * .36, z + .2, 92, 300, rnd)
    P = Place(m, (cl + 6, T), "x0"); s = d2 + 110 if d2 + 230 < d - T else 60
    P.box(s, 0, z + 168, s + 92, 2.4, z + 180, "DarkWood", .8)
    for i in range(4): P.tube([(s + 12 + i * 23, 2, z + 173), (s + 12 + i * 23, 8, z + 171), (s + 12 + i * 23, 9, z + 176)], .8, "Brass", 6)
    P.box(70, 0, z + 150, 104, 11, z + 196, "Metal", .8)
    for y in (d1 - 95, d2 + 95): things.append((rnd.choice(("hanging_picture_frame_01", "hanging_picture_frame_02", "hanging_picture_frame_03")), cl + 7, y, z + 158, -90, False))
    if f == 0: things.append((rnd.choice(("side_table_01", "ClassicConsole_01")), cr + 60, 684, z, 180, True))
    litter(m, cl + 20, T, cr - 10, d - T, z + .4, rnd, 6); lamp(m, w / 2, d * .32, top, False, rnd)
    return m, things, lamps


def furnish(m, things, kind, x0, y0, x1, y1, z, rnd, holes, door_y):
    """Furniture stands where people put it: along the walls, clear of the door (it is in the x1 wall of the left rooms, x0 of the wet room)."""
    W, D = x1 - x0, y1 - y0; front = y0 < 100; far = "y1" if front else "y0"   # the inner wall without windows
    A = Place(m, (x1, y0) if far == "y0" else (x0, y1), far)                    # along the inner wall
    B = Place(m, (x0, y0), "x0")                                                # along the party wall
    Au = (lambda x: x1 - x) if far == "y0" else (lambda x: x - x0)
    side_open = any(y0 < h[0] < y1 for h in holes["x0"]) and kind != "bath"; keep = D * .30 if front else D * .70   # where a window in the party wall is
    if kind == "living":
        things.append((rnd.choice(("Sofa_01", "sofa_02", "sofa_03")), *A.p(Au(x0 + W * .42), 52, z)[:2], z, A.yaw(), True))
        things.append((rnd.choice(("CoffeeTable_01", "small_wooden_table_01")), *A.p(Au(x0 + W * .42), 150, z)[:2], z, A.yaw() + rnd.uniform(-9, 9), True)); rug(m, *A.p(Au(x0 + W * .42), 165, z)[:2], z, min(W * .72, 260), 170, rnd)
        O = Place(m, (x1, y0) if front else (x0, y1), "y0" if front else "y1"); ou = lambda x: (x1 - x) if front else (x - x0)
        tx = x0 + W - 62 if W > 300 else x0 + W * .8
        things.append((rnd.choice(("modern_wooden_cabinet", "drawer_cabinet")), *B.p(D * (.5 if side_open else .55) - (0 if front else D * .1), 26, z)[:2], z, -90, True)); things.append(("Television_01", *B.p(D * (.5 if side_open else .55) - (0 if front else D * .1), 28, z)[:2], "top", -90 + rnd.uniform(-12, 12), False))
        things.append((rnd.choice(("ArmChair_01", "modern_arm_chair_01", "Rockingchair_01")), x0 + W * .70, y0 + D * (.36 if front else .66), z, rnd.uniform(120, 240) if front else rnd.uniform(-60, 60), True))
        things.append(("potted_plant_01", x0 + 34, y0 + 36 if front else y1 - 36, z, rnd.uniform(0, 360), False)); things.append(("vintage_grandfather_clock_01" if rnd.random() < .4 else "Shelf_01", *A.p(Au(x1 - 42), 24, z)[:2], z, A.yaw(), True))
        things.append(("fancy_picture_frame_01", *A.p(Au(x0 + W * .42), 1.5, z)[:2], z + 160, A.yaw(), False)); things.append(("throw_pillows_01", *A.p(Au(x0 + W * .30), 46, z)[:2], z + 46, A.yaw(), False))
    elif kind == "kitchen":
        kitchen(B, 72 if not front else 8, D - 8 if not front else D - 72, z, rnd, things) if not side_open else kitchen(A, Au(x1 - 62) if far == "y1" else Au(x1 - 62), (Au(x0 + 8)), z, rnd, things) if Au(x0 + 8) > Au(x1 - 62) else kitchen(A, Au(x0 + 8), Au(x1 - 62), z, rnd, things)
        if not side_open: fridge(B, 36, z, rnd)
        cx, cy = x0 + W * .66, y0 + D * .62; things.append((rnd.choice(("dining_table", "WoodenTable_01")), cx, cy, z, 90 + rnd.uniform(-6, 6), True))
        for a in (-1, 1): things.append((rnd.choice(("dining_chair_02", "WoodenChair_01", "painted_wooden_chair_01")), cx + rnd.uniform(-22, 22), cy + a * 92, z, (0 if a < 0 else 180) + rnd.uniform(-40, 40), False))
        things.append(("tea_set_01", cx, cy, "top", rnd.uniform(0, 360), False)); things.append(("plastic_broom", x1 - 16, y0 + 14, z, 20, False))
    elif kind == "bedroom":
        dbl = W > 330; u = Au(x0 + (92 if dbl else 66)); bed(A, u, z, rnd, dbl); e = x0 + (92 + 110 if dbl else 66 + 82)
        if e < x1 - 30: things.append((rnd.choice(("ClassicNightstand_01", "painted_wooden_nightstand")), *A.p(Au(e), 26, z)[:2], z, A.yaw(), True)); things.append((rnd.choice(("alarm_clock_01", "desk_lamp_arm_01", "cassette_player")), *A.p(Au(e), 24, z)[:2], "top", A.yaw() + 15, False))
        k = Place(m, (x1, y1), "x1"); ys = y0 + 84 if front else y1 - 84
        if abs(ys - door_y) > 150: wardrobe(k, y1 - ys, z, rnd, 132)
        else: things.append(("vintage_cabinet_01", x0 + 34, ys, z, -90, True))
        rug(m, x0 + W * .55, y0 + D * (.42 if front else .58), z, 170, 120, rnd); things.append(("ornate_mirror_01", x0 + 3, y0 + D * (.45 if front else .5), z + 150, -90, False)) if not side_open else None
        things.append((rnd.choice(("WoodenChair_01", "GreenChair_01")), x0 + W * .3, y0 + (70 if front else D - 70), z, rnd.uniform(0, 360), False))
    elif kind == "study":
        things.append((rnd.choice(("SchoolDesk_01", "metal_office_desk", "WoodenTable_02")), *A.p(Au(x0 + W * .4), 46, z)[:2], z, A.yaw(), True)); things.append(("desk_lamp_arm_01", *A.p(Au(x0 + W * .4) + 34, 34, z)[:2], "top", A.yaw(), False)); things.append(("boombox", *A.p(Au(x0 + W * .4) - 26, 30, z)[:2], "top", A.yaw(), False))
        things.append((rnd.choice(("SchoolChair_01", "WoodenChair_01")), *A.p(Au(x0 + W * .4), 112, z)[:2], z, A.yaw() + 180 + rnd.uniform(-30, 30), False))
        for i in range(2): things.append(("wooden_bookshelf_worn", x0 + 22, y0 + D * .5 + (i - .5) * 104, z, -90, True)) if not side_open else None
        things.append(("Ottoman_01", x0 + W * .72, y0 + D * (.25 if front else .75), z, rnd.uniform(0, 90), False)); things.append(("book_encyclopedia_set_01", x0 + W * .55, y0 + D * .5, z, rnd.uniform(0, 360), False)); rug(m, x0 + W * .5, y0 + D * .5, z, 200, 140, rnd)
    else:                                                                       # wet room: the door is in x0
        tub(Place(m, (x0, y1), "y1"), min(W - 84, 84 + 60) if W > 260 else W / 2, z, min(160, W - 8)) if not any(x0 < h[0] < x1 for h in holes["y1"]) or True else None
        K = Place(m, (x1, y0), "y0"); toilet(K, 34, z); basin(K, 98, z, things); things.append(("bleach_bottle", x1 - 66, y0 + 14, z, 40, False)); things.append(("plunger", x1 - 8 - 6, y0 + 62, z, 0, False))
        rug(m, x0 + W * .5, y0 + D * .52, z, 78, 52, rnd)
