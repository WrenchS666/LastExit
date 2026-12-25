"""
LAST EXIT - Chinatown building blocks on top of the forest city kit (same frame: see forestcity/kit.py).

tenement   New York brick walk-up: bracket cornice, iron fire escape down the front
tonglau    Hong Kong walk-up: plaster in washed-out colours, caged balconies, air conditioners, pipes, laundry
block      concrete housing block, higher
Street level of all three: shop windows with light behind them, shutters, light boxes, striped awnings.
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "forestcity"))
import kit  # noqa: E402
import landmarks  # noqa: E402
from kit import FLOOR_H, Mesh, Side  # noqa: E402

kit.STYLES.update({
    "tenement": dict(slot="Brick", frame="wood", surround=6, hood=True, louvre=False, band=True, cornice=5, win=(105, 185), bays=0.0, balcony=0.0),
    "tonglau": dict(slot="Wall", frame="pvc", surround=0, hood=False, louvre=False, band=True, cornice=2, win=(165, 150), bays=0.0, balcony=0.3),
    "block": dict(slot="Panel", frame="pvc", surround=0, hood=False, louvre=False, band=True, cornice=1, win=(150, 145), bays=0.0, balcony=0.5)})


def face(m, bl, br, tr, tl, slot, cell):
    """A picture on a quad seen from the front; cell = (left, top, right, bottom) in the texture, 0..1 from the top left. The kit frame is mirrored on its way into Unreal."""
    x0, y0, x1, y1 = cell
    m.poly([bl, br, tr, tl], slot, [(x1, 1 - y1), (x0, 1 - y1), (x0, 1 - y0), (x1, 1 - y0)])


def blade_cell(i): return (i / 8, 0.0, (i + 1) / 8, .5)
def board_cell(i): return ((i % 4) / 4, .5 + (i // 4) / 8, (i % 4 + 1) / 4, .5 + (i // 4 + 1) / 8)
def poster_cell(i): return ((i % 4) / 4 + .003, (i // 4) / 4 + .003, (i % 4 + 1) / 4 - .003, (i // 4 + 1) / 4 - .003)
def room_cell(i): return ((i % 8) / 8 + .004, (i // 8) / 4 + .008, (i % 8 + 1) / 8 - .004, (i // 8 + 1) / 4 - .008)


# ------------------------------------------------------------------------------------------------ facades

_window = kit.window


def window(S, c, zb, w, h, kind, style, rnd):
    _window(S, c, zb, w, h, kind, style, rnd)
    if kind == "lit":
        v = -14.4
        face(S.m, S.p(c - w / 2, v, zb), S.p(c + w / 2, v, zb), S.p(c + w / 2, v, zb + h), S.p(c - w / 2, v, zb + h), "Rooms", room_cell(rnd.randrange(32)))


kit.window = window


def drape(m, a, b, c, d, slot, nu, nv, sag=8.0, wave=2.0, seed=1, uv=None, both=True):
    """Hanging cloth between four corners (a-b lower edge, d-c upper edge): sags in the middle, wrinkles between its fixings. uv: size in metres."""
    rnd = random.Random(seed); ph = [rnd.uniform(0, 6.3) for _ in range(4)]; W, H = uv or (math.dist(a, b) / 100, math.dist(a, d) / 100); P = []
    e1, e2 = [b[k] - a[k] for k in range(3)], [d[k] - a[k] for k in range(3)]; n = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]); l = math.sqrt(sum(v * v for v in n)) or 1
    if n[2] < 0: l = -l
    for j in range(nv + 1):
        for i in range(nu + 1):
            u, v = i / nu, j / nv; q = [(a[k] * (1 - u) + b[k] * u) * (1 - v) + (d[k] * (1 - u) + c[k] * u) * v for k in range(3)]; hold = math.sin(math.pi * u) * math.sin(math.pi * v); edge = min(1, 4 * u, 4 * (1 - u))
            w = wave * edge * (.6 * math.sin(u * W * 9 + ph[0] + 2.2 * math.sin(v * 3 + ph[1])) + .4 * math.sin(v * H * 7 + u * 5 + ph[2]))
            P.append((q[0] + n[0] / l * w, q[1] + n[1] / l * w, q[2] + n[2] / l * w - sag * (hold + .25 * math.sin(math.pi * u) * (1 - v))))
    t = lambda i, j: (i / nu * W, j / nv * H)
    for j in range(nv):
        for i in range(nu):
            k = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]; f = [P[y * (nu + 1) + x] for x, y in k]; g = [t(*q) for q in k]
            m.poly(f, slot, g)
            if both: m.poly([(p[0], p[1], p[2] - .5) for p in f[::-1]], slot, g[::-1])


def bag(m, x, y, z, l, w, h, yaw, slot="Sack", seed=0):
    """One filled sandbag, lying."""
    rnd = random.Random(seed); c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)); nu, nv = 8, 6; R = []
    f = lambda v, e: math.copysign(abs(v) ** e, v)
    for j in range(nv + 1):
        b = -math.pi / 2 + math.pi * j / nv; row = []
        for i in range(nu):
            a = 2 * math.pi * i / nu + .39; k = 1 + rnd.uniform(-.05, .05); px, py, pz = l / 2 * f(math.sin(b), .55), w / 2 * f(math.cos(b), .5) * f(math.cos(a), .8) * k, h / 2 * f(math.cos(b), .45) * f(math.sin(a), .75) * k
            row.append((x + px * c - py * s, y + px * s + py * c, max(z, z + h / 2 + pz)))
        R.append(row)
    for j in range(nv):
        for i in range(nu): k = (i + 1) % nu; m.poly([R[j][i], R[j][k], R[j + 1][k], R[j + 1][i]], slot, [(i / nu * .9, j / nv * .6), ((i + 1) / nu * .9, j / nv * .6), ((i + 1) / nu * .9, (j + 1) / nv * .6), (i / nu * .9, (j + 1) / nv * .6)])


def fruit(m, x, y, z, r, slot):
    """Upper three quarters of something round."""
    n, H = 7, ((-.55, .83), (.05, 1.0), (.62, .78), (.98, .22))
    for (a, p), (b, q) in zip(H, H[1:]):
        for i in range(n): t, u = i * 2 * math.pi / n, (i + 1) * 2 * math.pi / n; m.poly([(x + r * p * math.cos(t), y + r * p * math.sin(t), z + r * a), (x + r * p * math.cos(u), y + r * p * math.sin(u), z + r * a), (x + r * q * math.cos(u), y + r * q * math.sin(u), z + r * b), (x + r * q * math.cos(t), y + r * q * math.sin(t), z + r * b)], slot)
    m.poly([(x + r * .22 * math.cos(i * 2 * math.pi / n), y + r * .22 * math.sin(i * 2 * math.pi / n), z + r * .98) for i in range(n)], slot)


def awning(S, u0, u1, z, depth, rnd):
    """Canvas with broad stripes, sloping, with a valance."""
    slot = rnd.choice(("StripeRed", "StripeGreen", "StripeBlue", "StripeRed"))
    L = (u1 - u0) / 100
    n = max(4, round((u1 - u0) / 42)); k = rnd.randrange(10 ** 6); W = (u1 - u0) / 100
    drape(S.m, S.p(u0, depth, z - 52), S.p(u1, depth, z - 52), S.p(u1, 2, z), S.p(u0, 2, z), slot, n, 3, 7, 1.6, k, (W, depth / 100)); drape(S.m, S.p(u0, depth, z - 76), S.p(u1, depth, z - 76), S.p(u1, depth, z - 52), S.p(u0, depth, z - 52), slot, n, 1, 0, 1.8, k + 1, (W, .24))
    for u in (u0, u1): S.quad([(u, 2, z), (u, depth, z - 52), (u, depth, z - 74), (u, 2, z - 60)], slot, [(0, 1), (1, .6), (1, .4), (0, .5)]); S.quad([(u, 2, z - 60), (u, depth, z - 74), (u, depth, z - 52), (u, 2, z)], slot, [(0, .5), (1, .4), (1, .6), (0, 1)])
    for u in (u0 + 3, u1 - 3): S.m.tube([S.p(u, 2, z - 66), S.p(u, depth - 2, z - 56)], 1.6, "Rust")


kit.awning = awning


def ground_floor(S, spec, st, rnd, H0=FLOOR_H):
    """Shops all along the street: lit windows, shutters, a stair door between them, light boxes over it."""
    if spec["ground"] != "shop":
        return _ground(S, spec, st, rnd, H0)
    L, dw = S.len, 100
    du = L - dw / 2 - 34
    n = max(1, round((L - dw - 80) / 380)); a0, b0 = 30, L - dw - 62
    shops = [(a0 + (b0 - a0) * i / n + (8 if i else 0), a0 + (b0 - a0) * (i + 1) / n - (8 if i < n - 1 else 0)) for i in range(n)]
    ops = [((a + b) / 2, b - a, 0, 258) for a, b in shops] + [(du, dw, 0, 225)]
    kit.wall_run(S, 0, H0, ops, "ShopTile" if rnd.random() < .6 else "Stone", False)
    kit.door(S, du, dw, 225, rnd, "metal")
    for k in range(3): S.box(du - 24 + k * 15, 1, 120, du - 16 + k * 15, 4, 160, "Metal", False)          # letter boxes
    for a, b in shops:
        r = rnd.random()
        if r < .30:
            kit.roller(S, a, b, 0, 258)
            if rnd.random() < .6:
                q = rnd.uniform(a + 20, b - 120); face(S.m, S.p(q, -6, 110), S.p(q + 90, -6, 110), S.p(q + 90, -6, 200), S.p(q, -6, 200), "Posters", poster_cell(rnd.randrange(16)))
        else:
            sill = 0 if r > .78 else 58
            if sill: S.box(a, -18, 0, b, -8, sill, "ShopTile", False)
            k, w = rnd.randrange(4), b - a
            c = 0
            while c < w - 1:                                                                             # one picture is 1.9 m wide
                e = min(w, c + 190); q = k if rnd.random() < .7 else (k + 1) % 4
                face(S.m, S.p(a + c, -15, sill), S.p(a + e, -15, sill), S.p(a + e, -15, 258), S.p(a + c, -15, 258), "Shop", (q / 4, .06, (q + (e - c) / 190) / 4, .90)); c = e
            u = a
            for i in range(n_ := max(2, round(w / 125)) + 1):
                x = a + w * i / (n_ - 1); S.box(x - 3, -15, sill, x + 3, -7, 258, "Metal", False)
            for z in (sill, 204, 253): S.box(a, -15, z, b, -8, z + 5, "Metal", False)
            if rnd.random() < .5: q = rnd.uniform(a + 10, b - 70); face(S.m, S.p(q, -6.6, 120), S.p(q + 52, -6.6, 120), S.p(q + 52, -6.6, 172), S.p(q, -6.6, 172), "Posters", poster_cell(rnd.randrange(16)))
        w = min(b - a, 330); c = (a + b) / 2
        kit.sign(S, c - w / 2, c + w / 2, 268, 268 + w / 4.3, 16, rnd.randrange(14), True, 12)
        if rnd.random() < .62 and not spec.get("climb"): awning(S, a - 4, b + 4, 266, rnd.choice((95, 120, 140)), rnd)
        S.box(a, 0, 260, b, 5, 266, "Metal", False)


_ground = kit.ground_floor
kit.ground_floor = ground_floor


def bars(S, pts, slot="Bars"):
    """Railing or window cage: one cut-out quad (12 cm between the bars), seen from both sides."""
    a, b, c, d = (S.p(*q) for q in pts); L, H = math.dist(a, b) / 100, math.dist(b, c) / 100
    S.m.poly([a, b, c, d], slot, [(0, 0), (L, 0), (L, H), (0, H)])


def cage(S, c, z, w, h, rnd, depth=62):
    """Window cage: bars, plants and boxes on its floor, a tin roof."""
    a, b = c - w / 2, c + w / 2
    S.box(a, 0, z - 4, b, depth, z, "Rust", False); S.box(a - 4, 0, z + h, b + 4, depth + 6, z + h + 3, "Paint", False)
    bars(S, [(a, depth, z), (b, depth, z), (b, depth, z + h), (a, depth, z + h)]); bars(S, [(a, 0, z), (a, depth, z), (a, depth, z + h), (a, 0, z + h)]); bars(S, [(b, depth, z), (b, 0, z), (b, 0, z + h), (b, depth, z + h)])
    for _ in range(3):
        u, s = rnd.uniform(a + 12, b - 34), rnd.uniform(14, 26); S.box(u, 18, z, u + s, 18 + s, z + s, rnd.choice(("Wood", "Paint", "StripeBlue", "Copper")), False)


def balcony(S, c, z, w, depth=95, col=True):
    a, b = c - w / 2, c + w / 2
    S.box(a, 0, z - 14, b, depth, z, "Concrete", col)
    for q in ([(a, depth, z), (b, depth, z), (b, depth, z + 98), (a, depth, z + 98)], [(a, 0, z), (a, depth, z), (a, depth, z + 98), (a, 0, z + 98)], [(b, depth, z), (b, 0, z), (b, 0, z + 98), (b, depth, z + 98)]): bars(S, q)
    S.box(a - 1, depth - 3, z + 97, b + 1, depth + 1, z + 101, "Rust", False)


kit.balcony = balcony


def poles(S, c, z, rnd):
    """Bamboo poles with the washing."""
    for k in range(rnd.randint(1, 2)):
        u, L = c - 50 + k * 80, rnd.uniform(170, 230); a, b = S.p(u, 4, z), S.p(u + rnd.uniform(-20, 20), L, z + 26)
        S.m.tube([a, b], 1.7, "Wood", 5); t = .28
        while t < .86:
            w, h = rnd.uniform(.12, .22), rnd.uniform(42, 82); p, q = (tuple(a[i] + (b[i] - a[i]) * s for i in range(3)) for s in (t, t + w))
            drape(S.m, (p[0], p[1], p[2] - h), (q[0], q[1], q[2] - h), q, p, rnd.choice(("Cloth", "Cloth", "Cloth", "StripeBlue", "Canvas")), 4, 3, 0, 2.4, rnd.randrange(10 ** 6)); t += w + .04


def escape(S, F, rnd):
    """The iron fire escape down the front of a tenement (nothing to climb: the ladder is pulled up)."""
    c, w, d = S.len / 2, min(420, S.len - 240), 92; a, b = c - w / 2, c + w / 2
    for f in range(1, F):
        z = f * FLOOR_H + 78
        for i in range(8): S.box(a, 6 + i * 11, z - 3, b, 8.4 + i * 11, z, "Iron", False)
        for (p, q, r, s) in ((a, 0, b, 3), (a, d - 3, b, d), (a, 0, a + 3, d), (b - 3, 0, b, d)): S.box(p, q, z - 8, r, s, z, "Iron", False)
        for q in ([(a, d, z), (b, d, z), (b, d, z + 94), (a, d, z + 94)], [(a, 0, z), (a, d, z), (a, d, z + 94), (a, 0, z + 94)], [(b, d, z), (b, 0, z), (b, 0, z + 94), (b, d, z + 94)]): bars(S, q)
        for u in (a + 6, b - 10): S.m.beam(S.p(u, 0, z - 92), S.p(u, d - 6, z - 6), 4, 4, "Iron", False)
        if f < F - 1:                                      # flight to the next floor, turned round each time
            s = 1 if f % 2 else -1; u0, u1 = c - s * w * .40, c + s * w * .22
            for v in (30, 74): S.m.beam(S.p(u0, v, z + 2), S.p(u1, v, z + FLOOR_H - 4), 3, 14, "Iron", False)
            for i in range(1, 12): t = i / 12; S.box(u0 + (u1 - u0) * t - 9, 32, z + FLOOR_H * t - 2, u0 + (u1 - u0) * t + 9, 74, z + FLOOR_H * t, "Iron", False)
            S.m.beam(S.p(u0, 76, z + 88), S.p(u1, 76, z + FLOOR_H + 80), 3, 3, "Iron", False)
    z = FLOOR_H + 78
    for u in (b - 66, b - 30): S.box(u, d + 1, z - 96, u + 3, d + 4, z + 190, "Iron", False)
    for i in range(9): S.box(b - 66, d + 1, z - 90 + i * 31, b - 27, d + 3, z - 87 + i * 31, "Iron", False)


def shell(spec):
    """Closed building with one solid collision block; what hangs on the front depends on the style."""
    m = _shell(spec); rnd = random.Random(spec["seed"] + 5); F, st = spec["floors"], spec["style"]
    streets = "f" + ({"L": "l", "R": "r"}.get(spec["corner"], ""))
    for s in streets:
        S = Side(m, s, spec["w"], spec["d"])
        if st == "tenement" and s == "f" and spec["w"] >= 800 and not spec.get("climb"): escape(S, F, rnd)
        if st != "tenement":
            for f in range(1, F):
                for c in kit.columns(S.len, 250):
                    z, bal = f * FLOOR_H, kit.STYLES[st]["balcony"] > 0 and (spec["seed"] + int(c)) % 100 < kit.STYLES[st]["balcony"] * 100
                    r = rnd.random()
                    if bal:
                        if r < .35: cage(S, c, z + 100, 188, 120, rnd, 95)
                    elif r < .30: cage(S, c, z + 84, 178, 172, rnd)
                    elif r < .62: kit.ac_unit(S, c + rnd.choice((-1, 1)) * 30, z + 28)
                    if r > .80: poles(S, c, z + 60, rnd)
    # billboard or tank silhouettes on the roof line are props of the layout
    return m


_shell = kit.shell


# ------------------------------------------------------------------------------------------------ neon (origin on the wall; sticks out along -Y)

def blade(i, h=460):
    """Sign standing off the wall over the pavement: both sides lit, 1 : 4."""
    m, w, v0, t = Mesh(), h / 4, 34, 11; v1 = v0 + w
    m.box(-t, -v1, 0, t, -v0, h, "NeonBox", False)
    e = t + .8; c = blade_cell(i)
    face(m, (e, -v1, 0), (e, -v0, 0), (e, -v0, h), (e, -v1, h), "Neon", c); face(m, (-e, -v0, 0), (-e, -v1, 0), (-e, -v1, h), (-e, -v0, h), "Neon", c)
    for z in (h * .12, h * .86): m.box(-2.5, -v0, z, 2.5, 0, z + 5, "Iron", False)
    m.beam((0, 0, h + 60), (0, -v1 + 8, h), 2.5, 2.5, "Iron", False)
    return m


def board(i, w=420):
    """Big board across the street on two arms, 2 : 1, both sides lit."""
    m, h, v0, t = Mesh(), w / 2, 70, 14; v1 = v0 + w
    m.box(-t, -v1, 0, t, -v0, h, "NeonBox", False); e = t + .8; c = board_cell(i)
    face(m, (e, -v1, 0), (e, -v0, 0), (e, -v0, h), (e, -v1, h), "Neon", c); face(m, (-e, -v0, 0), (-e, -v1, 0), (-e, -v1, h), (-e, -v0, h), "Neon", c)
    for z in (h * .15, h * .85): m.box(-5, -v1, z, 5, 0, z + 9, "Iron", False)
    for v in (v0 + w * .45, v1 - 12): m.beam((0, 0, h + 150), (0, -v, h + 2), 2.5, 2.5, "Iron", False)
    return m


def flat(i, w=360):
    """Board flat on the wall."""
    m, h = Mesh(), w / 2
    m.box(-w / 2, -16, 0, w / 2, 0, h, "NeonBox", False); face(m, (-w / 2, -16.8, 0), (w / 2, -16.8, 0), (w / 2, -16.8, h), (-w / 2, -16.8, h), "Neon", board_cell(i))
    return m


def roof_sign(i, w=900):
    """Letters on a scaffold over the roof."""
    m, h = Mesh(), w / 2
    m.box(-w / 2, -9, 150, w / 2, 0, 150 + h, "NeonBox", False); face(m, (-w / 2, -9.8, 150), (w / 2, -9.8, 150), (w / 2, -9.8, 150 + h), (-w / 2, -9.8, 150 + h), "Neon", board_cell(i))
    for u in [-w / 2 + 20 + k * (w - 40) / 4 for k in range(5)]:
        m.box(u - 5, 0, 0, u + 5, 10, 150 + h, "Iron", False); m.beam((u, 8, 150 + h * .7), (u, 190, 0), 7, 7, "Iron", False)
    m.box(-w / 2, -10, 0, w / 2, 14, 150 + h, "Iron", True, False)
    return m


# ------------------------------------------------------------------------------------------------ street

def lantern(m, x, y, z, r=24):
    """Red paper lantern hanging from (x, y, z)."""
    m.tube([(x, y, z), (x, y, z - 14)], .7, "Dark", 3); n, z1 = 10, z - 16
    prof = [(.42, 0), (.80, .10), (1, .30), (1, .55), (.80, .78), (.42, .88)]; H = r * 1.75
    for (a, p), (b, q) in zip(prof, prof[1:]): m.cyl(x, y, z1 - q * H, z1 - p * H, r * b, "Lantern", n, False, r * a, False)
    for t in (0, .88): m.cyl(x, y, z1 - t * H - 3, z1 - t * H + 1, r * .45, "Gold", 8, False)
    m.cyl(x, y, z1 - H * .88 - 26, z1 - H * .88 - 3, 1.5, "Lantern", 5, False, 3.2)


def lantern_string(span, seed, n=7):
    """Across a street of this width; origin in the middle at the height of the anchors."""
    rnd, m = random.Random(seed), Mesh(); sag = span * .075
    f = lambda t: (0, -span / 2 + span * t, -sag * 4 * t * (1 - t))
    m.tube([f(i / 12) for i in range(13)], 1.0, "Dark", 4)
    for i in range(n): lantern(m, *f((i + .5) / n), rnd.uniform(20, 26))
    return m


def bulbs(span, seed):
    rnd, m = random.Random(seed), Mesh()
    for k in (-1, 1):
        f = lambda t: (k * 60 + 20 * math.sin(t * 3), -span / 2 + span * t, -span * .22 * t * (1 - t))
        m.tube([f(i / 12) for i in range(13)], .8, "Dark", 4)
        for i in range(1, int(span / 45)): x, y, z = f(i * 45 / span); m.cyl(x, y, z - 9, z - 2, 3.2, "Bulb", 6, False, 1.6)
    return m


def tiled_roof(m, x0, x1, y, z, depth, rise, slot="RoofTile", curl=26):
    """Swept roof over a beam: two slopes, corners turned up, rows of tiles."""
    n = 10; L = x1 - x0
    lift = lambda t: curl * (abs(2 * t - 1) ** 5)
    for s in (-1, 1):
        for i in range(n):
            t0, t1 = i / n, (i + 1) / n; xa, xb = x0 + L * t0, x0 + L * t1
            e = lambda x, t: (x, y + s * depth, z + lift(t)); q = lambda x, t: (x, y + s * depth * .45, z + rise * .40 + lift(t) * .4); r = lambda x, t: (x, y, z + rise)
            for lo, hi in ((e, q), (q, r)):
                f = [lo(xa, t0), lo(xb, t1), hi(xb, t1), hi(xa, t0)]; m.poly(f if s < 0 else f[::-1], slot); g = [(v[0], v[1], v[2] - 7) for v in f]; m.poly(g[::-1] if s < 0 else g, "RedLacquer")
            f = [(v[0], v[1], v[2] - 7) for v in (e(xa, t0), e(xb, t1))] + [e(xb, t1), e(xa, t0)]; m.poly(f if s < 0 else f[::-1], "Gold")
        k = int(L // 24)
        for i in range(k + 1): t = i / k; x = x0 + L * t; m.tube([(x, y + s * depth * 1.01, z + lift(t) + 3), (x, y + s * depth * .45, z + rise * .40 + lift(t) * .4 + 3), (x, y, z + rise + 2)], 3.2, slot, 4)
    m.tube([(x0 - 6, y, z + rise + 22), (x0 + L * .12, y, z + rise + 5), (x1 - L * .12, y, z + rise + 5), (x1 + 6, y, z + rise + 22)], 8, "Gold", 6)


def paifang(w=760):
    """The gate over the main street: four red columns, three roofs, name board. Origin: middle of the road."""
    m = Mesh(); X = (-w / 2 - 150, -w / 2 + 6, w / 2 - 6, w / 2 + 150)
    for i, x in enumerate(X):
        big = i in (1, 2); r, h = (30, 600) if big else (24, 440)
        m.box(x - r - 14, -r - 14, 0, x + r + 14, r + 14, 60, "Stone"); m.cyl(x, 0, 60, h, r, "RedLacquer", 16, True); m.cyl(x, 0, h - 46, h - 34, r + 3, "Gold", 16, False); m.cyl(x, 0, 78, 88, r + 3, "Gold", 16, False)
    for (a, b, z, h) in ((X[0], X[1], 370, 40), (X[2], X[3], 370, 40), (X[0] - 30, X[1], 420, 30), (X[2], X[3] + 30, 420, 30), (X[1], X[2], 470, 44), (X[1], X[2], 590, 40)):
        m.box(a, -15, z, b, 15, z + h, "GreenLacquer" if h > 35 else "RedLacquer", True); m.box(a, -16.5, z + h * .4, b, 16.5, z + h * .55, "Gold", False)
    m.box(X[1] + 40, -12, 516, X[2] - 40, 12, 588, "RedLacquer", False)
    for s in (-1, 1):
        a, b = X[1] + 60, X[2] - 60; c = (0, 7 / 8, 1, 1)
        q = [(a, -12.8, 518), (b, -12.8, 518), (b, -12.8, 586), (a, -12.8, 586)] if s < 0 else [(b, 12.8, 518), (a, 12.8, 518), (a, 12.8, 586), (b, 12.8, 586)]
        face(m, *q, "Sign", c)
    for i in range(9):                                      # brackets under the roofs
        x = X[1] + 40 + i * (X[2] - X[1] - 80) / 8
        for k in range(3): m.box(x - 7, -16 - k * 14, 632 + k * 11, x + 7, 16 + k * 14, 641 + k * 11, ("GreenLacquer", "Gold", "RedLacquer")[k], False)
    tiled_roof(m, X[1] - 70, X[2] + 70, 0, 668, 105, 96, "GreenTile", 40)
    for a, b in ((X[0] - 60, X[1] - 20), (X[2] + 20, X[3] + 60)): tiled_roof(m, a, b, 0, 462, 80, 66, "GreenTile", 30)
    for x in (X[1] + 110, X[2] - 110): lantern(m, x, 0, 470, 34)
    return m


def stall(seed, w=260, d=150):
    """Market stall: trestle with crates of goods, bulbs, tarpaulin on poles. Origin: middle, the front looks to -Y."""
    rnd, m = random.Random(seed), Mesh()
    for x in (-w / 2, w / 2):
        for y, h in ((-d / 2, 215), (d / 2, 245)): m.cyl(x, y, 0, h, 2.4, "Metal", 6, False)
    slot = rnd.choice(("StripeRed", "StripeBlue", "StripeGreen", "Canvas")); drape(m, (-w / 2 - 14, -d / 2 - 40, 212), (w / 2 + 14, -d / 2 - 40, 212), (w / 2 + 14, d / 2 + 10, 246), (-w / 2 - 14, d / 2 + 10, 246), slot, 9, 6, 13, 2.2, seed + 9); drape(m, (-w / 2 - 14, -d / 2 - 41, 190), (w / 2 + 14, -d / 2 - 41, 190), (w / 2 + 14, -d / 2 - 40, 212), (-w / 2 - 14, -d / 2 - 40, 212), slot, 9, 1, 0, 2, seed + 4)
    for e in (-1, 1): m.tube([(-w / 2 - 12, e * d / 2, 213 if e < 0 else 243), (w / 2 + 12, e * d / 2, 213 if e < 0 else 243)], 1.6, "Metal", 6)
    m.box(-w / 2, -d / 2 + 6, 62, w / 2, d / 2 - 14, 67, "Wood", False); m.box(-w / 2, -d / 2 + 6, 0, w / 2, d / 2 - 14, 80, "Wood", True, False); m.box(-w / 2 + 8, -d / 2 + 14, 0, w / 2 - 8, d / 2 - 18, 62, "Dark", False); drape(m, (-w / 2 - 1, -d / 2 + 3, 4), (w / 2 + 1, -d / 2 + 3, 4), (w / 2 + 1, -d / 2 + 5, 66), (-w / 2 - 1, -d / 2 + 5, 66), "Cloth", 14, 2, 0, 2.4, seed + 2)
    for e in (-1, 1): drape(m, (e * (w / 2 + 1), -d / 2 + 5, 4), (e * (w / 2 + 1), d / 2 - 14, 4), (e * (w / 2 + 1), d / 2 - 14, 66), (e * (w / 2 + 1), -d / 2 + 5, 66), "Cloth", 6, 2, 0, 2, seed + 3)
    k = 5; cw = w / k
    for i in range(k):
        for r in range(2):
            x, y, z = -w / 2 + cw * (i + .5), -d / 2 + 36 + r * 56, 68 + r * 16; h = 16
            c = rnd.choice(("Wood", "Wood", "Paint")); m.box(x - cw / 2 + 3, y - 25, z, x + cw / 2 - 3, y + 25, z + h - 5, c, False)
            for q in ((x - cw / 2 + 3, y - 25, x + cw / 2 - 3, y - 23.4), (x - cw / 2 + 3, y + 23.4, x + cw / 2 - 3, y + 25), (x - cw / 2 + 3, y - 23.4, x - cw / 2 + 4.6, y + 23.4), (x + cw / 2 - 4.6, y - 23.4, x + cw / 2 - 3, y + 23.4)): m.box(q[0], q[1], z + h - 5, q[2], q[3], z + h + 1, c, False)
            s = rnd.choice(("Orange", "Greens", "Red", "Yellow", "Orange", "Fish"))
            for a in range(4):
                for b in range(4):
                    q = rnd.uniform(4.9, 6.0)
                    if rnd.random() < .22: continue                  # sold, eaten or rotten
                    fruit(m, x + (a - 1.5) * 10.6 + rnd.uniform(-1.8, 1.8), y + (b - 1.5) * 11 + rnd.uniform(-1.8, 1.8), z + h + rnd.uniform(-2.5, 1.5), q, s)
    for x in (-w / 4, w / 4): m.tube([(x, -20, 226), (x, -20, 186)], .6, "Dark", 3); m.cyl(x, -20, 176, 186, 4.6, "Bulb", 7, False, 2.4); m.cyl(x, -20, 186, 192, 11, "Metal", 8, False, 3)
    c = rnd.randrange(16); face(m, (-w / 2 + 12, -d / 2 + 5, 10), (-w / 2 + 58, -d / 2 + 5, 10), (-w / 2 + 58, -d / 2 + 5, 56), (-w / 2 + 12, -d / 2 + 5, 56), "Posters", poster_cell(c))
    return m


def cart(seed=1):
    """Noodle cart: steel box with a glass case, pots, umbrella, stools."""
    m = Mesh()
    m.box(-85, -42, 38, 85, 42, 92, "Steel", False); m.box(-88, -45, 92, 88, 45, 97, "Steel", False); m.box(-88, -45, 0, 88, 45, 97, "Steel", True, False)
    for x in (-58, 58):
        for y in (-46, 46): m.tube([(x + 26 * math.cos(k * math.pi / 8), y, 28 + 26 * math.sin(k * math.pi / 8)) for k in range(17)], 2.4, "Dark", 5)
    for x, y in ((-80, -40), (80, -40), (80, 40), (-80, 40)): m.box(x - 1.5, y - 1.5, 97, x + 1.5, y + 1.5, 176, "Steel", False)
    m.box(-90, -52, 176, 90, 52, 181, "StripeRed", False)
    face(m, (-80, -52.6, 150), (80, -52.6, 150), (80, -52.6, 190), (-80, -52.6, 190), "Sign", (.5, 1 / 8, 1, 2 / 8)); m.box(-82, -52, 148, 82, -50, 192, "Dark", False)
    for x, r in ((-52, 21), (-4, 21), (44, 17)): m.cyl(x, 4, 97, 124, r, "Steel", 14, False); m.cyl(x, 4, 124, 130, r + 1, "Steel", 14, False, 6)
    m.cyl(60, 0, 97, 262, 2.2, "Metal", 6); n = 8
    for k in range(n):
        a, b = k * 2 * math.pi / n, (k + 1) * 2 * math.pi / n; q = [(60 + 135 * math.cos(a), 135 * math.sin(a), 222), (60 + 135 * math.cos(b), 135 * math.sin(b), 222), (60, 0, 266)]; s = "StripeRed" if k % 2 else "Paint"
        m.poly(q, s, [(0, 0), (1, 0), (.5, 1)]); m.poly(q[::-1], s, [(.5, 1), (1, 0), (0, 0)])
    m.tube([(-40, 0, 176), (-40, 0, 168)], .7, "Dark", 3); m.cyl(-40, 0, 158, 168, 4.6, "Bulb", 7, False, 2.4)
    for x, y in ((-70, -120), (0, -128), (74, -118)): m.cyl(x, y, 41, 45, 15, "Red", 10, False); [m.box(x + p - 1.2, y + q - 1.2, 0, x + p + 1.2, y + q + 1.2, 41, "Metal", False) for p in (-10, 10) for q in (-10, 10)]
    return m


def phone_booth():
    """Telephone under a little pagoda roof."""
    m = Mesh()
    for x in (-42, 42):
        for y in (-42, 42): m.box(x - 4, y - 4, 0, x + 4, y + 4, 222, "RedLacquer", False)
    m.box(-46, 38, 0, 46, 46, 222, "RedLacquer", False); m.box(-46, -46, 0, 46, 46, 222, "RedLacquer", True, False); m.box(-20, 24, 105, 20, 38, 170, "Steel", False); m.box(-13, 20, 112, -5, 25, 162, "Dark", False)
    for y in (-47, 43): m.box(-46, y, 196, 46, y + 4, 222, "GreenLacquer", False)
    for x in (-47, 43): m.box(x, -46, 196, x + 4, 46, 222, "GreenLacquer", False); m.box(x, -40, 96, x + 3, 40, 194, "Glass", False)
    m.box(-34, -34, 214, 34, 34, 219, "TubeLight", False); tiled_roof(m, -78, 78, 0, 226, 78, 52, "GreenTile", 24); tiled_roof(m, -36, 36, 0, 282, 36, 34, "GreenTile", 14); m.cyl(0, 0, 316, 340, 5, "Gold", 8, False, 1)
    return m


def bamboo(w=600, F=3):
    """Bamboo scaffold with netting on a front; origin: middle of the wall."""
    rnd, m = random.Random(w + F), Mesh(); H = F * FLOOR_H
    for v in (-30, -110):
        for i in range(int(w / 120) + 1): u = -w / 2 + i * 120; m.tube([(u, v, 0), (u + rnd.uniform(-5, 5), v + rnd.uniform(-4, 4), H + rnd.uniform(20, 90))], 4.2, "Bamboo", 6)
        for z in range(150, int(H) + 1, 170): m.tube([(-w / 2 - 40, v, z + rnd.uniform(-5, 5)), (w / 2 + 40, v, z + rnd.uniform(-5, 5))], 3.6, "Bamboo", 5)
    for z in range(150, int(H) + 1, 340):
        for k in range(4): m.box(-w / 2, -108 + k * 20, z + 4, w / 2, -92 + k * 20, z + 8, "Wood", False)
    for i in range(3): m.tube([(-w / 2 + i * w / 3, -114, 0), (-w / 2 + (i + 1) * w / 3, -114, H * .9)], 3.2, "Bamboo", 5)
    q = [(-w / 2, -118, 170), (w / 2, -118, 170), (w / 2, -118, H), (-w / 2, -118, H)]; m.poly(q, "Net", [(0, 0), (w / 100, 0), (w / 100, H / 100), (0, H / 100)]); m.poly(q[::-1], "Net", [(0, H / 100), (w / 100, H / 100), (w / 100, 0), (0, 0)])
    return m


def poster_wall(seed):
    """A patch of bills pasted over one another, 2.4 x 1.8 m, lies on a wall; origin on the wall at the bottom."""
    rnd, m = random.Random(seed), Mesh()
    for r in range(2):
        for c in range(4):
            if rnd.random() < .12: continue
            x, z, t, s = -118 + c * 60 + rnd.uniform(-3, 3), r * 88 + rnd.uniform(-3, 3), rnd.uniform(-1.5, 1.5), rnd.uniform(56, 62); i = rnd.randrange(16); y = -1 - .15 * (r * 4 + c)
            face(m, (x, y, z), (x + s, y, z + t), (x + s - t, y, z + 84 + t), (x - t, y, z + 84), "Posters", poster_cell(i))
    return m


def laundry(span, seed):
    rnd, m = random.Random(seed), Mesh(); f = lambda t: (0, -span / 2 + span * t, -span * .3 * t * (1 - t)); m.tube([f(i / 10) for i in range(11)], .7, "Paint", 4); t = .1
    while t < .86:
        w, h = rnd.uniform(40, 85) / span, rnd.uniform(48, 95); a, b = f(t), f(t + w); k = rnd.uniform(-7, 7); q = [(k, a[1] + 2, a[2] - h), (k, b[1] - 2, b[2] - h), b, a]; s = rnd.choice(("Cloth", "Paint", "StripeBlue", "Cloth", "StripeRed")); m.poly(q, s); m.poly(q[::-1], s); t += w + rnd.uniform(.02, .06)
    return m


def billboard(i): return roof_sign(i)


def steam_vent():
    m = Mesh(); m.cyl(0, 0, 0, 170, 26, "StripeRed", 14, True); m.cyl(0, 0, 170, 176, 29, "Metal", 14, False, caps=False); return m


def road_paint(L):
    """Crossings and centre lines: L = [(x0, y0, x1, y1)] in cm."""
    m = Mesh()
    for (a, b, c, d) in L: m.poly([(a, b, .7), (c, b, .7), (c, d, .7), (a, d, .7)], "RoadPaint")
    return m
