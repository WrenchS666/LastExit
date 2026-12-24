"""
LAST EXIT - the models that carry the story of the town: the diesel sets, the clock tower with its movement, the church's stair turret, fire escapes,
the sawmill line. Same frame and Mesh as kit.py. Built after real ones: skid with tank, engine, radiator and fan, alternator, silencer, panel;
stairs winding up the walls of a tower round the shaft of the clock weights; a stone newel stair in its own turret.
"""
import math
import random

from kit import FLOOR_H, T, Mesh, Side, cross, norm, slab_holes, sub, wall_run

PI = math.pi


# ------------------------------------------------------------------------------------------------ shapes
def rod(m, a, b, r, slot, n=12, r2=None, caps=True, col=False):
    """Cylinder between any two points."""
    d = norm(sub(b, a)); u = norm(cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0))); w = cross(d, u); r2 = r if r2 is None else r2
    ring = lambda p, q: [tuple(p[k] + q * (math.cos(t) * u[k] + math.sin(t) * w[k]) for k in range(3)) for t in (i * 2 * PI / n for i in range(n))]
    A, B, L = ring(a, r), ring(b, r2), math.dist(a, b) / 100
    for i in range(n):
        j = (i + 1) % n; c = 2 * PI * max(r, r2) / 100
        m.poly([A[i], A[j], B[j], B[i]], slot, [(i / n * c, 0), ((i + 1) / n * c, 0), ((i + 1) / n * c, L), (i / n * c, L)], col)
    if caps:
        m.poly(A[::-1], slot, None, col); m.poly(B, slot, None, col)


def lathe(m, x, y, profile, slot, n=20):
    """profile: (radius, z) from bottom to top."""
    for (r0, z0), (r1, z1) in zip(profile, profile[1:]):
        for i in range(n):
            a, b = i * 2 * PI / n, (i + 1) * 2 * PI / n
            q = [(x + r0 * math.cos(a), y + r0 * math.sin(a), z0), (x + r0 * math.cos(b), y + r0 * math.sin(b), z0), (x + r1 * math.cos(b), y + r1 * math.sin(b), z1), (x + r1 * math.cos(a), y + r1 * math.sin(a), z1)]
            if r0 < .1: q = [q[0], q[2], q[3]]
            elif r1 < .1: q = q[:3]
            m.poly(q, slot)


def wheel(m, c, axis, r, t, slot, spokes=6, rim=.12, teeth=0):
    """Spoked wheel or gear around c, axis 'x' or 'y'."""
    P = (lambda u, v, w: (c[0] + w, c[1] + u, c[2] + v)) if axis == "x" else (lambda u, v, w: (c[0] + u, c[1] + w, c[2] + v))
    n = max(18, teeth or 24); ri = r * (1 - rim)
    for i in range(n):
        a, b = i * 2 * PI / n, (i + 1) * 2 * PI / n; q = lambda R, t0, w: P(R * math.cos(t0), R * math.sin(t0), w)
        f = 1 if axis == "x" else -1
        for face in ([q(ri, a, -t), q(ri, b, -t), q(r, b, -t), q(r, a, -t)], [q(ri, a, t), q(r, a, t), q(r, b, t), q(ri, b, t)], [q(r, a, -t), q(r, b, -t), q(r, b, t), q(r, a, t)], [q(ri, b, -t), q(ri, a, -t), q(ri, a, t), q(ri, b, t)]):
            m.poly(face if f > 0 else face[::-1], slot)
        if teeth:
            k = (a + b) / 2
            rod(m, q(r - 1, k, 0), q(r + r * .06 + 1, k, 0), t * .8, slot, 4)
    for i in range(spokes):
        k = i * 2 * PI / spokes
        rod(m, P(0, 0, 0), P(ri * math.cos(k), ri * math.sin(k), 0), max(1.0, r * .045), slot, 6, caps=False)
    rod(m, P(0, 0, -t * 1.6), P(0, 0, t * 1.6), r * .16 + 1, slot, 10)


def rail(m, a, b, h=95, slot="Metal", every=90, col=True, r=2.0):
    """Handrail from a to b (points on the walking surface), with posts, a middle bar and one thin collision sheet."""
    up = lambda p, z: (p[0], p[1], p[2] + z)
    n = max(1, round(math.dist(a, b) / every))
    for i in range(n + 1):
        p = tuple(a[k] + (b[k] - a[k]) * i / n for k in range(3)); rod(m, p, up(p, h), r * .9, slot, 6, caps=False)
    rod(m, up(a, h), up(b, h), r * 1.15, slot, 8); rod(m, up(a, h * .52), up(b, h * .52), r * .7, slot, 6)
    if col:
        q = [a, b, up(b, h), up(a, h)]; m.col += [q, q[::-1]]


def flight(m, p, d, w, n, rise, tread, slot, side, stringer="Wood", t=5, handrail=True, back=False, gap=0.0):
    """Open stair of n treads: starts at p (floor level, corner), climbs along d, treads reach from p along w. side: 1 = rail on the far edge of w, -1 near edge; gap: length without rail at the top."""
    for i in range(n):
        a = tuple(p[k] + d[k] * i * tread for k in range(3)); z = p[2] + (i + 1) * rise
        b = tuple(a[k] + d[k] * (tread + 3) + w[k] for k in range(3))
        m.box(a[0], a[1], z - t, b[0], b[1], z, slot, False)
        m.box(a[0], a[1], z - 22, b[0], b[1], z, slot, True, False)
        if back:
            e = tuple(a[k] + d[k] * 2 + w[k] for k in range(3)); m.box(a[0], a[1], z - rise, e[0], e[1], z - t, slot, False)
    top = n * rise
    for s in (0, 1):
        a = tuple(p[k] + w[k] * s for k in range(3)); b = tuple(a[k] + d[k] * n * tread for k in range(3))
        m.beam((a[0], a[1], a[2] + rise * .7), (b[0], b[1], b[2] + top + rise * .2), 5, 24, stringer, False)
    if handrail:
        a = tuple(p[k] + w[k] * (1 if side > 0 else 0) for k in range(3)); b = tuple(a[k] + d[k] * (n * tread) for k in range(3))
        q = 1 - gap / (n * tread); e = (a[0], a[1], a[2] + rise); f = (b[0], b[1], b[2] + top)
        rail(m, e, tuple(e[k] + (f[k] - e[k]) * q for k in range(3)), 92, "Wood" if stringer == "Wood" else "Metal")


