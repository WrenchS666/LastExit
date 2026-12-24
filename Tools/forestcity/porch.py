"""
LAST EXIT - white weatherboard houses with a veranda for the woods of Grayhollow: every board, sash bar and baluster is there.

farmhouse(spec) -> Mesh in the frame of kit.house (front to -y, cm); z = 0 is the floor inside, the ground lies LIFT lower.
spec: w, d, floors 2, openings as in layout.HOUSES, seed, wing (closed gabled wing on the right that comes forward), works (scaffold).
"""
import math
import random

from interior import bevel
from kit import FLOOR_H, T, Mesh, Side, slab_holes, stairs, stairwell, wall_run

LIFT, PORCH, BOARD = 46.0, 250.0, 13.6


def clad(S, u0, u1, z0, z1, ops, rnd, limit=None):
    """Weatherboards: each one leans on the one below; a few are gone or hang by a nail."""
    n = int(math.ceil((z1 - z0) / BOARD))
    for i in range(n):
        a, b = z0 + i * BOARD, min(z0 + (i + 1) * BOARD + 1.2, z1)
        l, r = (u0, u1) if limit is None else limit(a, b)
        cur, seg = l, []
        for (c, w, lo, hi) in sorted(ops):
            if hi > a + 1 and lo < b - 1 and c + w / 2 > l and c - w / 2 < r: seg.append((cur, c - w / 2)); cur = c + w / 2
        seg.append((cur, r))
        for (p, q) in seg:
            if q - p < 2: continue
            k = p
            while k < q - 1:                                   # boards are 2.6 .. 4.4 m long
                e = min(q, k + rnd.uniform(260, 440)); e = q if q - e < 50 else e; f = rnd.random(); g = 0 if f > .018 else rnd.uniform(3, 14); t = 0.0 if f > .06 else rnd.uniform(-1.2, 1.2)
                if f < .007: k = e; continue
                sh = rnd.random()
                S.quad([(k + .15, 2.7, a - g), (e - .15, 2.7, a - g + t), (e - .15, .7, b - g + t), (k + .15, .7, b - g)], "Clapboard", [((k + sh * 700) / 100, (a + sh * 900) / 100), ((e + sh * 700) / 100, (a + sh * 900) / 100), ((e + sh * 700) / 100, (b + sh * 900) / 100), ((k + sh * 700) / 100, (b + sh * 900) / 100)])
                S.quad([(k + .15, .4, a - g), (e - .15, .4, a - g + t), (e - .15, 2.7, a - g + t), (k + .15, 2.7, a - g)], "Clapboard")
                k = e


def bx(S, u0, v0, z0, u1, v1, z1, slot="TrimWhite", b=.8):
    a, c = S.p(u0, v0, z0), S.p(u1, v1, z1); bevel(S.m, *a, *c, slot, b, False, True)


def casing(S, c, zb, w, h, sill=True):
    k = 13
    for e in (-1, 1): bx(S, c + e * w / 2, -1, zb - (0 if sill else 0), c + e * (w / 2 + k), 5, zb + h + 2)
    bx(S, c - w / 2 - k - 2, -1, zb + h, c + w / 2 + k + 2, 6, zb + h + 15); bx(S, c - w / 2 - k - 5, -1, zb + h + 15, c + w / 2 + k + 5, 10, zb + h + 18.5)
    if sill: bx(S, c - w / 2 - k - 4, -12, zb - 5, c + w / 2 + k + 4, 11, zb); bx(S, c - w / 2 - k, 0, zb - 15, c + w / 2 + k, 4, zb - 5)
    for e in (-1, 1): S.box(c + e * w / 2, -T, zb, c + e * (w / 2 - 2.4), 0, zb + h, "TrimWhite", False)          # lining of the reveal
    S.box(c - w / 2, -T, zb + h - 2.4, c + w / 2, 0, zb + h, "TrimWhite", False)


