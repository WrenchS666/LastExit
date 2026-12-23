"""
LAST EXIT - forest city landmarks (exit building, four generator sites), passages and street props. See kit.py for the frame.

Every function returns a Mesh; those with gameplay parts also return a dict of anchors in the building's frame:
ladders (x, y, z, yaw, height; yaw = climbing direction), generator (x, y, z, yaw), openings for gates.
"""
import math
import random

from kit import (FLOOR_H, STYLES, T, Mesh, Side, ac_unit, awning, cables, columns, cornice, flat_roof, roller, sign, slab_holes, stairs, upper_floor, wall_run, window)


def stair_block(m, x0, y0, z, flip=False, slot="Concrete"):
    """One floor (340) of two flights in a 240 x 400 footprint; starts at the low-y end."""
    ax, bx = (x0 + 120, x0) if flip else (x0, x0 + 120)
    for i in range(10):
        t = z + (i + 1) * 17
        m.box(ax, y0 + i * 28, max(z, t - 40), ax + 120, y0 + (i + 1) * 28, t, slot)
        t = z + 170 + (i + 1) * 17
        m.box(bx, y0 + 280 - (i + 1) * 28, t - 40, bx + 120, y0 + 280 - i * 28, t, slot)
    m.box(x0, y0 + 280, z + 145, x0 + 240, y0 + 400, z + 170, slot)
    m.box(x0 + 117, y0 + 10, z + 0, x0 + 123, y0 + 280, z + 250, "InteriorWall", True)


def rubble(m, x0, y0, x1, y1, z, h, rnd, n=26, slot="Concrete"):
    """Broken slabs; one collision wedge so nobody gets stuck in it."""
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    top = (cx, cy, z + h)
    c = [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]
    for i in range(4):
        m.poly([c[i], c[(i + 1) % 4], top], "Dark", None, True)
    for _ in range(n):
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        k = 1 - max(abs(x - cx) / (x1 - x0), abs(y - cy) / (y1 - y0)) * 2
        l, a = rnd.uniform(40, 110), rnd.uniform(0, 6.28)
        d = (math.cos(a) * l / 2, math.sin(a) * l / 2, rnd.uniform(-0.35, 0.35) * l)
        p = (x, y, z + h * k + rnd.uniform(4, 16))
        m.beam(tuple(p[i] - d[i] for i in range(3)), tuple(p[i] + d[i] for i in range(3)), rnd.uniform(24, 70), rnd.uniform(9, 24), rnd.choice((slot, slot, "Brick")), False)
        if rnd.random() < 0.3:
            m.tube([p, (p[0] + rnd.uniform(-40, 40), p[1] + rnd.uniform(-40, 40), p[2] + rnd.uniform(20, 80))], 1.1, "Rust", 4)