def arches(S, u0, u1, z0, z1, ops, slot, depth=60, trim="Trim", n=12):
    """Wall strip with round-headed openings from z0: ops = (centre, width, height of the springing)."""
    cur = u0
    for (c, w, zs) in sorted(ops) + [(u1, 0, 0)]:
        a = c - w / 2
        if a - cur > .5: S.box(cur, -depth, z0, a, 0, z1, slot)
        if not w: break
        r = w / 2; pt = [(c - r * math.cos(i * PI / n), zs + r * math.sin(i * PI / n)) for i in range(n + 1)]
        for (x0, y0), (x1, y1) in zip(pt, pt[1:]):
            S.quad([(x0, 0, y0), (x1, 0, y1), (x1, 0, z1), (x0, 0, z1)], slot); S.quad([(x1, -depth, y1), (x0, -depth, y0), (x0, -depth, z1), (x1, -depth, z1)], slot)
            S.quad([(x0, -depth, y0), (x1, -depth, y1), (x1, 0, y1), (x0, 0, y0)], slot)
        k = [(c - (r + 13) * math.cos(i * PI / n), zs + (r + 13) * math.sin(i * PI / n)) for i in range(n + 1)]
        for i in range(n):                                   # voussoirs stand proud
            q = [(*pt[i], ), (*pt[i + 1], ), (*k[i + 1], ), (*k[i], )]
            S.quad([(x, 5, z) for x, z in q], trim); S.quad([(k[i][0], 5, k[i][1]), (k[i + 1][0], 5, k[i + 1][1]), (k[i + 1][0], 0, k[i + 1][1]), (k[i][0], 0, k[i][1])], trim)
        S.box(a, -depth, zs + r * .75, c + r, 0, z1, slot, True, False)
        cur = c + r


# ------------------------------------------------------------------------------------------------ power
PANEL, PANEL_T = (-174, -26, 108, 0), (-174, -26, 166, 0)   # start button: x, y, height


def genset(trailer=False, seed=1, stack=260):
    """Open diesel set, 3.3 m: tank skid, six-cylinder engine, radiator with fan, alternator, silencer, panel. Radiator at +X. Origin: middle, on the floor."""
    m, rnd = Mesh(), random.Random(seed)
    b0 = 58 if trailer else 0
    if trailer:                                              # single axle, drawbar, props
        for y in (-52, 52): m.box(-160, y - 5, 42, 165, y + 5, 56, "Rust", False)
        for x in (-150, 0, 150): m.box(x - 5, -52, 42, x + 5, 52, 56, "Rust", False)
        for s in (-1, 1):
            m.beam((165, s * 48, 54), (285, 0, 54), 9, 11, "Rust", False)
            for (r, t, sl) in ((34, 20, "Dark"), (20, 21.5, "Rust"), (7, 24, "Metal")): rod(m, (0, s * 78 - t / 2, 34), (0, s * 78 + t / 2, 34), r, sl, 20)
            for i in range(9):                               # mudguard
                a, b = PI * i / 9, PI * (i + 1) / 9; p = lambda t, y: (41 * math.cos(t), y, 34 + 41 * math.sin(t)); y0, y1 = s * 78 - 13, s * 78 + 13
                m.poly([p(a, y0), p(a, y1), p(b, y1), p(b, y0)], "Rust"); m.poly([p(b, y0), p(b, y1), p(a, y1), p(a, y0)], "Rust")
        rod(m, (0, -80, 34), (0, 80, 34), 4.5, "Rust", 8); rod(m, (285, 0, 48), (300, 0, 48), 6, "Rust", 10)
        for x, y in ((-152, 0), (262, 0)): rod(m, (x, y, 0), (x, y, 52), 3.2, "Metal", 8); m.box(x - 11, y - 11, 0, x + 11, y + 11, 2, "Rust", False)
        m.box(-165, -88, 0, 165, 88, 58, "Rust", True, False)
    g = Mesh()
    # skid: two channels, the fuel tank between them, fork pockets, lifting eyes
    for y in (-56, 56):
        g.box(-168, y - 4, 0, 168, y + 4, 26, "Rust", False); g.box(-168, y - (0 if y < 0 else 8), 23, 168, y + (8 if y < 0 else 0), 26, "Rust", False)
        for x in (-90, 90): g.box(x - 16, y - 4.6, 5, x + 16, y + 4.6, 15, "Dark", False)
        for x in (-150, 150): rod(g, (x, y - 5, 33), (x, y + 5, 33), 7, "Rust", 10)
    g.box(-160, -52, 3, 160, 52, 25, "Machine", False)
    rod(g, (-60, -47, 25), (-60, -47, 31), 5, "Metal", 12); rod(g, (-60, -47, 31), (-60, -47, 34), 7, "Dark", 12)
    for x in (-118, -30, 70):
        for y in (-34, 34): rod(g, (x, y, 26), (x, y, 34), 6, "Dark", 10)      # rubber mounts
    # engine: sump, block with ribs, heads, rocker covers
    g.box(-32, -20, 36, 92, 20, 52, "Dark", False); g.box(-38, -27, 50, 98, 27, 96, "Machine", False)
    for i in range(6):
        x = -26 + i * 20.5
        g.box(x - 2, -29, 56, x + 2, 29, 90, "Machine", False); g.box(x - 8.5, -20, 96, x + 8.5, 20, 108, "Machine", False); g.box(x - 7, -12, 108, x + 7, 12, 117, "Metal", False)
        rod(g, (x, -12, 112), (x, -30, 101), .9, "Metal", 5)                 # injector lines
        rod(g, (x, 20, 102), (x, 34, 100), 3.4, "Rust", 8)                    # exhaust ports
        for y in (-9, 9): rod(g, (x, y, 117), (x, y, 118.5), 1.4, "Rust", 6)
    rod(g, (-34, 36, 100), (84, 36, 100), 5.2, "Rust", 12); g.box(-34, -35, 92, 84, -22, 102, "Metal", False)
    # injection pump, filters, starter, dipstick, oil filler
    g.box(-14, -40, 62, 26, -28, 80, "Metal", False)
    for x, r, z in ((40, 5.5, 66), (54, 5.5, 66), (72, 6.5, 58)): rod(g, (x, -37, z), (x, -37, z + 22), r, "Paint", 12); rod(g, (x, -37, z + 22), (x, -37, z + 26), r * 1.1, "Dark", 12)
    rod(g, (-34, 36, 66), (0, 36, 66), 7, "Dark", 12); rod(g, (-24, 42, 74), (-4, 42, 74), 4, "Metal", 10)
    rod(g, (88, -6, 117), (88, -6, 126), 3.6, "Dark", 10); g.tube([(10, -29, 60), (10, -34, 80), (10, -33, 104)], .7, "Metal", 5)
    # turbocharger, air cleaner, intake pipe
    rod(g, (20, 38, 116), (20, 58, 116), 9, "Rust", 14); rod(g, (20, 44, 116), (20, 50, 116), 12, "Rust", 14); rod(g, (20, 37, 105), (20, 47, 112), 4.5, "Rust", 8)
    rod(g, (-30, -8, 141), (26, -8, 141), 14, "Dark", 18); rod(g, (-33, -8, 141), (-30, -8, 141), 15.5, "Metal", 18); g.tube([(26, -8, 141), (40, 4, 139), (44, 30, 128), (38, 52, 119), (28, 54, 116)], 5, "Dark", 9)
    for x in (-18, 14): g.box(x - 2, -10, 117, x + 2, -6, 128, "Rust", False)
    # belt drive and fan inside its guard
    for (y, z, r) in ((0, 66, 13), (0, 93, 9), (-20, 99, 6)): rod(g, (99, y, z), (104, y, z), r, "Metal", 16)
    for s in (-1, 1): g.beam((102, s * 11, 66), (102, s * 8, 93), 2, 1.4, "Dark", False)
    rod(g, (104, 0, 88), (116, 0, 88), 4, "Dark", 8)
    for i in range(7):
        a = i * 2 * PI / 7; c, s = math.cos(a), math.sin(a); p = lambda q, w, dx: (112 + dx, q * c - w * s, 88 + q * s + w * c)
        f = [p(6, -4, -2), p(33, -7, -3.5), p(33, 7, 3.5), p(6, 4, 2)]; g.poly(f, "Metal"); g.poly(f[::-1], "Metal")
    for r in (12, 20, 28, 36):
        pts = [(105, r * math.cos(i * 2 * PI / 22), 88 + r * math.sin(i * 2 * PI / 22)) for i in range(23)]; g.tube(pts, .5, "Rust", 4)
    # radiator: frame, core, stone guard, header tank with cap, hoses
    for y in (-50, 44): g.box(120, y, 26, 142, y + 6, 146, "Machine", False)
    g.box(120, -50, 140, 142, 50, 154, "Machine", False); g.box(120, -50, 26, 142, 50, 34, "Machine", False); g.box(125, -44, 34, 137, 44, 140, "Dark", False)
    for i in range(29): rod(g, (143, -44 + i * 3.14, 34), (143, -44 + i * 3.14, 140), .45, "Rust", 4, caps=False)
    for i in range(6): g.box(142.4, -46, 44 + i * 18, 144, 46, 45.6 + i * 18, "Rust", False)
    rod(g, (131, 0, 154), (131, 0, 159), 5, "Metal", 12); g.tube([(94, 10, 106), (108, 20, 118), (121, 26, 134)], 4, "Dark", 9); g.tube([(98, -16, 60), (112, -26, 48), (121, -30, 44)], 4, "Dark", 9)
    # alternator: flywheel housing, ribbed barrel, louvred end, terminal box
    rod(g, (-38, 0, 76), (-52, 0, 76), 34, "Machine", 24); rod(g, (-52, 0, 76), (-118, 0, 76), 28, "Machine", 24); rod(g, (-118, 0, 76), (-134, 0, 76), 29.5, "Metal", 24); rod(g, (-134, 0, 76), (-138, 0, 76), 20, "Dark", 20)
    for i in range(8): rod(g, (-58 - i * 7.4, 0, 76), (-60.5 - i * 7.4, 0, 76), 29.6, "Machine", 24)
    for y in (-24, 24): g.box(-110, y - 6, 26, -62, y + 6, 52, "Machine", False)
    g.box(-108, -21, 103, -66, 21, 130, "Machine", False); g.box(-104, -22, 107, -70, -21, 126, "Rust", False)
    # silencer on brackets, flexible, pipe up and out
    g.tube([(20, 58, 116), (20, 66, 126), (20, 62, 150), (20, 40, 168)], 5.4, "Rust", 10)
    for i in range(6): rod(g, (20, 63.5 - i * .3, 132 + i * 3), (20, 63.5 - i * .3, 133.6 + i * 3), 7, "Metal", 12)
    rod(g, (34, 40, 178), (-70, 40, 178), 15, "Rust", 20); rod(g, (34, 40, 178), (40, 40, 178), 15, "Rust", 20, 8); rod(g, (-70, 40, 178), (-76, 40, 178), 15, "Rust", 20, 7)
    for x in (18, -56): g.box(x - 2, 38, 118 if x > 0 else 100, x + 2, 42, 164, "Rust", False)
    if stack: g.tube([(-76, 40, 178), (-92, 40, 180), (-98, 40, 194), (-98, 40, stack)], 6, "Rust", 12)
    # batteries, cables along the skid to the breaker
    for x in (-150, -128):
        g.box(x - 9, 22, 26, x + 9, 48, 46, "Dark", False); rod(g, (x, 27, 46), (x, 27, 49), 1.6, "Metal", 8); rod(g, (x, 43, 46), (x, 43, 49), 1.6, "Metal", 8)
    g.tube([(-150, 27, 49), (-128, 43, 50), (-90, 46, 34), (-34, 40, 60)], 1.3, "Dark", 6)
    # control panel on its pedestal: gauges, lamps, key, stop button, open door
    X, Y = -158, -40
    g.box(X - 7, Y - 14, 26, X + 7, Y + 14, 98, "Machine", False); g.box(X - 12, Y - 27, 98, X + 12, Y + 27, 150, "Machine", False); g.box(X - 13, Y - 24, 101, X - 12, Y + 24, 147, "Dark", False)
    for i, (y, z, r) in enumerate(((-15, 135, 5.4), (-2, 135, 5.4), (11, 135, 5.4), (-15, 121, 3.6), (-6, 121, 3.6))): rod(g, (X - 13, Y + y, z), (X - 14.4, Y + y, z), r, "Metal", 16); rod(g, (X - 14.4, Y + y, z), (X - 14.7, Y + y, z), r * .84, "Dial", 16); g.beam((X - 14.9, Y + y, z), (X - 14.9, Y + y - r * .5, z + r * .5), .7, .5, "Dark", False)
    for i in range(4): rod(g, (X - 13, Y + 4 + i * 5, 121), (X - 15, Y + 4 + i * 5, 121), 1.3, ("Glass", "Rust", "Glass", "Dark")[i], 8)
    g.box(X - 14, Y - 20, 105, X - 13, Y - 4, 114, "Metal", False); g.box(X - 13, Y + 27, 98, X + 6, Y + 29, 150, "Machine", False)
    g.tube([(X, Y, 98), (X + 10, Y + 14, 84), (-110, -14, 132), (-88, -10, 130)], 2.2, "Dark", 7)
    g.box(-168, -60, 0, 168, 60, 26, "Rust", True, False); g.box(-140, -34, 26, 146, 48, 150, "Rust", True, False); g.box(X - 14, Y - 28, 26, X + 12, Y + 30, 150, "Rust", True, False)
    m.merge(g, 0, 0, b0)
    return m


