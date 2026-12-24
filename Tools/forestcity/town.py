"""
LAST EXIT - the detailed parts of the town blocks: sash windows with arched lintels, panelled doors, timber shop fronts, bracketed
cornices, weatherboards, quoins, stairs with turned balusters. install() puts them in place of the plain parts of kit.py; sizes,
openings and collision stay what they were, so plans and routes do not change.
"""
import math
import random

import kit
from interior import bevel
from kit import FLOOR_H, T, Side

_old = {}
# single bricks of the brick scan (pixels of 800, from the top): an arch is made of whole bricks, not of cut courses
BRICKS = ((80, 245, 222, 282), (244, 245, 390, 282), (410, 245, 534, 282), (550, 245, 700, 282), (165, 420, 318, 456), (244, 18, 390, 55), (168, 535, 310, 570), (330, 535, 455, 570), (244, 590, 392, 628), (552, 590, 700, 628))


def bx(S, u0, v0, z0, u1, v1, z1, slot, b=.8):
    a, c = S.p(u0, v0, z0), S.p(u1, v1, z1); bevel(S.m, *a, *c, slot, b, False, True)


def pane(S, u0, z0, u1, z1, v, slot="Glass"):
    uv = [(u0 / 100, z0 / 100), (u1 / 100, z0 / 100), (u1 / 100, z1 / 100), (u0 / 100, z1 / 100)]
    S.quad([(u0, v, z0), (u1, v, z0), (u1, v, z1), (u0, v, z1)], slot, uv); S.quad([(u1, v - .4, z0), (u0, v - .4, z0), (u0, v - .4, z1), (u1, v - .4, z1)], slot)


def sash(S, c, z0, w, h, nx, ny, v, slot, rnd, gone=.06, glass=True):
    a, b, f = c - w / 2, c + w / 2, 5
    bx(S, a, v, z0, a + f, v + 4, z0 + h, slot, .6); bx(S, b - f, v, z0, b, v + 4, z0 + h, slot, .6); bx(S, a + f, v, z0, b - f, v + 4, z0 + 6.5, slot, .6); bx(S, a + f, v, z0 + h - f, b - f, v + 4, z0 + h, slot, .6)
    for i in range(1, nx): u = a + w * i / nx; S.box(u - 1.1, v + .6, z0 + 6, u + 1.1, v + 3.4, z0 + h - f, slot, False)
    for j in range(1, ny): z = z0 + h * j / ny; S.box(a + f, v + .8, z - 1.1, b - f, v + 3.2, z + 1.1, slot, False)
    if glass:
        for i in range(nx):
            for j in range(ny):
                if rnd.random() > gone: pane(S, a + w * i / nx, z0 + h * j / ny, a + w * (i + 1) / nx, z0 + h * (j + 1) / ny, v + 2)


def lintel(S, c, z, w, kind, rnd):
    """What carries the wall over an opening."""
    if kind == "brick":                                       # segmental arch of standing bricks with a key stone
        n = max(9, int(w / 8.2)) | 1; r = w * .95; a0 = math.asin((w / 2 + 9) / r); zc = z - r * math.cos(math.asin(w / 2 / r)) - 1
        for i in range(n):
            t0, t1 = -a0 + 2 * a0 * i / n + .006, -a0 + 2 * a0 * (i + 1) / n - .006; key = i == n // 2; r0, r1, v = r + (0 if not key else -3), r + (23 if not key else 31), 2.4 if not key else 5.5
            q = [(c + math.sin(t) * R, zc + math.cos(t) * R) for t, R in ((t0, r0), (t1, r0), (t1, r1), (t0, r1))]; s = "Concrete" if key else "Brick"; X0, Y0, X1, Y1 = (p / 400 for p in BRICKS[(i * 7 + int(c)) % len(BRICKS)])
            S.quad([(x, v, y) for x, y in q], s, None if key else [(X0, 2 - Y1), (X0, 2 - Y0), (X1, 2 - Y0), (X1, 2 - Y1)]); t0, t1 = t0 - .006, t1 + .006; S.quad([(c + math.sin(t) * R, .5, zc + math.cos(t) * R) for t, R in ((t0, r), (t1, r), (t1, r + 24), (t0, r + 24))], "Concrete")
            for (x0, y0), (x1, y1) in zip(q, q[1:] + q[:1]): S.quad([(x0, 0, y0), (x1, 0, y1), (x1, v, y1), (x0, v, y0)], s)
    elif kind == "plaster":                                   # moulded hood on consoles
        bx(S, c - w / 2 - 15, 0, z + 1, c + w / 2 + 15, 4, z + 17.3, "Trim"); bx(S, c - w / 2 - 20, 0, z + 17, c + w / 2 + 20, 9, z + 21, "Trim"); bx(S, c - w / 2 - 24, 0, z + 21, c + w / 2 + 24, 15, z + 26, "Trim", 1.4)
        for e in (-1, 1): x = c + e * (w / 2 + 9); bx(S, x - 5, 0, z - 14, x + 5, 5, z + 17.5, "Trim"); bx(S, x - 4, 4.6, z + 2, x + 4, 11, z + 17.7, "Trim", 2)
    elif kind == "modern": bx(S, c - w / 2 - 6, 0, z, c + w / 2 + 6, 3, z + 9, "Concrete")
    else: bx(S, c - w / 2 - 15, 0, z, c + w / 2 + 15, 5.4, z + 14, "TrimWhite"); bx(S, c - w / 2 - 18, 0, z + 14, c + w / 2 + 18, 9, z + 17.6, "TrimWhite")