def exit_building():
    """
    Abandoned hospital, 24 x 24 m, 9 floors, helipad on the roof. No stair goes all the way up:
      F0-F2 stairs (SE) | out of the west wall onto the scaffold, two ladders to F4 | jump into the lift shaft, ladder F4-F6
      F6 beams over the collapsed floor (falling = F5, stairs back up in the SW) | stairs (NE) F6-F7
      F7 crates through a hole in the ceiling to F8 | south platform, ladder to the roof.
    """
    rnd = random.Random(77)
    m = Mesh()
    W, F, H = 2400.0, 9, FLOOR_H
    st = dict(STYLES["modern"], slot="Panel")
    anchors = {"ladders": [], "gates": []}
    sh = (1080, 1080, 1320, 1320)                      # lift shaft
    sA, sB, sC = (2110, 220), (2110, 1760), (50, 260)   # stair blocks (x0, y0)
    openings = {("f", 0): [(1200, 300, 0, 280)], ("b", 0): [(1200, 300, 0, 280)], ("l", 2): [(1200, 120, 2 * H, 2 * H + 230)], ("l", 3): [(1200, 120, 3 * H, 3 * H + 230)],
                ("l", 4): [(750, 120, 4 * H, 4 * H + 230)], ("f", 8): [(700, 120, 8 * H, 8 * H + 230)]}
    for s in "fblr":
        S = Side(m, s, W, W)
        for f in range(F):
            z = f * H
            sp = openings.get((s, f), [])
            ops = list(sp)
            for c in [150 + i * 300 for i in range(8)]:
                if all(abs(c - o[0]) > o[1] / 2 + 100 for o in sp):
                    ops.append((c, 190, z + 95, z + 265))
                    r = rnd.random()
                    k = "open" if (f in (1, 4, 7, 8) and r < 0.3) else "board" if r > 0.8 else "glass"
                    window(S, c, z + 95, 190, 170, k, st, rnd)
                    if k != "open":
                        S.box(c - 95, -17, z + 95, c + 95, -9, z + 265, "Dark", True, False)
            wall_run(S, z, z + H, ops, "Wall", True, True)
            if f:
                S.box(0, 0, z - 22, W, 9, z + 4, "Concrete", False)
        for c in [i * 600 for i in range(5)]:
            S.box(max(0, c - 22), 0, 0, min(W, c + 22), 16, F * H + 40, "Concrete", False)
        S.pipe(320, 0, F * H, 9, "Rust", 26)
    holes = {1: [(sA[0], sA[1], sA[0] + 240, sA[1] + 400)], 2: [(sA[0], sA[1], sA[0] + 240, sA[1] + 400)], 3: [], 4: [], 5: [],
             6: [(1420, 960, 2060, 2330), (sC[0], sC[1], sC[0] + 240, sC[1] + 400)], 7: [(sB[0], sB[1], sB[0] + 240, sB[1] + 400)], 8: [(300, 1392, 560, 1760)]}
    m.box(T, T, -10, W - T, W - T, 1, "FloorTile")
    for f in range(1, F):
        slab_holes(m, T, T, W - T, W - T, f * H - 25, f * H, holes[f] + [sh], "FloorTile" if f % 2 else "Concrete")
    stair_block(m, *sA, 0)
    stair_block(m, *sA, H)
    stair_block(m, *sC, 5 * H)
    stair_block(m, *sB, 6 * H)
    rubble(m, sA[0] - 90, sA[1] + 440, W - T, sA[1] + 640, 2 * H, 210, rnd, 34)   # the ceiling came down behind the stairs
    rubble(m, sB[0] - 80, sB[1] - 260, W - T, sB[1] - 30, 7 * H, 260, rnd, 30)
    # shaft walls: open at F0 S, F4 S (jump in), F6 N (out)
    for f in range(F):
        z0, z1 = f * H, (f + 1) * H - (25 if f < F - 1 else 0)
        for (x0, y0, x1, y1, side) in ((1068, 1068, 1332, 1080, "S"), (1068, 1320, 1332, 1332, "N"), (1068, 1080, 1080, 1320, "W"), (1320, 1080, 1332, 1320, "E")):
            if (f, side) in ((0, "S"), (4, "S"), (6, "N")):
                m.box(1068, y0, z0, 1130, y1, z1, "InteriorWall")
                m.box(1270, y0, z0, 1332, y1, z1, "InteriorWall")
                m.box(1130, y0, z0 + 230, 1270, y1, z1, "InteriorWall")
            else:
                m.box(x0, y0, z0, x1, y1, z1, "InteriorWall")
    anchors["ladders"].append((1200, 1318, 4 * H, 90, 2 * H))
    # columns and partitions
    for f in range(F):
        z0, z1 = f * H, (f + 1) * H - 25
        for x in (640, 1760):
            for y in (640, 1760):
                m.box(x - 22, y - 22, z0, x + 22, y + 22, z1, "Concrete")

        def part(x0, y0, x1, y1, doors, sill=0):
            hz = abs(y1 - y0) < 20
            a, b = (x0, x1) if hz else (y0, y1)
            cur = a
            put = lambda p, q, h0, h1: m.box(p, y0, h0, q, y1, h1, "InteriorWall") if hz else m.box(x0, p, h0, x1, q, h1, "InteriorWall")
            for c in sorted(doors):
                put(cur, c - 65, z0, z1)
                put(c - 65, c + 65, z0 + 230 + (60 if sill else 0), z1)
                if sill:
                    put(c - 65, c + 65, z0, z0 + sill)
                cur = c + 65
            put(cur, b, z0, z1)
        if f in (0, 1, 2, 3, 5):
            part(T, 895, 1068, 907, [rnd.choice((300, 850))])
            part(1332, 895, W - T, 907, [rnd.choice((1500, 1950))])
            part(895, 1332, 907, W - T, [1500, 2150])
            part(1500, 1332, 1512, W - T, [rnd.choice((1600, 2100))])
        if f == 4:
            part(T, 1332, 1068, 1344, [330])
            part(700, T, 712, 1332, [250])
            part(712, 700, 1700, 712, [1580])
            part(1700, T, 1712, 1500, [1250])
            part(1332, 1488, W - T, 1500, [2200])
        if f == 6:
            part(T, 1332, 1068, 1344, [200, 700])
            part(900, 1344, 912, W - T, [1900])
            part(1332, 940, 1344, 1068, [])
        if f == 7:
            part(1500, 1100, 1512, W - T, [2050], 90)
            part(1000, 1344, 1012, W - T, [1700], 90)
            part(T, 1332, 1012, 1344, [560])
            part(560, 1344, 572, 1500, [])
        if f == 8:
            part(T, 1332, 1068, 1344, [900])
            part(1068, 1332, 1080, W - T, [])
            part(1068, T, 1080, 1068, [260])
        for _ in range(3):                                # beds, cabinets
            x, y = rnd.uniform(200, W - 300), rnd.uniform(200, W - 300)
            if f in (1, 2, 3) and not (1000 < x < 1400 and 1000 < y < 1400) and x < 1950:
                m.box(x - 95, y - 42, z0 + 42, x + 95, y + 42, z0 + 56, "Paint")
                m.box(x - 98, y - 42, z0, x - 94, y + 42, z0 + 95, "Rust", False)
                m.box(x + 94, y - 42, z0, x + 98, y + 42, z0 + 75, "Rust", False)
    # F6: three beams over the hole
    for (y, w) in ((1240, 26), (1640, 22), (2050, 30)):
        m.box(1400, y - w / 2, 6 * H - 28, 2080, y + w / 2, 6 * H, "Rust")
    rubble(m, 1500, 1050, 2000, 2250, 5 * H, 70, rnd, 34)
    # F7 crates up through the hole
    m.box(330, 1420, 7 * H, 500, 1500, 7 * H + 120, "Wood")
    m.box(300, 1500, 7 * H, 430, 1640, 7 * H + 235, "Wood")
    # scaffold on the west side, F2 - F4
    for y in (840, 1070, 1300, 1530, 1760):
        for x in (-20, -190):
            m.cyl(x, y, 0, 4 * H + 210, 3, "Metal", 6)
    for lv in (2, 3, 4):
        z = lv * H
        slab_holes(m, -200, 830, 0, 1770, z - 8, z, {2: [], 3: [(-170, 1042, -40, 1160)], 4: [(-170, 1440, -40, 1558)]}[lv], "Wood")
        for dz in (50, 100):
            m.tube([(-195, 830, z + dz), (-195, 1770, z + dz)], 2.4, "Metal", 5)
        m.box(-198, 830, z, -192, 1770, z + 100, "Metal", True, False)
        for y in (830, 1764):
            m.box(-198, y, z, 0, y + 6, z + 100, "Metal", True, False)
            m.tube([(-195, y + 3, z + 100), (-5, y + 3, z + 100)], 2.4, "Metal", 5)
    for i, y in enumerate((950, 1200, 1450)):
        m.tube([(-190, y, i * 200), (-190, y + 250, 340 + i * 200)], 2.2, "Metal", 5)
    anchors["ladders"] += [(-105, 1040, 2 * H, -90, H), (-105, 1560, 3 * H, 90, H)]
    # F8 south platform and roof ladder
    m.box(600, -170, 8 * H - 12, 1000, 0, 8 * H, "Rust")
    for (x0, y0, x1, y1) in ((600, -170, 1000, -165), (600, -170, 605, 0), (995, -170, 1000, 0)):
        m.box(x0, y0, 8 * H, x1, y1, 8 * H + 100, "Metal", True, False)
        m.box(x0, y0, 8 * H + 95, x1, y1, 8 * H + 100, "Metal", False)
        m.box(x0, y0, 8 * H + 45, x1, y1, 8 * H + 49, "Metal", False)
    anchors["ladders"].append((900, -3, 8 * H, 90, H + 90))
    # roof with helipad
    z = F * H
    flat_roof(m, W, W, z, rnd, 90, slot="Wall", dress=False)
    m.cyl(1200, 1200, z, z + 14, 800, "Asphalt", 40, True)
    ring = lambda r0, r1, a0, a1: m.poly([(1200 + r * math.cos(a), 1200 + r * math.sin(a), z + 14.6) for r, a in ((r0, a0), (r1, a0), (r1, a1), (r0, a1))], "Paint")
    for i in range(40):
        ring(690, 730, i * math.pi / 20, (i + 1) * math.pi / 20)
        if i % 4 == 0:
            a = i * math.pi / 20
            m.cyl(1200 + 770 * math.cos(a), 1200 + 770 * math.sin(a), z + 14, z + 24, 9, "Lamp", 8)
    for (x0, y0, x1, y1) in ((960, 900, 1040, 1500), (1360, 900, 1440, 1500), (1040, 1160, 1360, 1240)):
        m.poly([(x0, y0, z + 15), (x1, y0, z + 15), (x1, y1, z + 15), (x0, y1, z + 15)], "Paint")
    m.box(1900, 1900, z, 2250, 2250, z + 260, "Wall")
    m.box(1880, 1880, z + 260, 2270, 2270, z + 274, "Concrete")
    m.cyl(2080, 2080, z + 274, z + 900, 5, "Metal", 6)
    for s, u in (("f", 1500), ("b", 300)):
        S = Side(m, s, W, W)
        S.box(u, 0, 6 * H + 110, u + 620, 20, 6 * H + 210, "Dark", False)
        S.quad([(u + 6, 21, 6 * H + 116), (u + 614, 21, 6 * H + 116), (u + 614, 21, 6 * H + 204), (u + 6, 21, 6 * H + 204)], "Sign",
               [(1, 0), (0, 0), (0, 1 / 8), (1, 1 / 8)])
    return m, anchors