def set_down(a, x, y, z, yaw, trailer=False):
    """Places a diesel set (its own mesh, drawn only from nearby) and says where the start button sits: floor position, facing, height."""
    bx, by, bz, _ = PANEL_T if trailer else PANEL
    a.setdefault("props", []).append(("GensetTrailer" if trailer else "Genset", x, y, z, yaw))
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    a["generator"] = (x + bx * c - by * s, y + bx * s + by * c, z, yaw + 180, bz)


def switchboard(m, x, y, z, w=180, face=1):
    """Steel cubicles with a cable tray, backs to a wall (face: +1 looks to +Y)."""
    n = int(w / 60)
    for i in range(n):
        x0 = x + i * 60; y0, y1 = (y, y + 45) if face > 0 else (y - 45, y); f = y1 if face > 0 else y0
        m.box(x0 + 1, y0, z, x0 + 59, y1, z + 200, "Machine"); q = lambda v: (min(f, f + face * v), max(f, f + face * v))
        m.box(x0 + 5, q(1.2)[0], z + 12, x0 + 55, q(1.2)[1], z + 192, "Metal", False)
        for k in range(3): rod(m, (x0 + 16 + k * 14, f, z + 170), (x0 + 16 + k * 14, f + face * 3, z + 170), 5, "Dial", 12)
        m.box(x0 + 24, q(5)[0], z + 100, x0 + 36, q(5)[1], z + 130, "Dark", False)
        for k in range(5): m.box(x0 + 12, q(2)[0], z + 24 + k * 6, x0 + 48, q(2)[1], z + 27 + k * 6, "Dark", False)
    m.box(x, y - 45 if face < 0 else y, z + 236, x + w, y if face < 0 else y + 45, z + 240, "Metal", False)
    for k in range(5): m.tube([(x + 4, y + face * (6 + k * 7), z + 243), (x + w - 4, y + face * (6 + k * 7), z + 243)], 2, "Dark", 5)