def of(style): return {"Brick": "brick", "Wall": "plaster", "Siding": "siding", "Panel": "modern"}.get(style["slot"], "plaster")


def window(S, c, zb, w, h, kind, style, rnd):
    k = of(style); r = random.Random(int(c * 7 + zb * 13 + S.len) * 31 + ord(S.side)); slot = {"brick": "WhiteWood", "plaster": "DoorWood", "siding": "TrimWhite", "modern": "Steel"}[k] if w > 85 or k != "brick" else "WhiteWood"; top = zb + h; a, b = c - w / 2, c + w / 2
    lintel(S, c, top, w, k, r)                                # sill
    if k == "siding":
        for e in (-1, 1): bx(S, c + e * w / 2, 0, zb, c + e * (w / 2 + 13), 5, top + 1, "TrimWhite")
        bx(S, a - 17, -10, zb - 5, b + 17, 11, zb + .4, "TrimWhite"); bx(S, a - 13, 0, zb - 15, b + 13, 4, zb - 5, "TrimWhite")
    else:
        bx(S, a - 11, -12, zb - 9, b + 11, 10, zb + .4, "Stone" if k != "modern" else "Concrete", 1.4)
        if k == "plaster":
            for e in (-1, 1): bx(S, c + e * w / 2, 0, zb, c + e * (w / 2 + 12), 4, top + 1, "Trim"); x = c + e * (w / 2 - 6); bx(S, x - 5, 0, zb - 21, x + 5, 7, zb - 8.6, "Trim", 2)
    for e in (-1, 1): S.box(c + e * w / 2, -T, zb, c + e * (w / 2 - 3), -5, top, slot, False)      # frame in the reveal
    S.box(a, -T, top - 3, b, -5, top, slot, False)
    if kind == "brick":
        n = int(h / 7.6)
        for i in range(n):
            off = 11 if i % 2 else 0; x = a + 3 - off
            while x < b - 3: p, q = max(x, a + 3), min(x + 21.6, b - 3); (q - p > 2) and S.box(p, -19, zb + i * 7.6, q, -9 + r.uniform(-.9, .9), zb + i * 7.6 + 6.8, "Brick", False); x += 22.6
        S.box(a, -21, zb, b, -11, top, "Concrete", False); return
    if kind == "open":
        up = h * .52 if r.random() < .55 else h * .27; sash(S, c, top - 3 - up, w - 6, up, 2 if k != "modern" else 1, 1 if up < 80 else 2, -12, slot, r, .45)
        if r.random() < .30: bx(S, a + 3, -9, zb, b - 3, -5, zb + 6, slot, .6)
        return
    S.box(a, -T + 1, zb, b, -T + 2, top, "Dark" if kind != "lit" else "WindowGlow", False) if kind != "lit" else S.quad([(a, -26, zb), (b, -26, zb), (b, -26, top), (a, -26, top)], "WindowGlow", [(1, 0), (0, 0), (0, 1), (1, 1)])
    if k == "modern":
        sash(S, c - w / 4, zb, w / 2 - 2, h - 3, 1, 1, -13, slot, r); sash(S, c + w / 4 - (r.uniform(6, 30) if r.random() < .3 else 0), zb, w / 2 - 2, h - 3, 1, 1, -9, slot, r)
    else:
        m = h * .5; nx = 2 if w < 105 else 3; drop = 0 if r.random() < .75 else r.uniform(8, 40); sash(S, c, zb + drop * 0, w - 6, m + 2, nx, 2 if k != "brick" else 1, -14, slot, r); sash(S, c, zb + m - 2 - drop, w - 6, h - m - 1, nx, 2 if k != "brick" else 1, -9, slot, r)
    q = r.random()                                             # what hangs inside
    if kind != "board" and q < .62:
        if q < .24: S.quad([(a + 3, -20, top - h * r.uniform(.3, .8)), (b - 3, -20, top - h * r.uniform(.3, .8)), (b - 3, -20, top), (a + 3, -20, top)], "LinenGrey")
        else:
            for e in (-1, 1):
                if r.random() < .85:
                    ww = w * r.uniform(.18, .36); n = 5; x0 = a + 3 if e < 0 else b - 3 - ww
                    for i in range(n): u, t = x0 + ww * i / n, x0 + ww * (i + 1) / n; S.quad([(u, -21 + 2.4 * (i % 2), zb + 2), (t, -21 + 2.4 * ((i + 1) % 2), zb + 2), (t, -21 + 2.4 * ((i + 1) % 2), top), (u, -21 + 2.4 * (i % 2), top)], "CurtainA" if int(c) % 2 else "CurtainB")
    if kind == "board":
        z = zb + 4
        while z < top - 10:
            hh, t = r.uniform(14, 21), r.uniform(-5, 5); l, rr = a - r.uniform(3, 13), b + r.uniform(3, 13); P = [(l, z - t), (rr, z + t), (rr, z + t + hh), (l, z - t + hh)]; v = r.uniform(5.6, 7.6)
            S.quad([(x, v, y) for x, y in P], "Parquet", [(0, 0), (w / 100, 0), (w / 100, hh / 100), (0, hh / 100)]); S.quad([(x, v - 2.4, y) for x, y in P[::-1]], "Parquet")
            for (x0, y0), (x1, y1) in zip(P, P[1:] + P[:1]): S.quad([(x0, v - 2.4, y0), (x1, v - 2.4, y1), (x1, v, y1), (x0, v, y0)], "Parquet")
            z += hh + r.uniform(1, 24)
    elif k in ("siding", "plaster") and r.random() < .34:      # shutters, one of them hanging or gone
        for e in (-1, 1):
            if r.random() < .2: continue
            ww = w * .46; x0 = c + e * (w / 2 + (15 if k == "siding" else 14)) + (0 if e > 0 else -ww); bx(S, x0, 5, zb, x0 + ww, 8, top, "Paint")
            for i in range(int(h / 9) - 3): z = zb + 14 + i * 9; q = [(x0 + 6, 9.6, z), (x0 + ww - 6, 9.6, z), (x0 + ww - 6, 7.4, z + 7.6), (x0 + 6, 7.4, z + 7.6)]; S.quad(q, "Paint"); S.quad([(x, v - .6, y) for x, v, y in q[::-1]], "Paint")