def generator(m, x, y, z, yaw=0):
    g = Mesh()
    g.box(-110, -45, 0, 110, 45, 14, "Rust")
    g.box(-105, -40, 14, 60, 40, 118, "Metal")
    for i in range(9):
        g.box(-96 + i * 15, -41.5, 40, -88 + i * 15, -40, 100, "Dark", False)
        g.box(-96 + i * 15, 40, 40, -88 + i * 15, 41.5, 100, "Dark", False)
    g.box(62, -34, 14, 108, 34, 96, "Rust")
    g.box(108, -20, 40, 112, 20, 86, "Paint", False)
    g.cyl(-70, 0, 118, 190, 7, "Rust", 8)
    g.tube([(60, -30, 60), (90, -60, 20), (160, -90, 3), (260, -70, 3)], 3, "Dark")
    m.merge(g, x, y, z, yaw)


def clock_tower():
    """N: 20 m stone clock tower; ladders between timber decks; the generator sits under the bells."""
    rnd = random.Random(5)
    m = Mesh()
    W, top = 700.0, 1720.0
    a = {"ladders": [], "generator": (350, 480, top, 0)}
    for s in "fblr":
        S = Side(m, s, W, W)
        ops = [(350, 120, 0, 240)] if s in "fb" else []
        wall_run(S, 0, 430, ops, "Stone", True, True)
        S.box(-20, 0, 0, W + 20, 20, 70, "Stone", False) if not ops else (S.box(-20, 0, 0, 285, 20, 70, "Stone", False), S.box(415, 0, 0, W + 20, 20, 70, "Stone", False))
        for i in range(1, 4):
            wall_run(S, i * 430, (i + 1) * 430, [(350, 80, i * 430 + 150, i * 430 + 330)], "Stone", True, True)
            S.box(-6, 0, i * 430 - 22, W + 6, 14, i * 430, "Trim", False)
            S.box(310, -20, i * 430 + 150, 390, -18, i * 430 + 330, "Dark", False) if i == 2 else None
        # clock face under the belfry
        c, r, n = 1590, 100, 28
        S.quad([(350 + r * math.cos(k * 2 * math.pi / n), 6, c - 60 + r * math.sin(k * 2 * math.pi / n)) for k in range(n)], "Glass")
        for k in range(12):
            t = k * math.pi / 6
            S.quad([(350 + q * math.cos(t) + e * math.sin(t), 7, c - 60 + q * math.sin(t) - e * math.cos(t)) for q, e in ((76, -3), (94, -3), (94, 3), (76, 3))], "Dark")
        for t, l in ((1.1, 78), (2.7, 54)):
            S.quad([(350 + q * math.cos(t) + e * math.sin(t), 8, c - 60 + q * math.sin(t) - e * math.cos(t)) for q, e in ((-12, -4), (l, -2), (l, 2), (-12, 4))], "Dark")
        S.box(-30, 0, top - 24, W + 30, 34, top, "Trim", True)
        # belfry: corner piers, parapet, arches
        for u in (0, W - 110):
            S.box(u, -110, top, u + 110, 0, top + 330, "Stone")
        S.box(110, -22, top, W - 110, 0, top + 90, "Stone")
        S.box(-14, 0, top + 330, W + 14, 24, top + 356, "Trim", False)
    m.box(0, 0, top + 330, W, W, top + 356, "Stone")
    apex = (W / 2, W / 2, top + 760)
    c = [(-30, -30, top + 356), (W + 30, -30, top + 356), (W + 30, W + 30, top + 356), (-30, W + 30, top + 356)]
    for i in range(4):
        m.poly([c[i], c[(i + 1) % 4], apex], "Metal", None, True)
    m.cyl(W / 2, W / 2, top + 750, top + 860, 4, "Rust", 6)
    m.box(T, T, -8, W - T, W - T, 1, "Cobble")
    levels = [430, 860, 1290, top]
    for i, z in enumerate(levels):
        # hatch for the ladder that arrives here
        x = 60 if i % 2 == 0 else W - 60 - 130
        slab_holes(m, T, T, W - T, W - T, z - 22, z, [(x, 90, x + 130, 230)], "Wood")
        z0 = levels[i - 1] if i else 0
        a["ladders"].append((x + 65, 228, z0, 90, z - z0))
        for k in range(3):
            m.box(150 + k * 190, T, z - 44, 176 + k * 190, W - T, z - 22, "Wood", False)
    m.cyl(W / 2, W / 2 - 60, top + 215, top + 300, 60, "Rust", 16, r2=30)
    generator(m, *a["generator"])
    return m, a


def factory():
    """E: brick machine hall 30 x 20 m with a sawtooth roof, a gallery along the back and a chimney."""
    rnd = random.Random(9)
    m = Mesh()
    W, D, H = 3000.0, 2000.0, 860.0
    a = {"ladders": [], "generator": (2500, 1790, 420, 180)}
    for s in "fblr":
        S = Side(m, s, W, D)
        cols = [200 + i * (S.len - 400) / (6 if s in "fb" else 4) for i in range(7 if s in "fb" else 5)]
        doors = [cols[i] for i in {"f": (1, 5), "b": (3,), "l": (2,), "r": (2,)}[s]]
        ops = []
        for c in cols:
            if c in doors:
                ops.append((c, 260, 0, 320))
                S.box(c - 142, 0, 320, c + 142, 10, 345, "Concrete", False)
            else:
                k = rnd.random() < 0.35
                ops.append((c, 200, 150, 560))
                S.box(c - 100, -16, 150, c + 100, -14, 560, "Glass", False)
                for i in range(1, 5):
                    S.box(c - 100 + i * 40 - 2, -18, 150, c - 100 + i * 40 + 2, -11, 560, "Rust", False)
                for i in range(1, 7):
                    S.box(c - 100, -18, 150 + i * 58, c + 100, -11, 154 + i * 58, "Rust", False)
                S.box(c - 100, -18, 150, c + 100, -10, 560, "Glass", True, False)
            S.box(c - 160, 0, 0, c - 128, 14, H, "Brick", False)
        wall_run(S, 0, H, ops, "Brick", True, False)
        S.box(0, 0, H - 30, S.len, 12, H, "Concrete", False)
        S.pipe(60, 0, H, 8, "Rust", 14)
    n = 5
    for i in range(n):                                     # sawtooth
        x0, x1 = W * i / n, W * (i + 1) / n
        m.poly([(x0, 0, H + 220), (x1, 0, H), (x1, D, H), (x0, D, H + 220)], "Metal", None, True)
        m.poly([(x0, 0, H + 208), (x0, D, H + 208), (x1, D, H - 12), (x1, 0, H - 12)], "Rust")
        m.poly([(x0, D, H), (x0, 0, H), (x0, 0, H + 220), (x0, D, H + 220)], "Glass", None, True)
        for y in (0, D):
            t = [(x0, y, H), (x1, y, H), (x0, y, H + 220)]
            m.poly(t if y == 0 else t[::-1], "Brick", None, True)
        for y in (500, 1000, 1500):
            m.beam((x0, y, H + 204), (x1, y, H - 16), 12, 24, "Rust", False)
    m.box(T, T, -8, W - T, D - T, 1, "Concrete")
    for x in (750, 1500, 2250):
        for y in (660, 1340):
            m.box(x - 14, y - 14, 0, x + 14, y + 14, H + 10, "Rust")
    # gallery at 420 along the back, stairs on the left end
    m.box(400, 1560, 400, W - T, D - T, 420, "Rust")
    for i in range(12):
        m.box(400 - (12 - i) * 30, 1700, max(0, i * 35 - 5), 400 - (11 - i) * 30, 1850, (i + 1) * 35, "Rust")
    for dz in (50, 100):
        m.tube([(400, 1566, 420 + dz), (W - T, 1566, 420 + dz)], 2.5, "Metal")
    m.box(620, 1560, 420, W - T, 1566, 520, "Metal", True, False)
    for x in range(400, int(W), 200):
        m.box(x, 1560, 420, x + 4, 1566, 520, "Metal", False)
    for (x, y, sx, sy, h) in ((520, 420, 300, 160, 150), (1100, 400, 260, 200, 210), (1700, 460, 340, 150, 120), (2300, 420, 260, 220, 190), (1000, 1000, 420, 150, 110), (1800, 980, 300, 170, 230)):
        m.box(x - sx / 2, y - sy / 2, 0, x + sx / 2, y + sy / 2, h * 0.45, "Rust")
        m.box(x - sx * 0.42, y - sy * 0.42, h * 0.45, x + sx * 0.42, y + sy * 0.42, h, "Metal")
        m.cyl(x + sx * 0.2, y - sy * 0.44, h * 0.3, h * 0.75, 12, "Paint", 10)
        m.tube([(x - sx * 0.3, y, h), (x - sx * 0.3, y, 520), (x - sx * 0.3, 1000, 620)], 9, "Rust", 7)
    m.cyl(W + 260, D - 350, 0, 2600, 150, "Brick", 20, True, 92)
    m.box(W + 60, D - 550, 0, W + 460, D - 150, 160, "Brick")
    for z in (900, 1700, 2560):
        r = 150 - 58 * z / 2600 + 5
        m.cyl(W + 260, D - 350, z, z + 22, r, "Rust", 20, r2=r - 1)
    generator(m, *a["generator"])
    return m, a