def repeater():
    """Emergency radio: two racks and a battery bank on a pallet, cables to the masts above."""
    m, x, y, z = Mesh(), 0, 0, 0
    for i in range(2):
        x0 = x + i * 66
        m.box(x0, y, z + 8, x0 + 60, y + 60, z + 185, "Machine")
        for k in range(7): m.box(x0 + 5, y - 2, z + 20 + k * 22, x0 + 55, y, z + 38 + k * 22, ("Dark", "Metal", "Dark", "Paint")[k % 4], False)
        for k in range(12): rod(m, (x0 + 10 + k * 3.6, y - 2, z + 48), (x0 + 10 + k * 3.6, y - 3, z + 48), .8, "Lamp" if k % 3 == 0 else "Glass", 6)
    for i in range(4): m.box(x + 142 + (i % 2) * 34, y + 4, z + 8 + (i // 2) * 34, x + 172 + (i % 2) * 34, y + 54, z + 36 + (i // 2) * 34, "Dark"); m.box(x + 142 + (i % 2) * 34, y + 2, z + 14 + (i // 2) * 34, x + 172 + (i % 2) * 34, y + 4, z + 22 + (i // 2) * 34, "Paint", False)
    m.box(x - 6, y - 6, z, x + 216, y + 66, z + 8, "Wood")
    m.tube([(x + 30, y + 40, z + 185), (x + 30, y + 40, z + 260), (x + 20, y + 60, z + 420)], 2, "Dark", 6); m.tube([(x + 90, y + 40, z + 185), (x + 80, y + 50, z + 280), (x + 26, y + 62, z + 420)], 2, "Dark", 6)
    return m


# ------------------------------------------------------------------------------------------------ clock tower
def clock_movement():
    """The turret clock on its trestles; origin: middle of the frame, on the floor of the clock room (350, 330)."""
    m = Mesh()
    # the movement: cast-iron frame on trestles, trains of wheels, barrels with rope, shafts to the four dials
    x, y, z = 0, 0, 0
    for e in (-72, 72): m.box(x + e - 9, y - 46, z, x + e + 9, y + 46, z + 58, "Wood")
    for v in (-36, 36):
        m.box(x - 92, y + v - 3, z + 58, x + 92, y + v + 3, z + 68, "Machine", False); m.box(x - 92, y + v - 3, z + 146, x + 92, y + v + 3, z + 153, "Machine", False)
        for e in (-88, -30, 30, 88): m.box(x + e - 3, y + v - 3, z + 68, x + e + 3, y + v + 3, z + 146, "Machine", False)
    for (dx, dz, R, th, tt) in ((-58, 96, 30, 1.6, 40), (-22, 124, 17, 1.4, 26), (4, 96, 30, 1.6, 40), (34, 126, 15, 1.4, 24), (62, 98, 26, 1.6, 36)):
        wheel(m, (x + dx, y - 20, z + dz), "y", R, th, "Copper", 6, .14, tt); rod(m, (x + dx, y - 38, z + dz), (x + dx, y + 38, z + dz), 2, "Metal", 8)
    for dx in (-58, 62):
        rod(m, (x + dx, y - 12, z + 96), (x + dx, y + 30, z + 96), 12, "Wood", 16)
        for k in range(9): rod(m, (x + dx, y - 9 + k * 4, z + 96), (x + dx, y - 6.5 + k * 4, z + 96), 13.2, "Rust", 14, caps=False)
    m.box(x - 96, y - 44, z, x + 96, y + 44, z + 154, "Wood", True, False)
    rod(m, (x, y, z + 146), (x, y, z + 215), 1.8, "Metal", 8); m.box(x - 11, y - 11, z + 205, x + 11, y + 11, z + 227, "Machine", False)
    for (dx, dy) in ((1, 0), (-1, 0), (0, 1), (0, -1)): rod(m, (x + dx * 10, y + dy * 10, z + 216), (dx * 318, 20 + dy * 318 if dy else y, z + 216), 1.4, "Metal", 6)
    return m


def clock_tower():
    """N: 7 x 7 m stone tower. Stairs wind up the walls around the shaft of the clock weights to the clock room (12.9 m, the radio repeater) and the bells."""
    m, W, top, room = Mesh(), 700.0, 1720.0, 1290.0
    a = {"ladders": [], "props": []}
    for s in "fblr":
        S = Side(m, s, W, W)
        door = s in "fb"
        wall_run(S, 0, 430, [(350, 124, 0, 250)] if door else [], "Stone", True, True)
        for (z0, v) in ((0, 26), (60, 18)):                  # battered plinth
            for (u0, u1) in (((-v, 280), (420, W + v)) if door else ((-v, W + v),)): S.box(u0, 0, z0, u1, v, z0 + 60, "Stone", False)
        if door:
            for e in (-1, 1): S.box(350 + e * 73 - 11, 0, 0, 350 + e * 73 + 11, 30, 262, "Trim", False)
            S.box(266, 0, 250, 434, 34, 278, "Trim", False); S.box(340, 0, 278, 360, 38, 300, "Trim", False)
        for i in range(1, 4):
            z = i * 430; op = [(350, 74, z + 120, z + 330)] if i < 3 else []
            wall_run(S, z, z + 430, op, "Stone", True, True)
            for (zz, v, h) in ((z - 24, 16, 12), (z - 12, 24, 12)): S.box(-v, 0, zz, W + v, v, zz + h, "Trim", False)
            for q in op:                                      # lancets with sill, reveal and iron bars
                S.box(300, 0, q[2] - 12, 400, 20, q[2], "Trim", False); S.box(302, 0, q[3], 398, 14, q[3] + 18, "Trim", False)
                for e in (-1, 1): S.box(350 + e * 44 - 7, 0, q[2], 350 + e * 44 + 7, 11, q[3], "Trim", False)
                for u in (332, 350, 368): S.box(u - 1, -14, q[2], u + 1, -12, q[3], "Rust", False)
        for z in range(130, 1700, 56):                       # quoins
            k = 46 if (z // 56) % 2 else 30
            for u0, u1 in ((-5, k), (W - k, W + 5)): S.box(u0, 0, z, u1, 5, z + 44, "Trim", False)
        # dial: stone ring, opal glass, iron numerals and hands
        c = 1505.0; n = 40; P = lambda r, t, v: (350 + r * math.cos(t), v, c + r * math.sin(t))
        for (r0, r1, v0, v1) in ((128, 152, 0, 26), (112, 128, 0, 16)):
            for i in range(n):
                t0, t1 = i * 2 * PI / n, (i + 1) * 2 * PI / n
                S.quad([P(r0, t0, v1), P(r0, t1, v1), P(r1, t1, v1), P(r1, t0, v1)][::-1] if False else [P(r1, t0, v1), P(r1, t1, v1), P(r0, t1, v1), P(r0, t0, v1)], "Trim")
                S.quad([P(r1, t0, v0), P(r1, t1, v0), P(r1, t1, v1), P(r1, t0, v1)], "Trim"); S.quad([P(r0, t0, v1), P(r0, t1, v1), P(r0, t1, v0), P(r0, t0, v0)], "Trim")
        S.quad([P(113, i * 2 * PI / n, 5) for i in range(n)], "Dial")
        for k in range(60):
            t = k * PI / 30; r0, e = (84, 3.4) if k % 5 == 0 else (101, 1); d, x = (math.cos(t), math.sin(t)), (-math.sin(t), math.cos(t))
            S.quad([(350 + r * d[0] + q * x[0], 6.5, c + r * d[1] + q * x[1]) for r, q in ((r0, -e), (107, -e), (107, e), (r0, e))], "Dark")
        for t, l, e in ((2.2, 62, 5), (.62, 94, 3.6)):
            d, x = (math.cos(t), math.sin(t)), (-math.sin(t), math.cos(t))
            S.quad([(350 + r * d[0] + q * x[0], 9, c + r * d[1] + q * x[1]) for r, q in ((-20, -e), (l * .8, -e), (l, 0), (l * .8, e), (-20, e))], "Dark")
        x0, y0, _ = S.p(350, 5, 0); x1, y1, _ = S.p(350, 11, 0); rod(m, (x0, y0, c), (x1, y1, c), 6, "Dark", 12)
        for (zz, v, h) in ((top - 40, 14, 14), (top - 26, 26, 12), (top - 14, 38, 14)): S.box(-v, 0, zz, W + v, v, zz + h, "Trim", zz > top - 20)
        for k in range(12): S.box(18 + k * 56, 0, top - 62, 42 + k * 56, 24, top - 40, "Trim", False)      # corbels
        arches(S, 0, W, top, top + 380, [(215, 170, top + 190), (485, 170, top + 190)], "Stone")
        for cc in (215, 485):                                # balustrade in the openings, broken louvres above
            S.box(cc - 85, -34, top, cc + 85, -14, top + 14, "Trim"); S.box(cc - 85, -36, top + 72, cc + 85, -12, top + 86, "Trim")
            for k in range(6): x0, y0, _ = S.p(cc - 70 + k * 28, -24, 0); lathe(m, x0, y0, [(6, top + 14), (8, top + 26), (4, top + 50), (6, top + 72)], "Trim", 8)
            for k in range(5):
                if (k * 7 + int(cc) + ord(s)) % 5 > 1: S.box(cc - 84, -50 + k % 2, top + 200 + k * 13, cc + 84 - (k * 37 % 60), -34, top + 203 + k * 13, "Wood", False)
        for (zz, v, h) in ((top + 366, 12, 14), (top + 380, 26, 14)): S.box(-v, 0, zz, W + v, v, zz + h, "Trim", False)
        S.box(330, -T, 250, 370, -T + .5, 262, "Trim", False) if door else None
    m.box(0, 0, top + 380, W, W, top + 394, "Stone")
    c = [(-26, -26, top + 394), (W + 26, -26, top + 394), (W + 26, W + 26, top + 394), (-26, W + 26, top + 394)]; q = [(110, 110, top + 560), (W - 110, 110, top + 560), (W - 110, W - 110, top + 560), (110, W - 110, top + 560)]; apex = (W / 2, W / 2, top + 1060)
    for i in range(4):                                       # bell-cast slate roof, pinnacles, vane
        j = (i + 1) % 4; m.poly([c[i], c[j], q[j], q[i]], "RoofTile", None, True); m.poly([q[i], q[j], apex], "RoofTile", None, True)
        rod(m, (q[i][0], q[i][1], q[i][2] + 1), apex, 5, "Metal", 6)
        x, y = (30, W - 30)[i in (1, 2)], (30, W - 30)[i > 1]
        m.box(x - 34, y - 34, top + 394, x + 34, y + 34, top + 480, "Stone"); lathe(m, x, y, [(44, top + 480), (40, top + 492), (0, top + 640)], "Trim", 8)
    rod(m, (W / 2, W / 2, top + 1050), (W / 2, W / 2, top + 1230), 3, "Rust", 8); lathe(m, W / 2, W / 2, [(0, top + 1090), (13, top + 1104), (13, top + 1110), (0, top + 1124)], "Rust", 12)
    for d in ((1, 0), (0, 1)): rod(m, (W / 2 - 44 * d[0], W / 2 - 44 * d[1], top + 1160), (W / 2 + 44 * d[0], W / 2 + 44 * d[1], top + 1160), 1.6, "Rust", 6)
    m.box(W / 2 - 40, W / 2 - 1, top + 1190, W / 2 + 34, W / 2 + 1, top + 1214, "Rust", False)
    m.box(T, T, -8, W - T, W - T, 1, "Cobble")
    # stairs: eight flights of 2.15 m, a landing in every corner
    lo, hi, w, run, rise = T, W - T, 110.0, W - 2 * T - 220.0, 215 / 12.0
    A, B = lo + w, hi - w
    legs = [((lo, A), (0, 1), (w, 0)), ((A, B), (1, 0), (0, w)), ((B, B), (0, -1), (w, 0)), ((B, lo), (-1, 0), (0, w))]
    corner = [(lo, B), (B, B), (B, lo), (lo, lo)]
    for k in range(8):
        (x, y), d, ww = legs[k % 4]; z = k * 215.0
        flight(m, (x, y, z), (*d, 0), (*ww, 0), 11, rise, run / 11, "Wood", 1 if k % 4 in (0, 3) else -1, gap=100.0 if z + 215 == room else 0.0)    # the way into the clock room
        cx, cy = corner[k % 4]; z1 = z + 215
        if z1 not in (room, top):
            m.box(cx, cy, z1 - 6, cx + w, cy + w, z1, "Wood", False); m.box(cx, cy, z1 - 22, cx + w, cy + w, z1, "Wood", True, False)
            for e in (18, w - 18): m.box(cx, cy + e - 6, z1 - 24, cx + w, cy + e + 6, z1 - 6, "Wood", False)
            ix, iy = (A if cx == lo else B), (A if cy == lo else B)
            m.box(ix - 6, iy - 6, z1 - 60, ix + 6, iy + 6, z1 + 100, "Wood")
            m.beam((ix, iy, z1 - 60), ((cx + w / 2), (cy + w / 2), z1 - 12), 9, 11, "Wood", False)
    # clock weights: two stacks of iron on wire ropes, the pendulum, and what is left of the shaft's boarding
    for (x, y, z, h) in ((290, 330, 420, 110), (410, 330, 905, 84)):
        rod(m, (x, y, z + h), (x, y, room - 20), .8, "Dark", 5); [rod(m, (x, y, z + i * 14), (x, y, z + i * 14 + 12.5), 21, "Rust", 18) for i in range(int(h // 14))]; rod(m, (x, y, z - 6), (x, y, z + h + 14), 2.4, "Metal", 8)
    rod(m, (350, 420, 960), (350, 420, room - 20), 1.4, "Metal", 6); rod(m, (350, 414, 945), (350, 426, 945), 24, "Metal", 22)
    for (x, y) in ((A + 26, A + 26), (B - 26, A + 26), (B - 26, B - 26), (A + 26, B - 26)): m.box(x - 7, y - 7, 0, x + 7, y + 7, room - 22, "Wood")
    for z in range(430, int(room) - 200, 430):
        for y in (A + 26, B - 26): m.box(A + 26, y - 6, z - 16, B - 26, y + 6, z, "Wood", False)
        for x in (A + 26, B - 26): m.box(x - 6, A + 26, z - 32, x + 6, B - 26, z - 16, "Wood", False)
    r = random.Random(4)
    for i in range(18):                                      # boards round the foot of the shaft
        if r.random() < .72: x = A + 34 + i * 19.5; m.box(x, A + 17, 0, x + 17, A + 20, r.uniform(96, 150), "Wood", False)
    m.box(A + 26, A + 15, 0, B - 26, A + 22, 120, "Wood", True, False)
    # clock room and belfry floors
    slab_holes(m, T, T, hi, hi, room - 14, room, [(lo, B, B, hi)], "Wood"); slab_holes(m, T, T, hi, hi, top - 14, top, [(A, lo, hi, A)], "Wood")     # clear over the landing below, or the head hits the floor
    for z in (room, top):
        for x in (146, 280, 410, 534): m.box(x, T if z == room else A, z - 38, x + 20, B if z == room else hi, z - 14, "Wood", False)
    rail(m, (lo, B - 3, room), (B - 100, B - 3, room), 100, "Wood"); rail(m, (A, A + 3, top), (hi, A + 3, top), 100, "Wood")
    for s in "fblr":                                         # dial backs inside
        S = Side(m, s, W, W); S.quad([(350 - 112 * math.cos(i * 2 * PI / 32), -T - 1, 1505 + 112 * math.sin(i * 2 * PI / 32)) for i in range(32)], "Dial")
        for k in range(4): S.box(350 - 112, -T - 5, 1424 + k * 54 - 2, 350 + 112, -T - 1, 1424 + k * 54 + 2, "Rust", False)
    # the bell in its headstock, wheel and rope
    lathe(m, 350, 350, [(62, top + 96), (60, top + 100), (50, top + 116), (43, top + 142), (38, top + 172), (30, top + 188), (10, top + 194), (0, top + 195)], "Copper", 28); lathe(m, 350, 350, [(0, top + 180), (28, top + 176), (36, top + 160), (46, top + 118), (57, top + 97), (62, top + 96)], "Dark", 28)
    rod(m, (350, 350, top + 188), (350, 350, top + 112), 3, "Rust", 8); lathe(m, 350, 350, [(0, top + 92), (9, top + 101), (0, top + 112)], "Rust", 12)
    m.box(262, 334, top + 196, 438, 366, top + 226, "Wood"); wheel(m, (450, 350, top + 196), "x", 74, 3, "Wood", 8, .1)
    for ex in (246, 470):
        for e in (-1, 1): m.beam((ex, 350 + e * 62, top), (ex, 350 + e * 8, top + 200), 12, 12, "Wood")
        m.box(ex - 7, 300, top + 60, ex + 7, 400, top + 72, "Wood", False)
    m.box(300, 300, top + 96, 400, 400, top + 196, "Rust", True, False)
    # emergency radio of the evacuation: racks and batteries here, masts at the bells; a small petrol set keeps it alive
    for (dx, h) in ((0, 330), (24, 290)): rod(m, (660, 640 - dx, top + 60), (690, 660 - dx, top + 60 + h * .2), 1.6, "Metal", 6); rod(m, (706, 666 - dx, top - 10), (706, 666 - dx, top + h), 1.8, "Metal", 6)
    m.tube([(170, 108, room + 420), (300, 600, top + 4), (640, 640, top + 6), (704, 660, top + 40)], 2, "Dark", 6)
    a["props"] += [("ClockMovement", 350, 330, room, 0), ("Repeater", 150, 48, room, 0), ("PortableGen", 460, 96, room, 180), ("Jerrycan", 540, 70, room, 20), ("Jerrycan", 566, 96, room, 75), ("CrateC", 600, 380, room, 88), ("CrateA", 110, 560, 0, 12), ("Barrel", 590, 200, 0, 0)]
    m.tube([(425, 96, room + 30), (400, 110, room + 2), (366, 100, room + 2), (350, 84, room + 14)], 1.5, "Dark", 6)
    m.box(428, 40, room, 492, 46, room + 128, "Machine", False); m.box(432, 46, room + 74, 488, 56, room + 128, "Machine"); m.box(436, 56, room + 80, 484, 57, room + 122, "Dark", False)      # change-over panel on the wall
    a["generator"] = (460, 62, room, 90, 100)
    return m, a


# ------------------------------------------------------------------------------------------------ newel stair
def stair_turret(H, door_z, a0, R=172.0, r0=20.0, wall=26.0, rise=17.6, slot="Brick"):
    """Round turret with a stone newel stair from 0 to H. Openings (110 wide) at angle a0 (degrees) on the ground and at door_z. Origin: the axis."""
    m = Mesh(); n = round(H / rise); rise = H / n; per = n / (round(n / 18 - .95) + .95); st = 2 * PI / per; k = 34; base = math.radians(a0)
    P = lambda r, t, z: (r * math.cos(t), r * math.sin(t), z)
    half = math.asin(56 / R)
    def ring(z0, z1, gap):
        for i in range(k):
            t0, t1 = base + half + (2 * PI - 2 * half) * i / k if gap else base + 2 * PI * i / k, base + half + (2 * PI - 2 * half) * (i + 1) / k if gap else base + 2 * PI * (i + 1) / k
            uv = [(R * t0 / 100, z0 / 100), (R * t1 / 100, z0 / 100), (R * t1 / 100, z1 / 100), (R * t0 / 100, z1 / 100)]
            m.poly([P(R + wall, t0, z0), P(R + wall, t1, z0), P(R + wall, t1, z1), P(R + wall, t0, z1)], slot, uv, True); m.poly([P(R, t1, z0), P(R, t0, z0), P(R, t0, z1), P(R, t1, z1)], "InteriorWall", [uv[1], uv[0], uv[3], uv[2]], True)
        if gap:
            for t, f in ((base - half, -1), (base + half, 1)):
                q = [P(R, t, z0), P(R + wall, t, z0), P(R + wall, t, z1), P(R, t, z1)]; m.poly(q[::f], "Trim", None, True)
    def lintel(z):
        for i in range(6):
            t0, t1 = base - half + 2 * half * i / 6, base - half + 2 * half * (i + 1) / 6; q = [P(R, t0, z), P(R + wall, t0, z), P(R + wall, t1, z), P(R, t1, z)]; m.poly(q[::-1], "Trim", None, True)
    ring(0, 225, True); ring(225, door_z, False); lintel(225); ring(door_z, door_z + 225, True); lintel(door_z + 225); ring(door_z + 225, door_z + 262, False)
    for z in (door_z * .36, door_z * .7, door_z + 250):
        for i in range(24): t0, t1 = 2 * PI * i / 24, 2 * PI * (i + 1) / 24; e = R + wall + 7; q = lambda r, t, zz: P(r, t, zz); m.poly([q(e, t0, z), q(e, t1, z), q(e, t1, z + 14), q(e, t0, z + 14)], "Trim"); m.poly([q(e, t0, z + 14), q(e, t1, z + 14), q(R + wall, t1, z + 14), q(R + wall, t0, z + 14)], "Trim"); m.poly([q(R + wall, t0, z), q(R + wall, t1, z), q(e, t1, z), q(e, t0, z)], "Trim")
    # the last tread ends at the upper door; the first one starts one door width past the lower door
    t_end = base + half * .2; first = t_end - n * st
    for i in range(n):
        t0, t1, z = first + i * st, first + (i + 1) * st, (i + 1) * rise; tm = (t0 + t1) / 2; zb = max(0, z - 24)
        o = [P(R + 2, t0, z), P(R + 2, tm, z), P(R + 2, t1, z)]; c0, c1 = P(r0 - 4, t0, z), P(r0 - 4, t1, z); d = lambda p, zz: (p[0], p[1], zz)
        m.poly([c0, *o, c1], "Concrete", None, True); m.poly([d(c1, zb), *[d(p, zb) for p in reversed(o)], d(c0, zb)], "Concrete", None, True)
        m.poly([d(c0, zb), d(o[0], zb), o[0], c0], "Concrete", None, True); m.poly([d(o[2], zb), d(c1, zb), c1, o[2]], "Concrete", None, True)
    top = [P(R + 2, base - half - .1 + (2 * half + .2) * i / 6, H) for i in range(7)]
    m.poly([(0, 0, H), *top], "Concrete", None, True); m.poly([(p[0], p[1], H - 18) for p in reversed([(0, 0, H), *top])], "Concrete", None, True)
    rod(m, (0, 0, 0), (0, 0, H + 110), r0, "Concrete", 14, col=True)
    t = base + half + .1; q = [P(r0 - 4, t, H), P(R + 2, t, H), P(R + 2, t, H + 100), P(r0 - 4, t, H + 100)]; t += .06      # breast wall at the end of the stair
    q2 = [P(r0 - 4, t, H), P(R + 2, t, H), P(R + 2, t, H + 100), P(r0 - 4, t, H + 100)]; m.poly(q, "Concrete", None, True); m.poly(q2[::-1], "Concrete", None, True); m.poly([q[3], q[2], q2[2], q2[3]], "Trim", None, True)
    m.poly([P(R + 1, 2 * PI * i / 24, 0.5) for i in range(24)], "Concrete", None, True)
    lathe(m, 0, 0, [(R + wall + 14, door_z + 258), (R + wall + 10, door_z + 266), (0, door_z + 640)], "RoofTile", 24); rod(m, (0, 0, door_z + 630), (0, 0, door_z + 700), 2.5, "Rust", 6)
    for i in range(k): t0, t1 = 2 * PI * i / k, 2 * PI * (i + 1) / k; m.col.append([P(R + wall + 14, t0, door_z + 258), P(R + wall + 14, t1, door_z + 258), (0, 0, door_z + 640)])
    for j in range(4):                                       # slits
        t = base + 2.2 + j * 1.35; z = 330 + j * door_z * .2; u = (-math.sin(t), math.cos(t)); c = P(R + wall + 1.5, t, 0); f = lambda e, zz: (c[0] + u[0] * e, c[1] + u[1] * e, zz)
        m.poly([f(-8, z), f(8, z), f(8, z + 90), f(-8, z + 90)], "Dark")
    return m


# ------------------------------------------------------------------------------------------------ fire escape
def fire_escape(levels, w=640.0, parapet=90.0):
    """Steel stairs on a facade, 1.7 m deep: a flight in front, the gallery behind it, and steps over the parapet. Origin: middle of the wall line, extends along -Y."""
    m, H = Mesh(), levels * FLOOR_H
    y0, ym, y1 = -172.0, -90.0, -6.0; x0, x1 = -w / 2, w / 2; n = 20; run = 430.0; tread = run / (n - 1); rise = FLOOR_H / n; s0 = x0 + 96
    def grate(a, b, c, d, z):
        for i in range(int((d - b) // 7) + 1): m.box(a, b + i * 7, z - 3, c, min(b + i * 7 + 1.4, d), z, "Rust", False)
        for (p, q, r, s) in ((a, b, c, b + 4), (a, d - 4, c, d), (a, b, a + 4, d), (c - 4, b, c, d)): m.box(p, q, z - 12, r, s, z + .5, "Rust", False)
        for i in range(1, int((c - a) // 80) + 1): m.box(min(a + i * 80, c - 3), b, z - 9, min(a + i * 80 + 3, c), d, z - 2, "Rust", False)
        m.box(a, b, z - 12, c, d, z, "Rust", True, False)
    for l in range(levels):
        z = l * FLOOR_H + (0 if l == 0 else 0)
        for i in range(n - 1):
            zz, xx = z + (i + 1) * rise, s0 + i * tread
            m.box(xx, y0 + 4, zz - 2.5, xx + tread + 3, ym - 4, zz, "Rust", False); m.box(xx, y0 + 4, zz - 20, xx + tread + 2, ym - 4, zz, "Rust", True, False); m.box(xx, y0 + 4, zz - 5, xx + 2, ym - 4, zz, "Metal", False)
        a, b = (s0, z + rise * .6), (s0 + run, z + FLOOR_H - rise * .4)
        for y in (y0 + 3, ym - 3): m.beam((a[0], y, a[1]), (b[0], y, b[1]), 4, 22, "Rust", False)
        for y in ((y0 + 3, ym - 3) if l else (y0 + 3, ym - 3)): rail(m, (s0, y, z + rise), (s0 + run, y, z + FLOOR_H), 92, "Rust", 110)
        z1 = z + FLOOR_H
        grate(x0, ym, x1, y1, z1); grate(s0 + run, y0, x1, ym, z1); grate(x0, y0, s0 - 4, ym, z1)
        rail(m, (x0, y0 + 2, z1), (s0 - 4, y0 + 2, z1), 104, "Rust"); rail(m, (s0 + run, y0 + 2, z1), (x1, y0 + 2, z1), 104, "Rust")
        for x in (x0 + 2, x1 - 2): rail(m, (x, y0 + 2, z1), (x, y1, z1), 104, "Rust")
        for x in (x0 + 20, 0, x1 - 20):                       # brackets into the wall
            m.beam((x, y1, z1 - 90), (x, y0 + 20, z1 - 12), 6, 6, "Rust", False); m.box(x - 8, -8, z1 - 104, x + 8, 0, z1 - 4, "Rust", False)
    for x in (x0 + 4, x1 - 4): m.box(x - 5, y0, 0, x + 5, y0 + 10, H, "Rust")
    rail(m, (s0, ym, H), (s0 + run, ym, H), 104, "Rust")
    e = s0 + run + 30                                        # over the parapet: steps turn back from the landing
    for i in range(5): m.box(e - (i + 1) * 26, y1 - 76, H, e - i * 26, y1, H + (i + 1) * 18, "Rust")
    m.box(e - 210, y1 - 76, H, e - 130, 32, H + parapet + 2, "Rust")
    for i in range(4): m.box(e - 210, 32 + i * 27, H, e - 130, 59 + i * 27, H + parapet - (i + 1) * 18, "Rust")
    rail(m, (e - 208, y1 - 76, H + parapet), (e - 208, 32, H + parapet), 90, "Rust")
    return m


# ------------------------------------------------------------------------------------------------ sawmill
def sawmill_line():
    """Head saw with its log carriage, roller table, edger and stacks of boards; runs 17 m along +X."""
    m, x, y = Mesh(), 0, 0
    r = random.Random(12)
    for e in (0, 86): m.box(x, y + e - 3, 0, x + 760, y + e + 3, 9, "Rust", False); m.box(x, y + e - 1.6, 9, x + 760, y + e + 1.6, 13, "Metal", False)
    for i in range(20): m.box(x + i * 40, y - 16, 0, x + i * 40 + 16, y + 102, 4, "Wood", False)
    cx = x + 90                                              # carriage with a clamped log
    m.box(cx, y - 6, 24, cx + 420, y + 92, 34, "Machine")
    for i in range(3): m.box(cx + 40 + i * 160, y + 60, 34, cx + 56 + i * 160, y + 84, 120, "Machine"); m.box(cx + 40 + i * 160, y + 8, 34, cx + 56 + i * 160, y + 62, 44, "Metal", False); m.beam((cx + 48 + i * 160, y + 62, 112), (cx + 48 + i * 160, y + 26, 100), 5, 5, "Rust", False)
    for dx in (40, 380):
        for e in (0, 86): rod(m, (cx + dx, y + e - 4, 22), (cx + dx, y + e + 4, 22), 11, "Metal", 14)
    rod(m, (cx - 30, y + 34, 72), (cx + 460, y + 34, 74), 27, "LogBark", 16, 25, col=True)
    # band saw: two wheels, the blade, column and motor
    bx = x + 640; m.box(bx - 60, y - 96, 0, bx + 60, y - 30, 40, "Concrete"); m.box(bx - 22, y - 86, 40, bx + 22, y - 52, 300, "Machine")
    for z in (96, 262): wheel(m, (bx, y - 34, z), "y", 62, 6, "Machine", 5, .16)
    for e in (-61, 61): m.box(bx + e - .6, y - 40, 96, bx + e + .6, y - 28, 262, "Metal", False)
    m.box(bx - 70, y - 44, 30, bx + 70, y - 24, 330, "Machine", True, False); rod(m, (bx + 96, y - 92, 60), (bx + 96, y - 40, 60), 22, "Machine", 16); rod(m, (bx + 96, y - 40, 60), (bx + 96, y - 30, 60), 13, "Dark", 14)
    # roller table, a few boards still on it
    tx = x + 800
    for e in (0, 78): m.box(tx, y + e - 4, 66, tx + 900, y + e + 4, 80, "Machine", False)
    for i in range(24): rod(m, (tx + 20 + i * 37, y + 3, 78), (tx + 20 + i * 37, y + 75, 78), 6.5, "Metal", 12)
    for i in range(7):
        for e in (0, 78): m.box(tx + 10 + i * 146, y + e - 4, 0, tx + 18 + i * 146, y + e + 4, 66, "Rust", False)
    m.box(tx, y - 4, 0, tx + 900, y + 82, 84, "Rust", True, False)
    for i in range(4): m.beam((tx + 90 + r.uniform(0, 90), y + 12 + i * 15, 90 + (i % 2) * 5), (tx + 560 + r.uniform(0, 120), y + 14 + i * 15, 90 + (i % 2) * 5), 18, 4, "FloorWood", False)
    ex = tx + 640; m.box(ex, y - 30, 0, ex + 130, y + 108, 58, "Machine"); m.box(ex + 6, y - 24, 96, ex + 124, y + 102, 150, "Machine")
    for e in (-22, 100): m.box(ex + 56, y + e - 5, 58, ex + 74, y + e + 5, 96, "Machine", False)
    rod(m, (ex + 30, y + 40, 150), (ex + 30, y + 40, 420), 15, "Metal", 14); rod(m, (ex + 65, y - 52, 40), (ex + 65, y - 30, 40), 16, "Machine", 14)
    return m


def board_stack(m, x, y, z=0, n=7, seed=1, L=380):
    r = random.Random(seed)
    for l in range(n):
        for i in range(5): m.box(x + r.uniform(-6, 6), y + i * 24, z + 10 + l * 8, x + L + r.uniform(-10, 10), y + i * 24 + 22, z + 14.5 + l * 8, "FloorWood", False)
        for u in (30, L / 2, L - 40): m.box(x + u, y, z + 6 + l * 8 + (0 if l else -6), x + u + 6, y + 118, z + 10 + l * 8, "Wood", False)
    m.box(x, y, z, x + L, y + 118, z + 10 + n * 8, "Wood", True, False)


def log_pile(m, x, y, L=520, seed=2):
    r = random.Random(seed)
    for row, k in enumerate((5, 4, 3)):
        for i in range(k):
            R = r.uniform(24, 29); yy = y + row * 29 + i * 58; rod(m, (x + r.uniform(-20, 20), yy, 28 + row * 49), (x + L + r.uniform(-30, 30), yy, 28 + row * 49), R, "LogBark", 14, R * .93)
    m.box(x, y - 26, 0, x + L, y + 5 * 58 - 32, 60, "LogBark", True, False); m.box(x, y + 6, 60, x + L, y + 5 * 58 - 62, 128, "LogBark", True, False)


def crane(m, x, y0, y1, z, x0, x1):
    """Overhead crane: runway along x at y0 and y1, bridge of two girders at x with trolley, rope and hook."""
    for y in (y0, y1): m.box(x0, y - 10, z, x1, y + 10, z + 40, "Rust", False); m.box(x0, y - 3, z + 40, x1, y + 3, z + 46, "Metal", False); m.box(x - 110, y - 14, z + 46, x + 110, y + 14, z + 70, "Machine", False)
    for e in (-52, 52): m.box(x + e - 9, y0 - 20, z + 60, x + e + 9, y1 + 20, z + 108, "Machine")
    y = y0 + (y1 - y0) * .62; m.box(x - 64, y - 45, z + 108, x + 64, y + 45, z + 124, "Rust", False); rod(m, (x - 34, y, z + 146), (x + 34, y, z + 146), 20, "Metal", 16); m.box(x + 36, y - 20, z + 124, x + 62, y + 20, z + 164, "Machine", False)
    for e in (-9, 9): rod(m, (x + e, y, z + 130), (x + e, y, 392), 1, "Dark", 5)
    m.box(x - 18, y - 9, 356, x + 18, y + 9, 394, "Machine", False); m.tube([(x, y, 356), (x, y, 340), (x + 11, y, 328), (x + 7, y, 312), (x - 7, y, 311), (x - 13, y, 322)], 3.4, "Metal", 8)
