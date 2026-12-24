"""LAST EXIT - what the game itself moves or switches: the generator's switch cabinet with its lever, the rescue helicopter with its rotors."""
import math

from interior import bevel, loft
from kit import Mesh

PI = math.pi


def rod(m, a, b, r, slot, n=10): m.tube([a, tuple((p + q) / 2 for p, q in zip(a, b)), b], r, slot, n)


def cabinet():
    """Steel switch cabinet, back at x = 0 facing +x (the way a generator button looks), centre at z = 0."""
    m = Mesh(); W, H, D = 27, 40, 15
    bevel(m, 0, -W, -H, D, W, H, "Machine", 1.4, True, True); bevel(m, D, -W + 2.5, -H + 2.5, D + 1.8, W - 2.5, H - 2.5, "Machine", .8, False, True)      # box, door
    for z in (-26, 26): m.cyl(D + 1, -W + 1, z - 5, z + 5, 1.3, "Steel", 8)                                                              # hinges
    bevel(m, D + 1.8, W - 9, -4, D + 3.4, W - 5, 8, "Steel", .5, False, True)                                                            # latch
    for y in (-14, 0): # meters
        n = 20; ring = lambda x, r: [(x, y + r * math.cos(-t), 24 + r * math.sin(-t)) for t in (i * 2 * PI / n for i in range(n))]
        a, b, c = ring(D + 1.8, 6.2), ring(D + 3.6, 6.2), ring(D + 3.6, 5.2)
        for i in range(n): j = (i + 1) % n; m.poly([a[j], a[i], b[i], b[j]], "Dark"); m.poly([b[j], b[i], c[i], c[j]], "Dark")
        m.poly([(D + 2.4, p[1], p[2]) for p in c][::-1], "Dial"); m.beam((D + 2.7, y, 22), (D + 2.7, y - 2.6, 27), .5, .3, "Dark", False)
    for i in range(3): bevel(m, D + 1.8, -19 + i * 9, 4, D + 3.4, -13 + i * 9, 13, "Dark", .5, False, True); bevel(m, D + 3.2, -17.4 + i * 9, 8, D + 5, -14.6 + i * 9, 12, "WhitePlastic", .4, False, True)       # breakers
    bevel(m, D + 1.8, -20, -33, D + 2.3, 16, -25, "Paper", .1, False, True); bevel(m, D + 1.8, -9, -20, D + 3.2, 9, -2, "Rust", .6, False, True); bevel(m, D + 3.0, -2.2, -19, D + 3.6, 2.2, -3, "Dark", .2, False, True)     # label, slot of the lever
    for y, b in ((-13, 4), (0, 0), (13, 5)): rod(m, (6, y, -H), (6, y, -H - 11 - b), 1.7, "Dark"); rod(m, (6.6, y, -H - 9.5 - b), (-16, y * .6, -H - 21 - b), 1.7, "Dark"); m.cyl(6, y, -H - 4, -H, 2.9, "Galva", 10)      # leads, back into the machine
    return m


def lever():
    """Hand lever: pivot in the slot, red ball grip."""
    m = Mesh(); rod(m, (0, 0, 0), (13, 0, 5), 1.1, "Steel"); n = 12; c = (15, 0, 6)
    P = lambda a, b: (c[0] + 3.4 * math.sin(a) * math.cos(b), c[1] + 3.4 * math.sin(a) * math.sin(b), c[2] + 3.4 * math.cos(a))
    for i in range(6):
        for j in range(n): m.poly([P((i + 1) * PI / 6, j * 2 * PI / n), P((i + 1) * PI / 6, (j + 1) * 2 * PI / n), P(i * PI / 6, (j + 1) * 2 * PI / n), P(i * PI / 6, j * 2 * PI / n)], "HeliRed")
    m.box(-2, -4, -4, 12, 4, 10, "Steel", True, False); return m