def church():
    """S: brick church, 13 x 26 m, half its roof has fallen in; the generator was dragged to the altar. Tower with a ladder."""
    rnd = random.Random(15)
    m = Mesh()
    W, D, H, R = 2600.0, 1300.0, 620.0, 640.0
    a = {"ladders": [], "generator": (2330, 650, 40, 90)}
    for s in "fblr":
        S = Side(m, s, W, D)
        ops = {"f": [(500, 130, 0, 240)] + [(c, 90, 190, 470) for c in (900, 1300, 1700, 2100)], "b": [(2200, 120, 0, 230)] + [(c, 90, 190, 470) for c in (500, 900, 1300, 1700)],
               "l": [(D / 2, 190, 0, 290)], "r": [(D / 2 - 170, 80, 230, 480), (D / 2 + 170, 80, 230, 480)]}[s]
        wall_run(S, 0, H, ops, "Brick", True, True)
        for q in ops:
            for e in (-1, 1):
                S.box(q[0] + e * (q[1] / 2 + 8) - 8, 0, q[2], q[0] + e * (q[1] / 2 + 8) + 8, 9, q[3] + 14, "Trim", False)
            S.box(q[0] - q[1] / 2 - 16, 0, q[3], q[0] + q[1] / 2 + 16, 11, q[3] + 16, "Trim", False)
            if q[2] > 0:
                for z in range(int(q[2]) + 40, int(q[3]), 56):
                    S.box(q[0] - q[1] / 2, -18, z, q[0] + q[1] / 2, -15, z + 4, "Metal", False)
                for u in (-15, 15):
                    S.box(q[0] + u - 1.5, -18, q[2], q[0] + u + 1.5, -15, q[3], "Metal", False)
                if rnd.random() < 0.6:
                    S.box(q[0] - q[1] / 2, -17, q[2], q[0] + q[1] / 2, -16, q[3] - rnd.choice((0, 60, 140)), "Glass", False)
        S.box(0, 0, H - 30, S.len, 18, H, "Trim", False)
        if s in "fb":                                        # buttresses
            for c in (700, 1100, 1500, 1900, 2350):
                S.box(c - 26, 0, 0, c + 26, 46, 430, "Brick")
                S.box(c - 26, 0, 430, c + 26, 22, 520, "Brick")
    # roof: trusses, and slates in fields of 2 x 2; the middle has come down
    n, k = 13, 4
    for i in range(n + 1):
        x = W * i / n
        for e in (0, 1):
            y0, y1 = (0, D / 2) if e == 0 else (D, D / 2)
            m.beam((x, y0, H), (x, y1, H + R), 14, 20, "Wood", False)
            if i == n:
                continue
            for j in range(k):
                hole = 0.95 if 5 <= i <= 8 and j > 0 else 0.30 if 3 <= i <= 10 else 0.06
                if rnd.random() < hole:
                    continue
                p, q = j / k, (j + 1) / k
                P = lambda xx, t: (xx, y0 + (y1 - y0) * t, H + R * t + 6)
                f = [P(x, p), P(W * (i + 1) / n, p), P(W * (i + 1) / n, q), P(x, q)]
                f = f if e == 0 else f[::-1]
                m.poly(f, "RoofTile", None, True)
                m.poly([(v[0], v[1], v[2] - 8) for v in reversed(f)], "Wood")
        if 0 < i < n:
            m.beam((x, 0, H + 8), (x, D, H + 8), 14, 18, "Wood", False)
    for x in (0, W):
        t = [(x, 0, H), (x, D / 2, H + R), (x, D, H)]
        m.poly(t if x else t[::-1], "Brick", None, True)
        m.poly(t[::-1] if x else t, "InteriorWall")
    m.box(T, T, -8, W - T, D - T, 1, "FloorTile")
    m.box(2080, T, 0, W - T, D - T, 40, "Trim")               # chancel, two steps
    m.box(2040, T, 0, 2080, D - T, 20, "Trim")
    for i in range(7):                                        # pews, some thrown over
        for y in (330, 970):
            x = 640 + i * 190
            if rnd.random() < 0.25 or 1150 < x < 1500 and rnd.random() < 0.6:
                continue
            m.box(x - 22, y - 170, 40, x + 22, y + 170, 46, "Wood")
            m.box(x + 20, y - 170, 40, x + 25, y + 170, 92, "Wood")
            for u in (-160, 154):
                m.box(x - 22, y + u, 0, x + 25, y + u + 6, 60, "Wood", False)
    rubble(m, 1080, 300, 1620, 1000, 0, 90, rnd, 34, "Brick")
    for _ in range(9):
        x, y = rnd.uniform(1050, 1650), rnd.uniform(260, 1040)
        a0 = rnd.uniform(0, 6.28)
        m.beam((x, y, 50), (x + 260 * math.cos(a0), y + 260 * math.sin(a0), rnd.uniform(60, 240)), 12, 16, "Wood", False)
    # tower on the front-left corner, open belfry reached by a ladder inside
    X0, Y0, TW, TH = -420.0, D / 2 - 230, 460.0, 1560.0
    g = Mesh()
    for s in "fblr":
        S = Side(g, s, TW, TW)
        ops = [(TW / 2, 190, 0, 290)] if s in "lr" else []
        wall_run(S, 0, 620, ops, "Brick", True, True)
        wall_run(S, 620, TH, [(TW / 2, 60, 800, 960)], "Brick", True, True)
        for z in (620, 1120):
            S.box(-8, 0, z - 20, TW + 8, 14, z, "Trim", False)
        S.box(-16, 0, TH - 20, TW + 16, 22, TH, "Trim", True)
        for u in (0, TW - 70):
            S.box(u, -70, TH, u + 70, 0, TH + 260, "Brick")
        S.box(70, -20, TH, TW - 70, 0, TH + 85, "Brick")
    slab_holes(g, T, T, TW - T, TW - T, TH - 22, TH, [(50, 60, 180, 200)], "Wood")
    g.box(0, 0, TH + 260, TW, TW, TH + 282, "Trim")
    c = [(-20, -20, TH + 282), (TW + 20, -20, TH + 282), (TW + 20, TW + 20, TH + 282), (-20, TW + 20, TH + 282)]
    for i in range(4):
        g.poly([c[i], c[(i + 1) % 4], (TW / 2, TW / 2, TH + 980)], "RoofTile", None, True)
    g.box(TW / 2 - 4, TW / 2 - 4, TH + 960, TW / 2 + 4, TW / 2 + 4, TH + 1130, "Rust", False)
    g.box(TW / 2 - 4, TW / 2 - 36, TH + 1060, TW / 2 + 4, TW / 2 + 36, TH + 1068, "Rust", False)
    m.merge(g, X0, Y0, 0)
    a["ladders"].append((X0 + 115, Y0 + 198, 0, 90, TH))
    generator(m, *a["generator"])
    return m, a