def sash(S, c, z0, w, h, nx, ny, v=-9, glass="Glass", gone=0.0, rnd=None):
    """One sash with its bars."""
    a, b = c - w / 2, c + w / 2
    for (p, q, r, s) in ((a, z0, a + 5, z0 + h), (b - 5, z0, b, z0 + h), (a + 5, z0, b - 5, z0 + 6), (a + 5, z0 + h - 5, b - 5, z0 + h)): S.box(p, v, q, r, v + 4, s, "TrimWhite", False)
    for i in range(1, nx): u = a + w * i / nx; S.box(u - 1.1, v + .6, z0 + 6, u + 1.1, v + 3.4, z0 + h - 5, "TrimWhite", False)
    for j in range(1, ny): z = z0 + h * j / ny; S.box(a + 5, v + .6, z - 1.1, b - 5, v + 3.4, z + 1.1, "TrimWhite", False)
    for i in range(nx):
        for j in range(ny):
            if rnd and rnd.random() < gone: continue
            p, q, r, s = a + w * i / nx, z0 + h * j / ny, a + w * (i + 1) / nx, z0 + h * (j + 1) / ny
            S.quad([(r, v + 1.6, q), (p, v + 1.6, q), (p, v + 1.6, s), (r, v + 1.6, s)], glass)
            S.quad([(p, v + 2, q), (r, v + 2, q), (r, v + 2, s), (p, v + 2, s)], glass, [(p / 100, q / 100), (r / 100, q / 100), (r / 100, s / 100), (p / 100, s / 100)])


def window(S, c, zb, w, h, kind, rnd):
    casing(S, c, zb, w, h)
    if kind == "open": sash(S, c, zb + h * .70, w, h * .30, 3, 1, rnd=rnd, gone=.35); return
    m = h * .5; sash(S, c, zb, w, m + 2, 3, 2, -13); sash(S, c, zb + m - 2, w, h - m + 2, 3, 2, -9)
    S.quad([(c - w / 2, -20, zb), (c + w / 2, -20, zb), (c + w / 2, -20, zb + h), (c - w / 2, -20, zb + h)], "WindowGlow" if kind == "lit" else "Dark", [(1, 0), (0, 0), (0, 1), (1, 1)])


def shingles(m, a, b, c, d, slot="Shingle", thick=9.0, col=True):
    """Roof surface a b (eave) c d (ridge) as rows that overlap, with its edge and underside."""
    lerp = lambda p, q, t: tuple(p[i] + (q[i] - p[i]) * t for i in range(3)); L = math.dist(a, d); n = max(4, int(L / 24)); W = math.dist(a, b)
    for i in range(n):
        t0, t1 = i / n, min(1, (i + 1.12) / n); p, q, r, s = lerp(a, d, t0), lerp(b, c, t0), lerp(b, c, t1), lerp(a, d, t1); up = lambda v, h: (v[0], v[1], v[2] + h)
        m.poly([up(p, 2.2), up(q, 2.2), up(r, .2), up(s, .2)], slot, [(0, t0 * L / 100), (W / 100, t0 * L / 100), (W / 100, t1 * L / 100), (0, t1 * L / 100)]); m.poly([p, q, up(q, 2.2), up(p, 2.2)], slot)
    lo = [(v[0], v[1], v[2] - thick) for v in (a, b, c, d)]; m.poly([lo[3], lo[2], lo[1], lo[0]], "TrimWhite")
    for p, q, r, s in ((a, b, lo[1], lo[0]), (b, c, lo[2], lo[1]), (d, a, lo[0], lo[3])): m.poly([p, s, r, q][::1] if False else [s, r, q, p], "TrimWhite")
    if col:
        for f in ([a, b, c, d], [lo[3], lo[2], lo[1], lo[0]]): m.col.append(f)


def gable_roof(m, x0, y0, x1, y1, z, rise, along="x", eave=48, rake=34):
    """Two slopes over a rectangle; returns the height of the ridge."""
    if along == "x":
        yc, k = (y0 + y1) / 2, rise / ((y1 - y0) / 2); lo = z - k * eave
        shingles(m, (x0 - rake, y0 - eave, lo), (x1 + rake, y0 - eave, lo), (x1 + rake, yc, z + rise), (x0 - rake, yc, z + rise)); shingles(m, (x1 + rake, y1 + eave, lo), (x0 - rake, y1 + eave, lo), (x0 - rake, yc, z + rise), (x1 + rake, yc, z + rise))
        m.beam((x0 - rake, yc, z + rise + 5), (x1 + rake, yc, z + rise + 5), 26, 6, "Shingle", False)
        for y, s in ((y0 - eave, -1), (y1 + eave, 1)):
            m.box(x0 - rake, y - 2, lo - 16, x1 + rake, y + 2, lo - 2, "TrimWhite", False); g = y + s * 8; m.tube([(x0 - rake, g, lo - 6), ((x0 + x1) / 2, g, lo - 5), (x1 + rake, g, lo - 9)], 6, "TrimWhite", 7)
    else:
        xc, k = (x0 + x1) / 2, rise / ((x1 - x0) / 2); lo = z - k * eave
        shingles(m, (x1 + eave, y0 - rake, lo), (x1 + eave, y1 + rake, lo), (xc, y1 + rake, z + rise), (xc, y0 - rake, z + rise)); shingles(m, (x0 - eave, y1 + rake, lo), (x0 - eave, y0 - rake, lo), (xc, y0 - rake, z + rise), (xc, y1 + rake, z + rise))
        m.beam((xc, y0 - rake, z + rise + 5), (xc, y1 + rake, z + rise + 5), 26, 6, "Shingle", False)
        for x, s in ((x0 - eave, -1), (x1 + eave, 1)): m.box(x - 2, y0 - rake, lo - 16, x + 2, y1 + rake, lo - 2, "TrimWhite", False); m.tube([(x + s * 8, y0 - rake, lo - 6), (x + s * 8, y1 + rake, lo - 9)], 6, "TrimWhite", 7)