# station x, half width, z bottom, z top, squareness
HULL = [(560, 4, 96, 104, 2), (548, 38, 72, 132, 2.3), (505, 74, 50, 168, 2.6), (440, 98, 40, 214, 3), (360, 110, 36, 252, 3.4), (250, 114, 36, 268, 3.8), (60, 114, 36, 270, 3.8), (-60, 110, 40, 268, 3.4), (-150, 88, 62, 262, 3), (-230, 58, 104, 250, 2.6), (-320, 38, 142, 236, 2.4), (-520, 27, 170, 228, 2.2), (-700, 19, 192, 222, 2.2), (-760, 12, 198, 218, 2)]


def helicopter():
    """Twin-engine rescue helicopter of its own design, nose to +x, skids on z = 0."""
    m = Mesh(); n = 40
    def ring(x, w, lo, hi, e):
        c, h = (lo + hi) / 2, (hi - lo) / 2; g = lambda v: math.copysign(abs(v) ** (2 / e), v); return [(x, w * g(math.cos(t)), c + h * g(math.sin(t))) for t in (i * 2 * PI / n for i in range(n))]
    st = []                                                    # smooth the sections once
    for a, b in zip(HULL, HULL[1:]):
        for k in range(3): u = k / 3; st.append(tuple(p + (q - p) * u for p, q in zip(a, b)))
    st.append(HULL[-1])
    for _ in range(2): st = [st[0]] + [(q[0],) + tuple((p[i] + 2 * q[i] + r[i]) / 4 for i in range(1, 5)) for p, q, r in zip(st, st[1:], st[2:])] + [st[-1]]
    R = [ring(*s) for s in st]
    for a, b in zip(R, R[1:]):
        for i in range(n):
            j = (i + 1) % n; q = [a[i], a[j], b[j], b[i]]; x, y, z = [sum(v[k] for v in q) / 4 for k in range(3)]; k = min(i, n // 2 - 1 - i) if i < n // 2 else -1 - min(i - n // 2, n - 1 - i)      # rows of plates: 0 up from the belt, -1 down
            s = "HeliWhite" if k >= 1 or k == -3 else "HeliRed"
            if 366 < x < 535 and 1 <= k <= 7 and not (440 < x < 452): s = "Glass"                  # cockpit
            if 60 < x < 330 and 1 <= k <= 4 and not 188 < x < 204: s = "Glass"        # cabin windows
            m.poly(q[::-1], s)
    m.poly(R[-1], "HeliRed"); m.poly(R[0][::-1], "HeliWhite")
    for e in (-1, 1):                                          # sliding door rails, door seam, handle, step
        y = e * 115; bevel(m, -40, y - 2, 236, 330, y + 2, 240, "Steel", .6, False, True); bevel(m, 52, y - 1, 52, 54, y + 1, 234, "Dark", .2, False, True); bevel(m, 338, y - 1, 52, 340, y + 1, 234, "Dark", .2, False, True); bevel(m, 306, y - 2, 128, 326, y + 3 * e, 133, "Steel", .6, False, True)
        # engine cowls with intake and exhaust
        cx = [(210, 8), (190, 30), (120, 36), (-20, 36), (-100, 28), (-130, 18)]; rg = [[(x, e * 46 + r0 * math.cos(t), 292 + r0 * .9 * math.sin(t)) for t in (i * 2 * PI / 20 for i in range(20))] for x, r0 in cx]
        for a, b in zip(rg, rg[1:]):
            for i in range(20): j = (i + 1) % 20; m.poly([a[j], a[i], b[i], b[j]], "HeliWhite")
        m.poly(rg[-1][::-1], "Dark"); m.poly(rg[0], "Dark"); rod(m, (-120, e * 46, 292), (-165, e * 66, 306), 13, "Rust", 14)
        # skids
        m.tube([(330, e * 122, 26), (300, e * 124, 7), (260, e * 124, 5), (-120, e * 124, 5), (-150, e * 124, 6)], 5, "Machine", 10); m.cyl(-151, e * 124, 1, 11, 5, "Machine", 10); m.cyl(331, e * 122, 21, 32, 5, "Machine", 10)
        for x in (210, -50): m.tube([(x, e * 40, 52), (x, e * 92, 40), (x, e * 124, 8)], 4.4, "Machine", 10)
        # tailplane
        q = [(-560, 0, 200), (-632, 0, 200), (-640, e * 128, 204), (-590, e * 128, 204)]; q = q if e > 0 else q[::-1]; up = [(x, y, z + 5) for x, y, z in q]; m.poly(up[::-1], "HeliRed"); m.poly(q, "HeliRed")
        for i in range(4): j = (i + 1) % 4; m.poly([q[j], q[i], up[i], up[j]], "HeliRed"); m.poly([q[i], q[j], up[j], up[i]], "HeliRed")
        bevel(m, -644, e * 128 - 2, 168, -586, e * 128 + 2, 252, "HeliWhite", .8, False, True)
    bevel(m, -110, -44, 262, 170, 44, 306, "HeliWhite", 12, False, True); bevel(m, 0, -20, 304, 70, 20, 326, "HeliWhite", 8, False, True); rod(m, (30, 0, 320), (30, 0, 372), 6, "Steel", 14)
    f = [(-690, 214), (-770, 214), (-850, 350), (-802, 350)]                                                     # fin
    for e in (-1, 1): q = [(x, e * 4, z) for x, z in f]; m.poly(q if e > 0 else q[::-1], "HeliRed")
    for i in range(4): j = (i + 1) % 4; (x0, z0), (x1, z1) = f[i], f[j]; q = [(x0, -4, z0), (x1, -4, z1), (x1, 4, z1), (x0, 4, z0)]; m.poly(q, "HeliRed"); m.poly(q[::-1], "HeliRed")
    m.cyl(470, 0, 30, 42, 14, "Dark", 16); m.cyl(470, 0, 28, 30.5, 11, "Lamp", 16); m.cyl(-100, 0, 38, 44, 5, "HeliRed", 10)                    # search light, beacon
    m.tube([(380, 96, 60), (470, 74, 62), (500, 60, 66)], 1.4, "Steel", 6); bevel(m, 150, 112, 252, 240, 152, 262, "Machine", 1, False, True); rod(m, (228, 146, 250), (228, 146, 214), 4, "Steel", 10)               # winch
    m.box(-150, -110, 40, 440, 110, 262, "Machine", True, False); return m


def rotor(main=True):
    """Hub and blades about z (main) or about y (tail), centre at the origin."""
    m = Mesh(); n, L, c = (4, 610, 24) if main else (4, 74, 10); m.cyl(0, 0, -9 if main else -5, 9 if main else 5, 20 if main else 9, "Steel", 18); m.cyl(0, 0, 9 if main else 5, 20 if main else 8, 11 if main else 5, "Dark", 14, False, 6 if main else 3)
    for k in range(n):
        a = k * 2 * PI / n; C, S = math.cos(a), math.sin(a); K = 10 if main else 2; G = lambda x, y, z: (x * C - y * S, x * S + y * C, z); prof = [(.0, 0), (.12, .5), (.35, .62), (1, 0), (.35, -.4), (.12, -.38)]; th = 5.4 if main else 2; rings = []
        for i in range(K + 1):
            t = i / K; x = (58 if main else 12) + (L - (58 if main else 12)) * t; w = math.radians(9 - 7 * t); dz = (-26 * t * t if main else 0); rings.append([G(x, c * (.32 - u) * math.cos(w) + h * th * math.sin(w), h * th + c * (.32 - u) * math.sin(w) + dz) for u, h in prof])
        for A, B in zip(rings, rings[1:]):
            for i in range(6): j = (i + 1) % 6; m.poly([A[i], A[j], B[j], B[i]], "HeliRed" if main and A is rings[-2] else "Machine")
        m.poly(rings[-1][::-1], "HeliRed" if main else "Machine"); bevel_arm = [G(14, -5, -3), G(60 if main else 14, -5, -3), G(60 if main else 14, 5, -3), G(14, 5, -3)]
        if main: up = [(x, y, 4) for x, y, _ in bevel_arm]; m.poly(up, "Steel"); m.poly(bevel_arm[::-1], "Steel"); [m.poly([bevel_arm[i], bevel_arm[(i + 1) % 4], up[(i + 1) % 4], up[i]], "Steel") for i in range(4)]
    if not main: m.polys = [([(x, -z, y) for x, y, z in vs], s, uv) for vs, s, uv in m.polys]
    return m