def bazaar():
    """W: covered market street, 36 x 13 m: stalls on both sides, vaulted glass roof with holes, gallery with the generator."""
    rnd = random.Random(31)
    m = Mesh()
    W, D, H = 3600.0, 1300.0, 640.0
    a = {"ladders": [(1830, 282, 0, -90, 345)], "generator": (2150, 160, 345, 0)}
    for s in "fblr":
        S = Side(m, s, W, D)
        ops = [(D / 2, 300, 0, 380)] if s in "lr" else [(1800, 130, 0, 240)] if s == "b" else [(900, 130, 0, 240)]
        wall_run(S, 0, H, ops, "Brick" if s in "fb" else "Stone", True, True)
        if s in "lr":
            for e in (-1, 1):
                S.box(D / 2 + e * 172 - 22, 0, 0, D / 2 + e * 172 + 22, 24, 430, "Trim", False)
            S.box(D / 2 - 220, 0, 400, D / 2 + 220, 30, 440, "Trim", False)
            sign(S, D / 2 - 190, D / 2 + 190, 450, 540, 20, 8, True)
        else:
            for c in columns(S.len, 420):
                S.box(c - 20, 0, 0, c + 20, 14, H, "Brick", False)
        S.box(0, 0, H - 26, S.len, 16, H, "Trim", False)
    m.box(T, T, -8, W - T, D - T, 1, "Pavement")
    for side in (0, 1):                                    # stalls
        y0, y1 = (T, 290) if side == 0 else (D - 290, D - T)
        front = y1 if side == 0 else y0
        x = 120
        while x < W - 330:
            if not (side == 0 and 640 < x < 960) and not (side == 1 and 1500 < x < 1860):
                m.box(x, y0, 0, x + 12, y1, 330, "InteriorWall")
                k = rnd.random()
                if k < 0.55:
                    m.box(x + 12, front - 6, 0, x + 300, front + 6, 290, "Metal")
                    for i in range(28):
                        z = i * 10
                        m.box(x + 14, front - 8.5, z, x + 298, front + 8.5, z + 5, "Metal", False)
                else:
                    yy = front + (-70 if side == 0 else 70)
                    m.box(x + 30, min(yy, front), 0, x + 280, max(yy, front), 88, "Wood")
                    m.box(x + 24, min(yy, front) - 4, 88, x + 286, max(yy, front) + 4, 93, "Wood", False)
                cx = x + 156
                sgn = Side(m, "b" if side == 0 else "f", W, D)
                u = W - cx if side == 0 else cx
                v = -(D - front) if side == 0 else -(front)
                sign(sgn, u - 140, u + 140, 294, 344, v + 14, rnd.randrange(14), rnd.random() < 0.35)
            x += 312
        m.box(T, y0, 330, W - T, y1, 345, "Wood")
    m.box(W - T - 12, T, 0, W - T, 290, 330, "InteriorWall")
    # ladder hatch: the gallery is reached at x 1830 on the front side
    for dz in (45, 95):
        for y in (292, D - 292):
            m.tube([(T, y, 345 + dz), (W - T, y, 345 + dz)], 2.4, "Metal")
    m.box(T, 290, 345, 1700, 294, 445, "Metal", True, False)
    m.box(1960, 290, 345, W - T, 294, 445, "Metal", True, False)
    m.box(T, D - 294, 345, W - T, D - 290, 445, "Metal", True, False)
    # plank bridge between the galleries
    m.box(2900, 280, 338, 2980, D - 280, 346, "Wood")
    # barrel roof: iron ribs, glass, tiles near the walls; some panes are gone
    n = 8
    pt = lambda t: (D / 2 - D / 2 * math.cos(t), H + 230 * math.sin(t))
    bays = 12
    for i in range(bays + 1):
        x = W * i / bays
        for j in range(n):
            p, q = pt(j * math.pi / n), pt((j + 1) * math.pi / n)
            m.beam((x, p[0], p[1]), (x, q[0], q[1]), 12, 16, "Rust", False)
            if i < bays:
                slot = "Metal" if j in (0, 1, n - 2, n - 1) else "Glass"
                if slot == "Glass" and rnd.random() < 0.22:
                    continue
                x1 = W * (i + 1) / bays
                m.poly([(x, q[0], q[1]), (x, p[0], p[1]), (x1, p[0], p[1]), (x1, q[0], q[1])], slot, None, True)
                m.poly([(x, p[0], p[1] - 4), (x, q[0], q[1] - 4), (x1, q[0], q[1] - 4), (x1, p[0], p[1] - 4)], slot)
    for x in (0, W):
        fan = [(x, *pt(j * math.pi / n)) for j in range(n + 1)]
        m.poly(fan if x else fan[::-1], "Brick", None, True)
        m.poly(fan[::-1] if x else fan, "InteriorWall")
    generator(m, *a["generator"])
    return m, a