def corner(S, H, z0=-LIFT + 16):
    for e, s in ((0, 1), (S.len, -1)): bx(S, e - s * 4, -2, z0, e + s * 15, 4.6, H)


def tag(S, u, z, w, i):
    """Spray paint: cell i of the 4 x 4 graffiti sheet."""
    h = w / 2; x, y = (i % 4) / 4, 1 - (i // 4 + 1) / 4
    S.quad([(u, 3.0, z), (u + w, 3.0, z), (u + w, 3.0, z + h), (u, 3.0, z + h)], "Graffiti", [(x + .25, y), (x, y), (x, y + .25), (x + .25, y + .25)])


def railing(m, p, q, z, rnd, gate=None):
    """Hand rail with square balusters between two posts on the deck."""
    L = math.dist(p, q); d = ((q[0] - p[0]) / L, (q[1] - p[1]) / L); at = lambda t, h: (p[0] + d[0] * t, p[1] + d[1] * t, h)
    for h, w, t in ((z + 92, 11, 5), (z + 84, 6, 5), (z + 16, 6, 6)): m.beam(at(0, h), at(L, h), w, t, "TrimWhite", False)
    n = int(L / 12.5)
    for i in range(1, n):
        if rnd.random() < .06: continue
        t = L * i / n; x, y, _ = at(t, 0); k = rnd.uniform(-5, 5) if rnd.random() < .07 else 0
        m.beam((x, y, z + 11), (x + d[0] * k, y + d[1] * k, z + 81), 3.6, 3.6, "TrimWhite", False)
    nx, ny = -d[1] * 4, d[0] * 4; a, b = at(0, z), at(L, z); m.box(min(a[0], b[0]) - abs(nx), min(a[1], b[1]) - abs(ny), z, max(a[0], b[0]) + abs(nx), max(a[1], b[1]) + abs(ny), z + 92, "TrimWhite", True, False)


def post(m, x, y, z0, z1, dirs):
    bevel(m, x - 8, y - 8, z0, x + 8, y + 8, z1, "TrimWhite", 1.4); bevel(m, x - 11, y - 11, z0, x + 11, y + 11, z0 + 22, "TrimWhite", 1.4); bevel(m, x - 11, y - 11, z1 - 12, x + 11, y + 11, z1, "TrimWhite", 1.4)
    for dx, dy in dirs: m.beam((x + dx * 6, y + dy * 6, z1 - 56), (x + dx * 48, y + dy * 48, z1 - 11), 7, 8, "TrimWhite", False)
    m.box(x - 8, y - 8, z0, x + 8, y + 8, z1, "TrimWhite", True, False)


def deck(m, x0, y0, x1, y1, z, rnd):
    n = int((x1 - x0) / 14.4); w = (x1 - x0) / n
    for i in range(n): a = x0 + i * w; s = rnd.uniform(-.5, .5); bevel(m, a + .35, y0 - rnd.uniform(0, 1.6), z - 4, a + w - .35, y1, z + s, "Deck", .4)
    m.poly([(x0, y1, z - 4), (x1, y1, z - 4), (x1, y0, z - 4), (x0, y0, z - 4)], "Deck")
    for x in (x0 + 3, x1 - 7): m.box(x, y0 + 9, z - 22, x + 4, y1, z - 4, "TrimWhite", False); m.box(x + 1, y0 + 9, -LIFT - 30, x + 3, y1, z - 20, "SkirtWood", False)
    m.box(x0, y0 + 5, z - 22, x1, y0 + 9, z - 4, "TrimWhite", False); m.box(x0, y0, -LIFT - 60, x1, y1, z, "Deck", True, False)
    k = int((x1 - x0) / 11)
    for i in range(k): a = x0 + (x1 - x0) * i / k; m.box(a + .6, y0 + 9, -LIFT - 30, a + (x1 - x0) / k - .6, y0 + 11, z - 20, "SkirtWood", False)


def steps(m, xc, w, y, s, z, n=3):
    """Wooden steps down to the ground; s: -1 towards -y."""
    for i in range(1, n + 1):
        t = z - i * LIFT / (n + 1); y0, y1 = y + s * (i - 1) * 30, y + s * i * 30; bevel(m, xc - w / 2, min(y0, y1), t - 4.5, xc + w / 2, max(y0, y1) + (2 if s > 0 else 0), t, "Deck", .6, False, True); m.box(xc - w / 2 + 6, min(y0, y1) + 2, -LIFT - 30, xc + w / 2 - 6, max(y0, y1) - 2, t - 4.5, "SkirtWood", False); m.box(xc - w / 2, min(y0, y1), -LIFT - 40, xc + w / 2, max(y0, y1), t, "Deck", True, False)
    for e in (-1, 1): x = xc + e * (w / 2 + 6); post(m, x, y + s * n * 30, -LIFT - 10, z + 58, ()); m.beam((x, y, z + 92), (x, y + s * n * 30, z + 50), 9, 5, "TrimWhite", False); m.beam((x, y, z + 14), (x, y + s * n * 30, z - 28), 6, 6, "TrimWhite", False)


def scaffold(m, x0, y0, x1, y1, floors, rnd):
    """Tubes, planks, and a stair up to the first lift."""
    g = -LIFT; nx = max(2, round((x1 - x0) / 210)); H = floors * 200 + 110
    X = [x0 + (x1 - x0) * i / nx for i in range(nx + 1)]
    for x in X:
        for y in (y0, y1): m.cyl(x, y, g - 20, g + H + rnd.uniform(-30, 60), 2.5, "Galva", 8, True); m.cyl(x, y, g, g + 3, 9, "Galva", 8, False)
        for f in range(1, floors + 1): m.tube([(x, y0 - 14, g + f * 200 - 7), (x, y1 + 14, g + f * 200 - 7)], 2.4, "Galva", 7)
    for y in (y0, y1):
        for f in range(1, floors + 1):
            for h in (-13, 50, 100): m.tube([(x0 - 18, y, g + f * 200 + h), (x1 + 18, y, g + f * 200 + h)], 2.4, "Galva", 7) if h < 0 or y == y0 else None
    for i in range(nx): m.tube([(X[i], y0 - 3, g + 20), (X[i + 1], y0 - 3, g + 195)], 2.2, "Galva", 6) if i % 2 == 0 else None
    for f in range(1, floors + 1):
        z = g + f * 200; n = int((y1 - y0) / 24)
        for i in range(n): a = y0 + i * (y1 - y0) / n; bevel(m, x0 - rnd.uniform(4, 26), a + .8, z - 4, x1 + rnd.uniform(4, 26), a + (y1 - y0) / n - .8, z, "Deck", .5, False, True)
        m.box(x0 - 10, y0, z - 8, x1 + 10, y1, z, "Deck", True, False)
    n = 11; run = 300                                        # flight along the outside, down to the right
    for i in range(n): t = (i + .5) / n; m.box(x1 + 12 + run * t - 14, y0 + 8, g + 200 * (1 - t) - 4, x1 + 12 + run * t + 14, y0 + 78, g + 200 * (1 - t), "Galva", True)
    for y in (y0 + 6, y0 + 80): m.beam((x1 + 8, y, g + 204), (x1 + 16 + run, y, g - 4), 4, 16, "Galva", False); m.tube([(x1 + 8, y, g + 290), (x1 + 16 + run, y, g + 88)], 2.0, "Galva", 6); [m.tube([(x1 + 12 + run * q, y, g + 200 * (1 - q)), (x1 + 12 + run * q, y, g + 200 * (1 - q) + 88)], 1.8, "Galva", 6) for q in (.02, .5, .98)]


def wing(rnd, W=640, D=1000, F=2, lit=.45):
    """Closed gabled wing: a solid block with windows on all free sides."""
    m, H = Mesh(), F * FLOOR_H - 18; rise = 300
    for s in "fblr":
        S = Side(m, s, W, D); ops = []
        for f in range(F):
            cs = [S.len * .5] if s in "fb" and f == 9 else [S.len * .28, S.len * .72] if S.len < 800 else [S.len * .2, S.len * .5, S.len * .8]
            for c in cs: ops.append((c, 96, f * FLOOR_H + 92, f * FLOOR_H + 262))
        S.box(0, -T, -LIFT - 20, S.len, 0, 0, "Sheath", False)
        for f in range(F): wall_run(S, f * FLOOR_H, min(H, (f + 1) * FLOOR_H), [o for o in ops if int(o[2] // FLOOR_H) == f], "Sheath", False)
        clad(S, 0, S.len, -LIFT + 16, H, ops, rnd); S.box(0, 0, -LIFT - 20, S.len, 3.5, -LIFT + 16, "Concrete", False)
        for (c, w, a, b) in ops: window(S, c, a, w, b - a, "lit" if rnd.random() < lit else "dark", rnd)
        corner(S, H)
        if s in "fb":                                          # the gable
            half = S.len / 2; lim = lambda a, b, h=half: (h * min(1, max(0, (b - H) / rise)), 2 * h - h * min(1, max(0, (b - H) / rise)))
            S.quad([(0, -1, H), (S.len, -1, H), (half, -1, H + rise)], "Sheath"); clad(S, 0, S.len, H, H + rise - 8, [(half, 60, H + 90, H + 170)], rnd, lim); casing(S, half, H + 90, 60, 80); S.quad([(half - 30, -.4, H + 90), (half + 30, -.4, H + 90), (half + 30, -.4, H + 170), (half - 30, -.4, H + 170)], "Dark")
            for i in range(9): z = H + 94 + i * 8.6; S.quad([(half - 30, 2.5, z), (half + 30, 2.5, z), (half + 30, .2, z + 7), (half - 30, .2, z + 7)], "TrimWhite")
    gable_roof(m, 0, 0, W, D, H, rise, "y"); m.box(0, 0, -LIFT - 20, W, D, H, "Sheath", True, False)
    return m


def farmhouse(spec):
    rnd = random.Random(spec["seed"]); m = Mesh(); w, d, F = spec["w"], spec["d"], spec["floors"]; H = F * FLOOR_H; big = spec.get("wing"); rise = 330
    for s, os_ in spec["openings"].items():
        S = Side(m, s, w, d); ops = []
        for f in range(F):
            z = f * FLOOR_H; o = [(q["u"], 110, z, z + 220) if q["kind"] == "door" else (q["u"], 120, z + 90, z + 300) for q in os_ if q["floor"] == f]; ops += o; wall_run(S, z, z + FLOOR_H, o, "Sheath", True, True)
        clad(S, 0, S.len, -LIFT + 16, H, ops, rnd); S.box(0, 0, -LIFT - 40, S.len, 3.5, -LIFT + 16, "Concrete", False); corner(S, H)
        for q in os_:
            z = q["floor"] * FLOOR_H
            if q["kind"] == "door":
                casing(S, q["u"], z, 110, 220, False)
                if s == "f":                                   # side lights and a fanlight in a wide surround
                    for e in (-1, 1): c = q["u"] + e * 92; bx(S, c - 24, 2.8, z + 2, c + 24, 4.4, z + 62); sash(S, c, z + 62, 48, 158, 1, 4, 3.4); S.quad([(c - 24, 3.2, z + 62), (c + 24, 3.2, z + 62), (c + 24, 3.2, z + 220), (c - 24, 3.2, z + 220)], "WindowGlow" if big else "Dark"); bx(S, c + e * 24, 0, z, c + e * 34, 6, z + 235)
            else: window(S, q["u"], z + 90, 120, 210, "open", rnd)
        for _ in range(14 if s == "f" else 8):
            u, wd = rnd.uniform(20, S.len - 330), rnd.uniform(190, 330); z = rnd.choice((FLOOR_H + rnd.uniform(10, 60), rnd.uniform(4, 40) if s != "f" else FLOOR_H + 200))
            if all(abs(u + wd / 2 - o[0]) > (wd + o[1]) / 2 + 16 or z > o[3] + 14 or z + wd / 2 < o[2] - 14 for o in ops): tag(S, u, z, wd, rnd.randrange(16))
        if s in "lr":
            half = S.len / 2; lim = lambda a, b, h=half: (h * min(1, max(0, (b - H) / rise)), 2 * h - h * min(1, max(0, (b - H) / rise)))
            S.quad([(0, -1, H), (S.len, -1, H), (half, -1, H + rise)], "Sheath"); clad(S, 0, S.len, H, H + rise - 8, [], rnd, lim)
        S.pipe(24, -LIFT, H - 10, 4.6, "TrimWhite", 8)
    m.box(T, T, -8, w - T, d - T, 1, "FloorTile"); sw = stairwell(w)
    slab_holes(m, T, T, w - T, d - T, FLOOR_H - 25, FLOOR_H, [sw], "FloorWood"); stairs(m, w, 0); m.box(T, T, H - 25, w - T, d - T, H, "FloorWood")
    gable_roof(m, 0, 0, w, d, H, rise, "x"); m.box(w * .30, d * .5 - 46, H + rise - 130, w * .30 + 84, d * .5 + 46, H + rise + 96, "Brick"); m.box(w * .30 - 6, d * .5 - 52, H + rise + 96, w * .30 + 90, d * .5 + 52, H + rise + 106, "Concrete", False)
    for i in (24, 60): m.cyl(w * .30 + i, d * .5, H + rise + 106, H + rise + 136, 12, "Brick", 10, False, 9)
    # veranda
    z, P = -1.0, PORCH; deck(m, 0, -P, w, 0, z, rnd); n = max(3, round(w / 290)); X = [9 + (w - 18) * i / n for i in range(n + 1)]; gap = (w / 2 - 82, w / 2 + 82); ph = 262
    X = [x for x in X if not gap[0] - 40 < x < gap[1] + 40] + [gap[0] - 8, gap[1] + 8]; X.sort()
    for i, x in enumerate(X): post(m, x, -P + 12, z, ph, [q for q, ok in (((-1, 0), i > 0 and X[i - 1] != gap[0] - 8), ((1, 0), i < len(X) - 1 and X[i + 1] != gap[1] + 8)) if ok])
    for a, b in zip(X, X[1:]):
        if not (a < w / 2 < b): railing(m, (a + 8, -P + 12), (b - 8, -P + 12), z, rnd)
    railing(m, (9, -P + 20), (9, -14), z, rnd)
    if not big: railing(m, (w - 9, -P + 20), (w - 9, -14), z, rnd)
    e = 40; shingles(m, (-26, -P - e, ph - 4), (w + (0 if big else 26), -P - e, ph - 4), (w + (0 if big else 26), 4, 336), (-26, 4, 336), "Shingle", 8)
    for x in (2, w - 2):
        a, b, c = (x, -P + 6, ph), (x, 0, ph), (x, 0, 326); m.poly([a, b, c], "Clapboard"); m.poly([c, b, a], "Clapboard")
    m.poly([(0, 0, ph + 1), (w, 0, ph + 1), (w, -P + 8, ph + 1), (0, -P + 8, ph + 1)], "TrimWhite")
    m.box(0, -P + 5, ph, w, -P + 19, ph + 20, "TrimWhite", False); m.box(-26, -P - e - 2, ph - 26, w + (0 if big else 26), -P - e + 2, ph - 8, "TrimWhite", False); m.tube([(-26, -P - e - 9, ph - 12), (w, -P - e - 9, ph - 16)], 6, "TrimWhite", 7)
    steps(m, w / 2, 150, -P, -1, z); steps(m, w - (w * .5), 150, d, 1, z)
    if big:
        g = wing(rnd); m.merge(g, w, -300)
        if spec.get("works"): scaffold(m, w + 60, -300 - 150, w + 560, -300 - 26, 2, rnd)
    return m


# ------------------------------------------------------------------------------------------------ what stands about
def tarp_fence(seed, w=360, h=170):
    """Site fence: frame, mesh behind, green sheet tied to it, sprayed over."""
    rnd, m = random.Random(seed), Mesh()
    for x in (-w / 2, w / 2): m.tube([(x, 0, -30), (x, 0, h)], 2.2, "Galva", 7)
    for z in (6, h - 3): m.tube([(-w / 2, 0, z), (w / 2, 0, z)], 1.8, "Galva", 7)
    n, k = 18, 8; f = lambda i, j: (-w / 2 + 5 + (w - 10) * i / n, -3 - 2.6 * math.sin(i * .9 + j * .5) * math.sin(math.pi * j / k) - (0 if 0 < i < n else -2), 9 + (h - 16) * j / k - 5 * math.sin(math.pi * i / n) * (j / k) ** 3)
    for i in range(n):
        for j in range(k):
            q = [f(i, j), f(i + 1, j), f(i + 1, j + 1), f(i, j + 1)]; uv = [(i / n * w / 100, j / k * h / 100), ((i + 1) / n * w / 100, j / k * h / 100), ((i + 1) / n * w / 100, (j + 1) / k * h / 100), (i / n * w / 100, (j + 1) / k * h / 100)]; m.poly(q, "TarpGreen", uv); m.poly(q[::-1], "TarpGreen", uv[::-1])
    for t in (-1, 1):
        g = rnd.randrange(16); x, y = (g % 4) / 4, 1 - (g // 4 + 1) / 4; a, wd = (-w * .44 if t < 0 else w * .02), w * .42
        m.poly([(a, -7, 34), (a + wd, -7, 34), (a + wd, -7, 34 + wd / 2), (a, -7, 34 + wd / 2)], "Graffiti", [(x + .25, y), (x, y), (x, y + .25), (x + .25, y + .25)])
    m.box(-w / 2, -5, 0, w / 2, 3, h, "Galva", True, False); return m


def lumber(seed=1):
    rnd, m = random.Random(seed), Mesh(); L = 380
    for x in (-120, 120): m.box(x - 6, -80, 0, x + 6, 80, 9, "Deck", False)
    for r in range(7):
        z = 9 + r * 6.4; k = 9 if r < 5 else 6
        for i in range(k): y = -80 + i * 17.6 + rnd.uniform(-1.5, 1.5); o = rnd.uniform(-26, 26); bevel(m, -L / 2 + o, y, z, L / 2 + o * .6, y + 16, z + 5.4, "RawWood", .5, False, True)
    m.box(-L / 2, -80, 0, L / 2, 80, 52, "Deck", True, False); return m


def slabs(seed):
    """Broken floor slabs on a heap of rubble."""
    rnd, m = random.Random(seed), Mesh(); k = Mesh()
    def block(c, r, h, n, tilt, yaw, slot):
        a = sorted(rnd.uniform(0, 6.283) for _ in range(n)); a = [i * 6.283 / n + rnd.uniform(-.3, .3) for i in range(n)]; tx, ty = tilt; P = [(math.cos(t) * r * rnd.uniform(.7, 1.1), math.sin(t) * r * rnd.uniform(.6, 1)) for t in a]
        q = lambda x, y, z: (c[0] + x, c[1] + y, c[2] + z + x * tx + y * ty); lo, hi = [q(x * 1.03, y * 1.03, 0) for x, y in P], [q(x, y, h) for x, y in P]
        m.poly(hi, slot); m.poly(lo[::-1], slot)
        for i in range(n): j = (i + 1) % n; m.poly([lo[i], lo[j], hi[j], hi[i]], slot)
        return lo + hi
    for i in range(5):
        x, y = rnd.uniform(-120, 120), rnd.uniform(-70, 70); r = rnd.uniform(60, 105); v = block((x, y, rnd.uniform(4, 34)), r, rnd.uniform(10, 16), rnd.randint(4, 6), (rnd.uniform(-.35, .35), rnd.uniform(-.3, .3)), 0, "Concrete")
        for _ in range(3): a = v[rnd.randrange(len(v))]; b = (a[0] + (a[0] - x) * .4 + rnd.uniform(-8, 8), a[1] + (a[1] - y) * .4, a[2] + rnd.uniform(-8, 22)); m.tube([((a[0] * .7 + x * .3), (a[1] * .7 + y * .3), a[2]), a, b], .8, "Rust", 5)
    for i in range(46): t, d = rnd.uniform(0, 6.283), rnd.random() ** .6; r = rnd.uniform(5, 19) * (1.1 - d * .5); block((math.cos(t) * d * 200, math.sin(t) * d * 130, -4 + 10 * (1 - d)), r, r * rnd.uniform(.5, 1.1), rnd.randint(4, 6), (rnd.uniform(-.4, .4), rnd.uniform(-.4, .4)), 0, rnd.choice(("Concrete", "Concrete", "Brick")))
    m.box(-130, -80, 0, 130, 80, 34, "Concrete", True, False); return m