def door(S, c, w, h, rnd, kind="wood"):
    """Two leaves with raised panels in a moulded frame, lock and kick plate."""
    slot = "DoorWood" if kind == "wood" else "Machine"
    for e in (-1, 1): bx(S, c + e * w / 2, -20, 0, c + e * (w / 2 - 5), -6, h, "Trim" if kind != "wood" else "DarkWood"); bx(S, c + e * w / 2, 0, 0, c + e * (w / 2 + 14), 5, h + 2, "Trim")
    bx(S, c - w / 2 - 16, 0, h + 2, c + w / 2 + 16, 7, h + 15, "Trim"); bx(S, c - w / 2, -20, h - 5, c + w / 2, -6, h, "DarkWood" if kind == "wood" else "Trim"); n = 2 if w > 112 else 1; ww = (w - 10) / n
    for i in range(n):
        a = c - w / 2 + 5 + i * ww + .4; b = a + ww - .8; bx(S, a, -18, 1, b, -13, h - 5.5, slot, .6)
        for z0, z1 in ((.05, .30), (.34, .47), (.51, .94)): bx(S, a + 8, -13.6, h * z0 + 4, b - 8, -11.6, h * z1, slot, 1.6)
        bx(S, a + 4, -13.2, 2, b - 4, -12.2, 20, "Rust", .3)
    x = c + (7 if n == 2 else w / 2 - 14); bx(S, x - 2.6, -13, 92, x + 2.6, -11.8, 112, "Brass", .4); px, py, _ = S.p(x, -9.5, 0); S.m.cyl(px, py, 101, 105, 2.8, "Brass", 10)
    bx(S, c - 12, -13, 118, c + 12, -12.2, 124, "Brass", .3) if n == 1 else None