def passage(w, floors, style, seed):
    """Arched tunnel through a block with rooms above it, 11 m deep."""
    rnd = random.Random(seed)
    m = Mesh()
    d, H = 1100.0, floors * FLOOR_H
    st = STYLES[style]
    for x0, x1 in ((0, 22), (w - 22, w)):
        m.box(x0, 0, 0, x1, d, 300, "Stone")
    m.box(0, 0, 300, w, d, H, "Dark", True, False)
    n = 8
    r = w / 2 - 22
    arc = lambda j: (w / 2 - r * math.cos(j * math.pi / n), 230 + 70 * math.sin(j * math.pi / n))
    for j in range(n):
        p, q = arc(j), arc(j + 1)
        m.poly([(p[0], d, p[1]), (q[0], d, q[1]), (q[0], 0, q[1]), (p[0], 0, p[1])][::-1], "Brick")
    for s in "fb":
        S = Side(m, s, w, d)
        for j in range(n):
            p, q = arc(j), arc(j + 1)
            S.quad([(p[0], 0, p[1]), (q[0], 0, q[1]), (q[0], 0, 340), (p[0], 0, 340)], "Stone")
        for u in (0, w - 22):
            S.box(u, 0, 0, u + 22, 4, 340, "Stone", False)
        for f in range(1, floors):
            z = f * FLOOR_H
            wall_run(S, z, z + FLOOR_H, [(w / 2, 90, z + 95, z + 255)], st["slot"], False)
            window(S, w / 2, z + 95, 90, 160, rnd.choice(("glass", "board", "board")), st, rnd)
        S.box(0, 0, 340 - 14, w, 7, 340, "Trim", False)
        cornice(m, w, d, H, 2, s)
    flat_roof(m, w, d, H, rnd, 60, dress=False, slot=st["slot"] if st["slot"] != "Wood" else "Wall")
    x, y = w / 2, d / 2
    m.box(x - 12, y - 12, 286, x + 12, y + 12, 298, "Lamp", False)
    return m


# ------------------------------------------------------------------------------------------------ props (origin on the ground, centre)

def lamp_post():
    m = Mesh()
    m.cyl(0, 0, 0, 60, 14, "Metal", 10, True, 9)
    m.cyl(0, 0, 60, 430, 6, "Metal", 8, True, 4.5)
    m.tube([(0, 0, 420), (0, -20, 455), (0, -60, 470), (0, -95, 462)], 3, "Metal", 6)
    m.cyl(0, -98, 428, 452, 24, "Metal", 12, False, 8)
    m.cyl(0, -98, 424, 429, 17, "Lamp", 12)
    return m


def lamp_wall():
    """Bracket lantern: origin on the wall, 0 = mounting height, sticks out along -Y."""
    m = Mesh()
    m.box(-7, -4, -25, 7, 0, 30, "Metal", False)
    m.tube([(0, 0, 22), (0, -30, 40), (0, -68, 34), (0, -72, 16)], 2, "Metal", 6)
    m.cyl(0, -72, 8, 18, 17, "Metal", 8, False, 6)
    m.cyl(0, -72, -20, 8, 9, "Lamp", 8, False, 13)
    m.cyl(0, -72, -26, -20, 5, "Metal", 8, False, 9)
    return m


def dumpster():
    m = Mesh()
    b, t = [(-88, -48, 18), (88, -48, 18), (88, 48, 18), (-88, 48, 18)], [(-100, -58, 116), (100, -58, 116), (100, 58, 128), (-100, 58, 128)]
    for i in range(4):
        j = (i + 1) % 4
        m.poly([b[i], b[j], t[j], t[i]], "Metal")
    m.poly([(-100, -58, 116), (100, -58, 116), (100, 58, 132), (-100, 58, 132)], "Dark")
    for x in (-60, -20, 20, 60):
        m.box(x - 3, -62, 30, x + 3, -52, 116, "Metal", False)
    m.box(-104, -62, 108, 104, -56, 118, "Metal", False)
    for x in (-74, 74):
        for y in (-38, 38):
            m.cyl(x, y, 0, 18, 8, "Dark", 8)
    m.box(-100, -58, 0, 100, 58, 126, "Metal", True, False)
    return m


def bags(seed):
    rnd = random.Random(seed)
    m = Mesh()
    for i in range(rnd.randint(4, 7)):
        x, y, r = rnd.uniform(-70, 70), rnd.uniform(-35, 35), rnd.uniform(22, 36)
        n, k = 9, 5
        ph = [rnd.uniform(0.82, 1.12) for _ in range(n * k)]
        P = lambda j, q: (x + r * ph[(j * n + q % n) % (n * k)] * math.sin(math.pi * (j + 0.6) / (k + 0.6)) * math.cos(q * 2 * math.pi / n),
                          y + r * ph[(j * n + q % n) % (n * k)] * math.sin(math.pi * (j + 0.6) / (k + 0.6)) * math.sin(q * 2 * math.pi / n), r * 0.95 - r * 0.95 * math.cos(math.pi * j / k))
        for j in range(k - 1):
            for q in range(n):
                m.poly([P(j, q), P(j, q + 1), P(j + 1, q + 1), P(j + 1, q)], "Dark")
        for q in range(n):
            m.poly([P(k - 1, q), P(k - 1, q + 1), (x, y, r * 2.0)], "Dark")
    return m


def barrier():
    m = Mesh()
    prof = [(-30, 0), (-30, 10), (-17, 32), (-9, 85), (9, 85), (17, 32), (30, 10), (30, 0)]
    for a, b in zip(prof, prof[1:]):
        m.poly([(-100, a[0], a[1]), (100, a[0], a[1]), (100, b[0], b[1]), (-100, b[0], b[1])], "Concrete", None, True)
    for x in (-100, 100):
        f = [(x, p[0], p[1]) for p in prof]
        m.poly(f if x > 0 else f[::-1], "Concrete", None, True)
    return m


def container(tall=1):
    m = Mesh()
    for k in range(tall):
        z = k * 262
        for s in "fblr":
            S = Side(m, s, 606, 244)
            u, i = 4, 0
            while u < S.len - 6:
                v = -4 if i % 2 else 0
                S.box(u, -6, z + 14, min(u + 14, S.len - 4), v, z + 248, "Metal", False)
                u += 14
                i += 1
            for (a, b, c, e) in ((0, S.len, 0, 14), (0, S.len, 248, 260), (0, 8, 0, 260), (S.len - 8, S.len, 0, 260)):
                S.box(a, -8, z + c, b, 2, z + e, "Metal", False)
        m.box(0, 0, z, 606, 244, z + 260, "Metal", True, False)
        m.box(4, 4, z + 250, 602, 240, z + 257, "Metal", False)
    o = Mesh()
    o.merge(m, -303, -122)
    return o


def gate_wall(w, h=320, gate=0):
    """Yard wall along X, centred, optionally with an open gateway."""
    m = Mesh()
    parts = [(-w / 2, w / 2)] if not gate else [(-w / 2, -gate / 2), (gate / 2, w / 2)]
    for a, b in parts:
        m.box(a, -14, 0, b, 14, h, "Brick")
        m.box(a - 2, -19, h, b + 2, 19, h + 9, "Trim")
    if gate:
        for s in (-1, 1):
            m.box(s * gate / 2 - 18, -20, 0, s * gate / 2 + 18, 20, h + 24, "Stone")
        for i in range(int(gate * 0.42 / 13)):       # one iron leaf stands open
            m.box(-gate / 2 + 20, -20 - i * 13, 6, -gate / 2 + 22, -18 - i * 13, 250, "Rust", False)
        for z in (20, 235):
            m.box(-gate / 2 + 19, -20 - gate * 0.42, z, -gate / 2 + 23, -18, z + 5, "Rust", False)
    return m


def compound_wall(w):
    """Precast blast wall segment with razor wire (too high to climb)."""
    m = Mesh()
    n = max(1, round(w / 200))
    for i in range(n):
        a = -w / 2 + i * w / n
        m.box(a + 1, -15, 0, a + w / n - 1, 15, 420, "Concrete", False)
        m.box(a + 1, -40, 0, a + w / n - 1, 40, 38, "Concrete", False)
    m.box(-w / 2, -15, 0, w / 2, 15, 420, "Concrete", True, False)
    m.box(-w / 2, -40, 0, w / 2, 40, 38, "Concrete", True, False)
    for r, dz in ((22, 446), (20, 452)):
        pts = [(-w / 2 + t * w / (n * 24), r * math.cos(t * 1.05 + r), dz + r * math.sin(t * 1.05 + r)) for t in range(n * 24 + 1)]
        m.tube(pts, 0.8, "Metal", 3)
    m.box(-w / 2, -8, 420, w / 2, 8, 520, "Metal", True, False)
    return m


def scaffold(levels, w=600):
    """Facade scaffold; ladders are separate actors at alternating ends. Origin on the wall line, extends along -Y."""
    m = Mesh()
    H = levels * FLOOR_H
    for x in (-w / 2, 0, w / 2):
        for y in (-15, -135):
            m.cyl(x, y, 0, H + 110, 2.6, "Metal", 6)
    for l in range(1, levels + 1):
        z = l * FLOOR_H
        hole = (-w / 2 + 20, -130, -w / 2 + 130, -20) if l % 2 else (w / 2 - 130, -130, w / 2 - 20, -20)
        slab_holes(m, -w / 2, -140, w / 2, -4, z - 6, z, [hole], "Wood")
        for dz in (50, 100):
            m.tube([(-w / 2, -138, z + dz), (w / 2, -138, z + dz)], 2, "Metal", 5)
        m.box(-w / 2, -140, z, w / 2, -136, z + 100, "Metal", True, False)
        for x in (-w / 2, w / 2):
            m.tube([(x, -138, z + 100), (x, -10, z + 100)], 2, "Metal", 5)
            m.box(x - 2, -138, z, x + 2, -10, z + 100, "Metal", True, False)
    for l in range(levels):
        m.tube([(-w / 2, -137, l * FLOOR_H), (0, -137, (l + 1) * FLOOR_H)], 2, "Metal", 5)
        m.tube([(w / 2, -137, l * FLOOR_H), (0, -137, (l + 1) * FLOOR_H)], 2, "Metal", 5)
    ladders = []
    for l in range(levels):
        left = (l + 1) % 2
        # on the inner edge of the hatch, climbed along the facade: the climber steps onto the planks behind the ladder
        ladders.append((-w / 2 + 128 if left else w / 2 - 128, -75, l * FLOOR_H, 0 if left else 180, FLOOR_H))
    return m, ladders


def street_cables(span, seed):
    """Sagging power and phone lines across a street of this width; origin in the middle, 0 = height of the anchors."""
    rnd = random.Random(seed)
    m = Mesh()
    for _ in range(4):
        x0, x1, sag, z = rnd.uniform(-90, 90), rnd.uniform(-160, 160), rnd.uniform(18, 55), rnd.uniform(-40, 60)
        m.tube([(x0 + (x1 - x0) * t / 10, -span / 2 + span * t / 10, z - sag * 4 * (t / 10) * (1 - t / 10)) for t in range(11)], rnd.choice((1.1, 1.6)), "Dark", 4)
    return m


def laundry(span, seed):
    rnd = random.Random(seed)
    m = Mesh()
    pt = lambda t: (0, -span / 2 + span * t, -34 * 4 * t * (1 - t))
    m.tube([pt(i / 10) for i in range(11)], 0.7, "Paint", 4)
    t = 0.12
    while t < 0.85:
        w, h = rnd.uniform(45, 90) / span, rnd.uniform(50, 95)
        a, b = pt(t), pt(t + w)
        q = [(0, a[1], a[2]), (0, b[1], b[2]), (rnd.uniform(-8, 8), b[1] - 3, b[2] - h), (rnd.uniform(-8, 8), a[1] + 3, a[2] - h)]
        s = rnd.choice(("Fabric", "Paint", "Fabric"))
        m.poly(q, s)
        m.poly(q[::-1], s)
        t += w + rnd.uniform(0.02, 0.07)
    return m


def fountain():
    m = Mesh()
    m.box(-130, -40, 0, 130, 0, 330, "Trim")
    m.box(-145, -46, 330, 145, 6, 352, "Trim")
    m.box(-150, -52, 0, 150, 6, 26, "Trim")
    m.box(-60, -56, 60, 60, -40, 230, "Stone", False)
    for i in range(9):
        a0, a1 = i * math.pi / 9, (i + 1) * math.pi / 9
        m.poly([(-60 * math.cos(a0), -56, 230 + 45 * math.sin(a0)), (-60 * math.cos(a1), -56, 230 + 45 * math.sin(a1)), (0, -56, 230)][::-1], "Stone")
    m.box(-75, -120, 0, 75, -56, 62, "Trim")
    m.box(-64, -109, 40, 64, -66, 62.5, "Dark", False)
    m.tube([(0, -56, 110), (0, -70, 112), (0, -72, 104)], 3, "Rust", 6)
    return m


def plank_bridge(span):
    m = Mesh()
    for i, x in enumerate((-42, 0, 42)):
        m.box(x - 19, -span / 2 - 45, -6 + i % 2, x + 19, span / 2 + 45, i % 2, "Wood", False)
    m.box(-61, -span / 2 - 45, -6, 61, span / 2 + 45, 1, "Wood", True, False)
    for y in (-span / 4, span / 4):
        m.box(-61, y - 7, -13, 61, y + 7, -6, "Wood", False)
    return m


def tree(seed):
    """Bare plane tree in a pit."""
    rnd = random.Random(seed)
    m = Mesh()

    def grow(p, d, r, l, k):
        pts = [p]
        for i in range(4):
            d = (d[0] + rnd.uniform(-0.14, 0.14), d[1] + rnd.uniform(-0.14, 0.14), d[2] + rnd.uniform(-0.05, 0.12))
            n = math.sqrt(sum(c * c for c in d))
            d = tuple(c / n for c in d)
            pts.append(tuple(pts[-1][j] + d[j] * l / 4 for j in range(3)))
        for a, b in zip(pts, pts[1:]):
            m.tube([a, b], r, "Wood", 7 if k > 2 else 4)
        if k:
            for _ in range(rnd.randint(2, 3)):
                a = rnd.uniform(0, 6.28)
                s = rnd.uniform(0.5, 0.95)
                grow(pts[-1], (d[0] + s * math.cos(a), d[1] + s * math.sin(a), d[2] * 0.8 + 0.2), r * 0.62, l * 0.72, k - 1)
    grow((0, 0, 0), (0, 0, 1), 17, 300, 4)
    m.box(-15, -15, 0, 15, 15, 420, "Wood", True, False)
    for (x0, y0, x1, y1) in ((-90, -90, 90, -74), (-90, 74, 90, 90), (-90, -74, -74, 74), (74, -74, 90, 74)):
        m.box(x0, y0, 0, x1, y1, 22, "Stone")
    return m