def shopfront(S, a, b, rnd, z1=262):
    """Timber front: stall riser with panels, posts, big panes, transom lights; some panes boarded with plywood."""
    slot = rnd.choice(("KitchenDoor", "DarkWood", "Paint")); n = max(2, round((b - a) / 135)); w = (b - a) / n; bx(S, a, -20, 0, b, -5, 12, "Stone"); S.box(a, -29, 12, b, -28, z1, "Dark", False)
    for i in range(n + 1): u = a + i * w; bx(S, u - 5, -18, 12, u + 5, -4, z1, slot, 1)
    bx(S, a, -18, 52, b, -3, 60, slot, 1.4); bx(S, a, -18, 200, b, -5, 209, slot, 1); bx(S, a, -17.5, z1 - 8, b, -4.6, z1 - .3, slot, 1)
    for i in range(n):
        u0, u1 = a + i * w + 5, a + (i + 1) * w - 5; bx(S, u0, -16, 12, u1, -11, 52, slot, .4); bx(S, u0 + 7, -12, 18, u1 - 7, -9, 46, slot, 2)
        for j in range(3): x0, x1 = u0 + (u1 - u0) * j / 3, u0 + (u1 - u0) * (j + 1) / 3; pane(S, x0, 209, x1, z1 - 8, -11); S.box(x1 - 1, -13, 209, x1 + 1, -9, z1 - 8, slot, False) if j < 2 else None
        if rnd.random() < .34:                                 # plywood, sprayed over
            e = .7 * (i % 2); bx(S, u0 - 6, -4 + e, 58 + e, u1 + 6, -2.2 + e, 203 + e, "RawWood", .3)
            if rnd.random() < .7: g = rnd.randrange(16); x, y, ww = (g % 4) / 4, 1 - (g // 4 + 1) / 4, min(u1 - u0, 120); S.quad([(u0, e - 1.9, 100), (u0 + ww, e - 1.9, 100), (u0 + ww, e - 1.9, 100 + ww / 2), (u0, e - 1.9, 100 + ww / 2)], "Graffiti", [(x + .25, y), (x, y), (x, y + .25), (x + .25, y + .25)])
        else: pane(S, u0, 60, u1, 200, -11); S.quad([(u0, -24, 60), (u1, -24, 60), (u1, -24, 60 + rnd.uniform(40, 120)), (u0, -24, 60 + rnd.uniform(40, 120))], rnd.choice(("Paper", "LinenGrey", "CurtainB"))) if rnd.random() < .5 else None


def roller(S, u0, u1, z0, z1, v=-10):
    """Half the closed shops had shutters, the others keep their fronts."""
    r = random.Random(int(u0 * 3 + u1 * 5 + S.len))
    if z1 > 255 and u1 - u0 > 260 and r.random() < .55: return shopfront(S, u0, u1, r, z1)
    n = int((z1 - z0 - 10) / 7.5)
    for i in range(n):
        z = z0 + 10 + i * (z1 - z0 - 10) / n; h = (z1 - z0 - 10) / n; prof = ((0, 0), (1.7, .22), (2.5, .5), (1.7, .78), (0, 1)); 
        for (p0, t0), (p1, t1) in zip(prof, prof[1:]): S.quad([(u0, v + p0, z + h * t0), (u1, v + p0, z + h * t0), (u1, v + p1, z + h * t1), (u0, v + p1, z + h * t1)], "Metal", [(u0 / 100, z / 100), (u1 / 100, z / 100), (u1 / 100, (z + h) / 100), (u0 / 100, (z + h) / 100)])
    for e, x in ((-1, u0), (1, u1)): bx(S, x - 5, v - 3, z0, x + 5, v + 6, z1, "Rust")
    bx(S, u0, v - 2, z0, u1, v + 5, z0 + 10, "Rust", 1.2); bx(S, (u0 + u1) / 2 - 9, v + 5, z0 + 2, (u0 + u1) / 2 + 9, v + 7, z0 + 7, "Steel", .5)


def cornice(m, w, d, z, n, sides):
    """Frieze, dentils, brackets and a crown in steps."""
    for s in sides:
        S = Side(m, s, w, d); L = S.len; bx(S, 0, 0, z - 62, L, 3.5, z - 26, "Trim"); bx(S, 0, 0, z - 67, L, 7, z - 62, "Trim", 1.2); bx(S, 0, 0, z - 26, L, 10, z - 20, "Trim"); bx(S, 0, 0, z - 9, L, 27, z - 3, "Trim", 1.4); bx(S, 0, 0, z - 3, L, 33, z + 4, "Trim", 2)
        k = int(L / 15)
        for i in range(k): u = L * (i + .5) / k; S.box(u - 4, 10, z - 20, u + 4, 16, z - 10, "Trim", False)
        k = max(3, round(L / 130))
        for i in range(k + 1):
            u = min(max(L * i / k, 9), L - 9); bx(S, u - 7, 3, z - 58, u + 7, 9, z - 26, "Trim", 1.4); bx(S, u - 7, 9, z - 40, u + 7, 18, z - 9, "Trim", 3)
        S.box(0, 0, z - 20, L, 10, z - 9, "Trim", False)


def wall_run(S, z0, z1, ops, slot, col, inner=False):
    """Weatherboards where the wall is of wood; the rest as before."""
    if slot != "Siding": return _old["wall_run"](S, z0, z1, ops, slot, col, inner)
    import porch
    _old["wall_run"](S, z0, z1, ops, "Sheath", col, inner); r = random.Random(int(z0 * 3 + S.len * 7) + ord(S.side)); n = round((z1 - z0) / porch.BOARD); keep = porch.BOARD; porch.BOARD = (z1 - z0) / n
    porch.clad(S, 0, S.len, z0, z1, ops, r); porch.BOARD = keep


def quoins(S, H, z0=60):
    z, i = z0, 0
    while z < H - 100:
        for e, s in ((0, 1), (S.len, -1)): w = 42 if i % 2 else 28; bx(S, e, 0, z, e + s * w, 3.2, z + 30, "Trim", 1.4)
        z += 32; i += 1


def shell(spec):
    m = _old["shell"](spec); r = random.Random(spec["seed"] * 7); H = spec["floors"] * FLOOR_H; S = Side(m, "f", spec["w"], spec["d"])
    if spec["style"] == "plaster": quoins(S, H)
    if spec["style"] == "brick":                               # pilasters and a corbel table
        for e, s in ((0, 1), (S.len, -1)): bx(S, e, 0, 0, e + s * 34, 7, H - 70, "Brick", .5); bx(S, e, 0, H - 70, e + s * 36, 10, H - 62, "Stone", 1); bx(S, e, 0, 0, e + s * 38, 10, 50, "Stone", 1.4)
        for i in range(int(S.len / 24)): u = 12 + i * 24; S.box(u - 5, 0, H - 92, u + 5, 6, H - 70, "Brick", False)
    if spec["style"] == "siding":
        for e, s in ((0, 1), (S.len, -1)): bx(S, e, 0, 0, e + s * 16, 4.6, H - 62, "TrimWhite")
    import porch
    for _ in range(2):
        if r.random() < .5: wd = r.uniform(120, 220); porch.tag(S, r.uniform(40, S.len - wd - 40), 276 if r.random() < .3 else FLOOR_H - 58, wd, r.randrange(16)) if spec["ground"] != "shop" else None
    return m


def stairs(m, w, f):
    """Wooden stairs: nosed treads, painted risers, closed strings, newels, turned balusters. Collision as measured before."""
    keep = len(m.polys); _old["stairs"](m, w, f); m.polys = [p for p in m.polys[:keep]]
    x0, y0 = kit.stair_origin(w); b, R, t = f * FLOOR_H, 17.0, 28.0
    def step(xa, xb, i, y, d, z):                              # d: climbing towards +y or -y
        ya, yb = y, y + d * t; bevel(m, xa, min(ya, yb) - (2.6 if d > 0 else 0), z - 3.4, xb, max(ya, yb) + (2.6 if d < 0 else 0), z, "Parquet", .9, False, True); m.box(xa, ya - d * .4, z - R - 2, xb, ya + d * 1.6, z - 3.4, "WhiteWood", False)
    def flight(xa, xb, y, d, z, rail):
        for i in range(10): step(xa, xb, i, y + d * i * t, d, z + (i + 1) * R)
        A, B = y - d * 4, y + d * 10 * t
        for x in (xa + 1.5, xb - 1.5):                         # strings: a sheet along the pitch
            for e in (-1.5, 1.5): q = [(x + e, A, z - 15), (x + e, B, z + 10 * R - 15), (x + e, B, z + 10 * R + 9), (x + e, A, z + 9 + R * .4)]; q = q if (e > 0) == (d > 0) else q[::-1]; m.poly(q, "DarkWood")
            q = [(x - 1.5, A, z + 9 + R * .4), (x + 1.5, A, z + 9 + R * .4), (x + 1.5, B, z + 10 * R + 9), (x - 1.5, B, z + 10 * R + 9)]; m.poly(q[::-1] if d < 0 else q, "DarkWood"); m.poly(q if d < 0 else q[::-1], "DarkWood")
            q = [(x - 1.5, A, z - 15), (x + 1.5, A, z - 15), (x + 1.5, B, z + 10 * R - 15), (x - 1.5, B, z + 10 * R - 15)]; m.poly(q if d < 0 else q[::-1], "DarkWood")
        q = [(xa, A, z - 14), (xb, A, z - 14), (xb, B, z + 10 * R - 14), (xa, B, z + 10 * R - 14)]; m.poly(q[::-1] if d > 0 else q, "InteriorWall")
        if rail:
            for i in range(10):
                for h in (.28, .74): y1 = y + d * (i + h) * t; zz = z + (i + h) * R; turned(m, rail, y1, zz + R * (1 - h) + 2, zz + 82)
            m.beam((rail, y, z + 90), (rail, B, z + 10 * R + 90), 6.4, 5, "DarkWood", False)
    flight(x0, x0 + 119, y0, 1, b, x0 + 118); flight(x0 + 121, x0 + 240, y0 + 280, -1, b + 170, x0 + 122)
    bevel(m, x0, y0 + 280, b + 166, x0 + 240, y0 + 400, b + 170, "Parquet", .8, False, True); m.box(x0, y0 + 280, b + 148, x0 + 240, y0 + 400, b + 166, "WhiteWood", False)
    for y, z0, z1 in ((y0 + 2, b, b + 108), (y0 + 284, b + 60, b + 280), (y0 + 2, b + FLOOR_H - 30, b + FLOOR_H + 100)): newel(m, x0 + 120, y, z0, z1)
    m.box(x0, y0 + 400, b, x0 + 240, y0 + 412, b + FLOOR_H - 25, "InteriorWall", False); m.box(x0 - 12, y0 + 120, b, x0, y0 + 412, b + FLOOR_H - 25, "InteriorWall", False)


def turned(m, x, y, z0, z1):
    h = z1 - z0; p = [(1.9, 0), (1.9, .14), (1.0, .19), (1.8, .30), (1.2, .55), (.9, .78), (1.6, .84), (1.6, 1)]; n = 6
    for (r0, a), (r1, b) in zip(p, p[1:]):
        for i in range(n): t0, t1 = i * 2 * math.pi / n, (i + 1) * 2 * math.pi / n; m.poly([(x + r0 * math.cos(t0), y + r0 * math.sin(t0), z0 + h * a), (x + r0 * math.cos(t1), y + r0 * math.sin(t1), z0 + h * a), (x + r1 * math.cos(t1), y + r1 * math.sin(t1), z0 + h * b), (x + r1 * math.cos(t0), y + r1 * math.sin(t0), z0 + h * b)], "WhiteWood")


def newel(m, x, y, z0, z1):
    bevel(m, x - 5, y - 5, z0, x + 5, y + 5, z1 - 9, "DarkWood", 1, False, True); bevel(m, x - 6.6, y - 6.6, z1 - 9, x + 6.6, y + 6.6, z1 - 6, "DarkWood", .8, False, True); m.cyl(x, y, z1 - 6, z1 + 1, 5, "DarkWood", 10, False, 3)


def install():
    if _old: return
    for n in ("window", "door", "roller", "cornice", "wall_run", "shell", "stairs"): _old[n] = getattr(kit, n); setattr(kit, n, globals()[n])