def crates(seed):
    rnd = random.Random(seed)
    m = Mesh()
    for (x, y, z, s) in ((-45, 0, 0, 80), (42, 6, 0, 70), (-40, 2, 80, 62)):
        a = rnd.uniform(-10, 10)
        c = Mesh()
        c.box(-s / 2, -s / 2, 0, s / 2, s / 2, s, "Wood")
        for t in (0, s - 8):
            c.box(-s / 2 - 2, -s / 2 - 2, t, s / 2 + 2, s / 2 + 2, t + 8, "Wood", False)
        m.merge(c, x, y, z, a)
    return m


def cafe_set():
    m = Mesh()
    m.cyl(0, 0, 72, 75, 34, "Paint", 14, True)
    m.cyl(0, 0, 0, 72, 3, "Metal", 6)
    m.cyl(0, 0, 0, 3, 22, "Metal", 10)
    for (x, y, a) in ((-62, 8, 80), (58, -20, -105)):
        c = Mesh()
        c.box(-20, -20, 43, 20, 20, 46, "Wood", False)
        c.box(-20, 17, 46, 20, 20, 88, "Wood", False)
        for sx in (-17, 17):
            for sy in (-17, 17):
                c.box(sx - 1.5, sy - 1.5, 0, sx + 1.5, sy + 1.5, 43, "Metal", False)
        m.merge(c, x, y, 0, a)
    return m


def fire_barrel():
    m = Mesh()
    m.cyl(0, 0, 0, 88, 29, "Rust", 14, True, caps=False)
    for z in (28, 58):
        m.cyl(0, 0, z, z + 3, 30.5, "Rust", 14, False, caps=False)
    m.poly([(27 * math.cos(i * math.pi / 7), 27 * math.sin(i * math.pi / 7), 74) for i in range(14)], "Lamp")
    m.poly([(28 * math.cos(-i * math.pi / 7), 28 * math.sin(-i * math.pi / 7), 0) for i in range(14)], "Rust", None, True)
    return m


def rubble_pile(seed):
    m = Mesh()
    rubble(m, -190, -120, 190, 120, 0, 110, random.Random(seed), 40, "Brick")
    return m


def car(seed=1):
    """Generic abandoned saloon (invented shape): lofted body, dark windows."""
    m = Mesh()
    # cross sections along x: (x, half width, z bottom, z shoulder, z top)
    sec = [(-212, 66, 42, 70, 72), (-200, 78, 30, 82, 86), (-120, 84, 26, 90, 97), (-75, 84, 26, 93, 101), (90, 84, 26, 92, 100), (140, 83, 26, 88, 96), (200, 78, 30, 78, 82), (214, 66, 42, 64, 66)]
    ring = lambda s: [(s[0], -s[1] * 0.94, s[2]), (s[0], -s[1], (s[2] + s[3]) / 2), (s[0], -s[1] * 0.97, s[3]), (s[0], -s[1] * 0.8, s[4]), (s[0], s[1] * 0.8, s[4]), (s[0], s[1] * 0.97, s[3]), (s[0], s[1], (s[2] + s[3]) / 2), (s[0], s[1] * 0.94, s[2])]
    r = [ring(s) for s in sec]
    for a, b in zip(r, r[1:]):
        for i in range(8):
            j = (i + 1) % 8
            m.poly([a[i], b[i], b[j], a[j]], "Metal" if i < 7 else "Dark")
    m.poly(r[0][::-1], "Metal")
    m.poly(r[-1], "Metal")
    lo = [(-128, -72, 98), (102, -72, 98), (102, 72, 98), (-128, 72, 98)]
    hi = [(-72, -58, 143), (42, -58, 143), (42, 58, 143), (-72, 58, 143)]
    for i in range(4):
        j = (i + 1) % 4
        m.poly([lo[i], lo[j], hi[j], hi[i]], "Glass")
    m.poly(hi, "Metal")
    for i in range(4):
        m.beam(lo[i], hi[i], 9, 5, "Metal", False)
        m.beam(hi[i], hi[(i + 1) % 4], 8, 5, "Metal", False)
    for s in (-1, 1):
        m.beam((-12, s * 73, 99), (-14, s * 59, 144), 7, 5, "Metal", False)
        for x in (-128, 132):
            y0, y1 = (s * 70, s * 88)
            n = 14
            wy = lambda k, y, q: (x + q * math.cos(k * 2 * math.pi / n), y, 31 + q * math.sin(k * 2 * math.pi / n))
            for k in range(n):
                f = [wy(k, y0, 31), wy(k + 1, y0, 31), wy(k + 1, y1, 31), wy(k, y1, 31)]
                m.poly(f if s > 0 else f[::-1], "Dark")
            f = [wy(k, y1, 31) for k in range(n)]
            m.poly(f[::-1] if s > 0 else f, "Dark")
            f = [wy(k, y1 + s * 0.8, 17) for k in range(n)]
            m.poly(f[::-1] if s > 0 else f, "Rust")
        m.box(212, s * 55 - 12, 52, 216, s * 55 + 12, 64, "Paint", False)
        m.box(-216, s * 58 - 10, 56, -211, s * 58 + 10, 68, "Fabric", False)
        m.box(-60, s * 85 - 1, 76, -46, s * 85 + 1, 79, "Dark", False)
        m.box(60, s * 78 - 8, 92, 72, s * 78 + 14 * s, 104, "Dark", False)
    m.box(-214, -70, 34, -206, 70, 48, "Dark", False)
    m.box(206, -70, 34, 217, 70, 48, "Dark", False)
    m.box(-205, -82, 0, 208, 82, 94, "Metal", True, False)
    m.box(-90, -64, 94, 60, 64, 143, "Metal", True, False)
    return m


def tarp(w, d):
    """Tarpaulin roof on poles over a market stall / alley."""
    m = Mesh()
    n = 6
    P = lambda i, j: (-w / 2 + w * i / n, -d / 2 + d * j / n, 260 - 26 * math.sin(math.pi * i / n) * math.sin(math.pi * j / n) + 8 * math.sin(i * 2.1 + j))
    for i in range(n):
        for j in range(n):
            q = [P(i, j), P(i + 1, j), P(i + 1, j + 1), P(i, j + 1)]
            uv = [(p[0] / 200, p[1] / 200) for p in q]
            m.poly(q, "Fabric", uv)
            m.poly(q[::-1], "Fabric", uv[::-1])
    for x in (-w / 2, w / 2):
        for y in (-d / 2, d / 2):
            m.cyl(x, y, 0, 262, 3, "Metal", 6)
    m.box(-w / 2, -d / 2, 240, w / 2, d / 2, 258, "Fabric", True, False)
    return m
