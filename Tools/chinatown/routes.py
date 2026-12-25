"""
LAST EXIT - Chinatown's ways: the second pass over the plan of layout.py. Everything here is measured against what the
movement can do (jump 1.14 m high, climb onto 2.65 m, sprint 7 m/s, harmless fall 8.5 m), not drawn by eye.

  roofs()      every block's roofs become one route: planks, steel stairs, ladders; every street between two blocks gets a
               safe footbridge and, elsewhere, a bare beam as the shortcut
  underpass()  a flooded subway under each neon street, stairs at both ends, a ladder shaft in the middle
  ruin()       one house per quarter has come down: its floors are the ramps
  districts()  market, works, quarantine, fire: four quarters that look and play differently, and streets that no longer run through
  report()     what can be reached from where, on foot and with jumps
"""
import math
import random

import kit
from kit import FLOOR_H, Mesh
import parts as PT

PAVE = 12.0
G, VZ, RUN = 1666.0, 605.0, 700.0        # gravity x 1.7, jump, sprint (LECharacterMovementComponent)
UP = {"passage": 60.0, "house": 100.0, "shell": 90.0, "ruin": 0.0, "frame": 0.0}
THEMES = ("market", "works", "quarantine", "fire")
TUBE = -345.0                            # floor of the subway


def reach(drop):
    """Farthest gap (cm) a running jump from one parapet to another crosses; drop: how much lower the other one is."""
    return -1.0 if VZ * VZ + 2 * G * drop < 0 else RUN * (VZ + math.sqrt(VZ * VZ + 2 * G * drop)) / G - 60.0


# ------------------------------------------------------------------------------------------------ pieces
def rail(m, a, b, h=96, every=150):
    n = max(1, round(math.dist(a, b) / every))
    for i in range(n + 1):
        p = [a[k] + (b[k] - a[k]) * i / n for k in range(3)]; m.box(p[0] - 2.5, p[1] - 2.5, p[2], p[0] + 2.5, p[1] + 2.5, p[2] + h, "Rust", False)
    for z in (h, h * .52): m.beam((a[0], a[1], a[2] + z), (b[0], b[1], b[2] + z), 5, 5, "Rust", False)
    q = [(a[0], a[1], a[2]), (b[0], b[1], b[2]), (b[0], b[1], b[2] + h), (a[0], a[1], a[2] + h)]; m.col += [q, q[::-1]]


def flags(m, x, y, z):
    """Yellow rags: whoever came this way before marked it."""
    m.box(x - 1.5, y - 1.5, z, x + 1.5, y + 1.5, z + 150, "Bamboo", False)
    for i, (l, dz) in enumerate(((46, 0), (34, -26))): m.poly([(x, y, z + 146 + dz), (x + l, y + 7 * i, z + 138 + dz), (x + l - 9, y + 4, z + 124 + dz), (x, y, z + 126 + dz)], "Yellow"); m.poly([(x, y, z + 126 + dz), (x + l - 9, y + 4, z + 124 + dz), (x + l, y + 7 * i, z + 138 + dz), (x, y, z + 146 + dz)], "Yellow")


def gang(gap, rise):
    """Footbridge of scaffold parts over a street. Along +X from the lower roof (x = 0 its wall) to the higher one; z = 0 the lower roof. It has its full height before the far parapet."""
    m, w, top = Mesh(), 62, 106.0; a, k, b = (-62.0, top), (gap - 26.0, top + rise), (gap + 62.0, top + rise); s = (k[1] - a[1]) / (k[0] - a[0]); at = lambda x: min(a[1] + (x - a[0]) * s, k[1])
    n = int((k[0] - a[0]) // 60)
    for i in range(n):
        x0, x1 = a[0] + i * (k[0] - a[0]) / n, a[0] + (i + 1) * (k[0] - a[0]) / n
        m.beam((x0, 0, at(x0)), (x1 - 2.5, 0, at(x1 - 2.5)), 2 * w - 6 * (i % 3 == 1), 4, "Wood", False)
    for p, q in ((a, k), (k, b)):
        for y in (-w + 6, w - 6): m.beam((p[0], y, p[1] - 4), (q[0], y, q[1] - 4), 9, 16, "Rust", False) if p is a else None
        m.beam((p[0], 0, p[1]), (q[0], 0, q[1]), 2 * w, 5, "Wood"); m.polys = m.polys[:-6]          # plain slabs to walk on
    m.box(k[0], -w, k[1] - 3, b[0], w, k[1], "Wood", False)
    for y in (-w, w): rail(m, (a[0] + 30, y, at(a[0] + 30)), (k[0], y, k[1])); rail(m, (k[0], y, k[1]), (b[0] - 6, y, b[1]))
    for i in range(5):                                        # steps down onto both roofs
        z = top - (i + 1) * 17
        m.box(a[0] - (i + 1) * 27, -48, 0, a[0] - i * 27, 48, z, "Rust"); m.box(b[0] + i * 27, -48, rise, b[0] + (i + 1) * 27, 48, rise + z, "Rust")
    flags(m, a[0] + 4, w + 4, at(a[0])); flags(m, b[0] - 4, -w - 4, at(b[0]))
    return m


def beam(gap):
    """A steel girder laid from parapet to parapet: 44 cm to run on, nothing to hold."""
    m = Mesh(); z = 105.0; a, b = -70.0, gap + 70.0
    m.box(a, -22, z - 4, b, 22, z, "Steel"); m.box(6, -3, z - 26, gap - 6, 3, z - 4, "Rust", False); m.box(6, -22, z - 29, gap - 6, 22, z - 26, "Rust", False)
    for x in (a + 4, b - 12):
        for y in (-16, 16): m.box(x, y - 4, 0, x + 8, y + 4, z - 4, "Rust", False)
    flags(m, a + 6, 34, z - 12)
    return m


def roof_stair():
    """Up a party wall of one floor and over the parapet. x = 0 the wall (the higher house at +X), y along it, z = 0 the lower roof."""
    m = Mesh(); H = FLOOR_H + 106; n = 25; r = H / n; t = 25.0; x0, x1 = -122.0, -32.0
    for i in range(n):
        y = i * t; z = (i + 1) * r
        m.box(x0, y, z - 4, x1, y + t + 3, z, "Rust", False); m.box(x0, y, max(0, z - 34), x1, y + t, z, "Rust", True, False)
    y = n * t
    for x in (x0 - 2, x1 + 2): m.beam((x, 0, r * .4), (x, y, H - r * .4), 5, 24, "Rust", False)
    m.box(x0, y, H - 12, -1, y + 100, H, "Rust"); m.box(-1, y, H - 5, 34, y + 100, H, "Rust"); rail(m, (x0 + 2, 10, r), (x0 + 2, y, H)); rail(m, (x0 + 2, y, H), (x0 + 2, y + 98, H)); rail(m, (x0 + 2, y + 98, H), (30, y + 98, H))
    for x in (x0 + 6, x1 - 6): m.box(x - 4, y + 86, 0, x + 4, y + 94, H - 12, "Rust", False)
    for i in range(5): m.box(34 + i * 27, y + 6, FLOOR_H, 61 + i * 27, y + 94, H - (i + 1) * 17, "Rust")
    flags(m, x0 + 2, 4, r)
    return m


def landing(gap):
    """Deck from a roof over an alley to the wall of a higher house, where a ladder goes on. x = 0 the lower house's wall, x = gap the other wall."""
    m, w, z = Mesh(), 65, 106.0; a = -62.0; n = int((gap - a) // 42)
    for i in range(n):
        x0 = a + i * (gap - a) / n; m.box(x0, -w + 4 * (i % 3), z - 5, x0 + (gap - a) / n - 2, w - 3 * (i % 2), z, "Wood", False)
    m.box(a, -w, z - 5, gap, w, z, "Wood", True, False)
    for y in (-w + 5, w - 5): m.box(4, y - 4, z - 20, gap, y + 4, z - 5, "Rust", False); m.beam((gap, y, z - 130), (gap - 110, y, z - 14), 7, 7, "Rust", False)
    for y in (-w, w): rail(m, (a + 30, y, z), (gap - 4, y, z))
    for i in range(5): m.box(a - (i + 1) * 27, -48, 0, a - i * 27, 48, z - (i + 1) * 17, "Rust")
    flags(m, a + 4, w + 4, z)
    return m


def ladder_foot():
    """A steel step in front of the parapet, so a wall ladder can start above it. x = 0 the wall."""
    m = Mesh(); m.box(-150, -60, 91, 0, 60, 96, "Rust", False); m.box(-150, -60, 0, -26, 60, 96, "Rust", True, False); m.box(-26, -60, 91, 0, 60, 96, "Rust", True, False)
    for x in (-146, -34):
        for y in (-56, 56): m.box(x - 4, y - 4, 0, x + 4, y + 4, 90, "Rust", False)
    m.box(-196, -44, 0, -150, 44, 48, "Wood"); flags(m, -146, 62, 90)
    return m


def tunnel(w=440.0, y0=0.0, y1=5000.0):
    """The subway under a neon street. Local: x across, y along; z = 0 the street. Stairs at both ends, a hall with a shaft in the middle."""
    m = Mesh(); F, C, hw = TUBE, -62.0, w / 2; mid = (y0 + y1) / 2; hall = 460.0; HX = 640.0; n, r, t = 20, -TUBE / 20, 29.0; run = n * t
    a, b = y0 + run, y1 - run
    for i in range(n):                                        # both flights
        for s, base in ((1, y0), (-1, y1)):
            y = base + s * i * t; z = -(i + 1) * r; m.box(-105, min(y, y + s * t), F - 8 if z - F < 60 else z - 50, 105, max(y, y + s * t), z, "Concrete")
    for s, base, end in ((1, y0, a), (-1, y1, b)):
        lo, hi = min(base, end), max(base, end)
        for x in (-1, 1): m.box(x * 105, lo, F, x * 121, hi, 0, "ShopTile"); m.box(x * 105, lo, 0, x * 117, hi, 96, "Concrete")
        m.box(-117, base - 12 * (s > 0), F, 117, base + 12 * (s < 0), -r, "Concrete")
        m.box(-117, end - 10 * (s < 0), 0, 117, end + 10 * (s > 0), 96, "Concrete")
        for x in (-1, 1): m.box(min(x * 121, x * hw), end - 14 * (s > 0), F, max(x * 121, x * hw), end + 14 * (s < 0), C, "ShopTile")
        m.box(-121, end - 14 * (s > 0), C, 121, end + 14 * (s < 0), 0, "Concrete")
    for lo, hi, h in ((a, mid - hall, hw), (mid + hall, b, hw), (mid - hall, mid + hall, HX)):
        m.box(-h, lo, F - 20, h, hi, F, "FloorTile")
        holes = [(75, mid + 250, 197, mid + 354)] if h == HX else []
        kit.slab_holes(m, -h, lo, h, hi, C, C + 18, holes, "Concrete")
        for x in (-1, 1): m.box(x * h, lo, F, x * (h + 16), hi, C, "ShopTile"); m.box(x * (h - 1.5), lo, F + 120, x * h, hi, F + 138, "RedLacquer", False)
        k = max(2, int((hi - lo) // 420))
        for i in range(k):
            y = lo + (i + .5) * (hi - lo) / k; m.box(-60, y - 5, C - 8, 60, y + 5, C, "TubeLight" if (i + (h == HX)) % 2 == 0 else "Dark", False)
    for s in (-1, 1):
        for x in (-1, 1): m.box(min(x * hw, x * (HX + 16)), mid + s * hall - 8, F, max(x * hw, x * (HX + 16)), mid + s * hall + 8, C, "ShopTile")
        for x in (-330, 330): m.box(x - 26, mid + s * 190 - 26, F, x + 26, mid + s * 190 + 26, C, "ShopTile")
    for (x0, yy0, x1, yy1) in ((67, mid + 242, 75, mid + 362), (197, mid + 242, 205, mid + 362), (75, mid + 242, 197, mid + 250), (75, mid + 354, 197, mid + 362)): m.box(x0, yy0, C, x1, yy1, 0, "Concrete")
    return m


def holes(y0=0.0, y1=5000.0):
    """What the tunnel cuts out of the street (local x0, y0, x1, y1)."""
    run, mid = 20 * 29.0, (y0 + y1) / 2
    return [(-105, y0, 105, y0 + run), (-105, y1 - run, 105, y1), (75, mid + 250, 197, mid + 354)]


def ruin_mesh(w=1000.0, d=1100.0, F=3):
    """A house whose front half has come down. Two broken slabs lead from the street to its roof; the back wall and one side still stand."""
    m, rnd = Mesh(), random.Random(77); H = F * FLOOR_H
    def slab(a, b, wd, slot="Concrete"):
        m.beam(a, b, wd, 24, slot)
        for _ in range(9):
            t, e = rnd.random(), rnd.choice((-1, 1)); p = [a[k] + (b[k] - a[k]) * t for k in range(3)]; dx, dy = b[0] - a[0], b[1] - a[1]; l = math.hypot(dx, dy); q = (p[0] - dy / l * e * wd / 2, p[1] + dx / l * e * wd / 2, p[2] - 12)
            m.tube([q, (q[0] - dy / l * e * rnd.uniform(18, 55), q[1] + dx / l * e * rnd.uniform(18, 55), q[2] + rnd.uniform(-30, 14))], .9, "Rust", 4)
    # what stands: back and left wall with window holes, burnt
    for f in range(F):
        z = f * FLOOR_H
        for x in range(0, int(w), 250):
            top = z + FLOOR_H - (rnd.uniform(40, 170) if f == F - 1 and x > 480 else 0)
            m.box(x, d - 24, z, x + 65, d, top, "Brick"); m.box(x + 185, d - 24, z, x + 250, d, top, "Brick"); m.box(x + 65, d - 24, z, x + 185, d, z + 90, "Brick")
            if top > z + 310: m.box(x + 65, d - 24, z + 300, x + 185, d, top, "Brick")
        for y in range(0, int(d) - 24, 269):
            top = z + FLOOR_H - (rnd.uniform(60, 200) if f == F - 1 and y < 300 else 0)
            if f == 0 and y == 269: continue
            m.box(0, y, z, 24, y + 80, top, "Brick"); m.box(0, y + 200, z, 24, y + 269, top, "Brick"); m.box(0, y + 80, z, 24, y + 200, z + 90, "Brick")
            if top > z + 310: m.box(0, y + 80, z + 300, 24, y + 200, top, "Brick")
    m.box(0, 0, -8, w, d, 1, "FloorTile")
    # floors that are left, along the back
    m.box(24, 640, FLOOR_H - 24, w - 20, d - 24, FLOOR_H, "Concrete"); m.box(24, 640, 2 * FLOOR_H - 24, 345, d - 24, 2 * FLOOR_H, "Concrete"); m.box(24, 700, H - 24, w - 20, d - 24, H, "Concrete")
    slab((840, -40, 6), (840, 660, FLOOR_H), 230)                       # street -> first floor
    slab((930, 850, FLOOR_H + 2), (590, 850, FLOOR_H + 172), 190); m.box(560, 750, FLOOR_H + 148, 600, 950, FLOOR_H + 172, "Concrete")
    slab((575, 850, FLOOR_H + 171), (330, 850, 2 * FLOOR_H), 190)        # first -> second floor, broken in the middle
    m.box(24, 170, 2 * FLOOR_H - 24, 480, 640, 2 * FLOOR_H, "Concrete")  # a tongue of the second floor
    slab((115, 260, 2 * FLOOR_H), (115, 720, H), 165)                    # second floor -> roof
    for x, y in ((462, 625), (462, 190), (700, 640), (w - 40, 640)): m.box(x - 16, y - 16, 0, x + 16, y + 16, (2 if x < 500 else 1) * FLOOR_H - 24, "Concrete")
    import sites
    for (x0, y0, x1, y1, h, n) in ((380, 20, 690, 560, 95, 34), (430, 660, 760, 1040, 60, 14)): sites.rubble(m, x0, y0, x1, y1, 0, h, rnd, n, "Brick")
    for _ in range(10):
        x, y = rnd.uniform(60, w - 60), rnd.uniform(660, d - 60); m.beam((x, y, H + 5), (x + rnd.uniform(-90, 90), y + rnd.uniform(-60, 60), H + rnd.uniform(6, 30)), 14, 12, "Wood", False)
    flags(m, 715, 6, 60)
    return m


def tent(w=520.0, d=360.0):
    """Relief tent: white sheet over a steel frame, open at both ends."""
    m = Mesh(); h0, h1 = 190.0, 290.0
    for s in (-1, 1):
        roof = [(-w / 2, s * d / 2, h0), (w / 2, s * d / 2, h0), (w / 2, 0, h1), (-w / 2, 0, h1)]; wall = [(-w / 2, s * d / 2, 0), (w / 2, s * d / 2, 0), (w / 2, s * d / 2, h0), (-w / 2, s * d / 2, h0)]
        for q in (roof, wall): m.col += [q, q[::-1]]
        PT.drape(m, *roof, "Canvas", 15, 5, 9, 2.0, 3 + s, (w / 100, 2.0)); PT.drape(m, *wall, "Canvas", 15, 4, 0, 2.6, 7 + s, (w / 100, h0 / 100)); PT.drape(m, (-w / 2 - 3, s * (d / 2 + 3), h0 - 24), (w / 2 + 3, s * (d / 2 + 3), h0 - 24), (w / 2 + 3, s * (d / 2 + 2), h0 + 1), (-w / 2 - 3, s * (d / 2 + 2), h0 + 1), "Canvas", 15, 1, 0, 1.6, 9 + s, (w / 100, .25))
        for x in (-w / 2, -w / 6, w / 6, w / 2): m.tube([(x, s * d / 2, 0), (x, s * d / 2, h0), (x, 0, h1)], 2.6, "Metal", 6)
        for a in ((-60, 60, 80, 112), (-20, 20, 60, 80), (-20, 20, 112, 132)):           # red cross on both sides
            q = [(a[0], s * (d / 2 + 5), a[2]), (a[1], s * (d / 2 + 5), a[2]), (a[1], s * (d / 2 + 5), a[3]), (a[0], s * (d / 2 + 5), a[3])]; m.poly(q if s < 0 else q[::-1], "Red")
    return m


def barricade(w=800.0, gap=130.0, seed=1):
    """Doors, sheets, pallets and a car body across a street: 2.3 m, climbable on both sides; a slit at one end that one body fits through."""
    m, rnd = Mesh(), random.Random(seed); x0, x1 = -w / 2 + gap, w / 2
    x = x0
    while x < x1 - 20:
        a = min(rnd.uniform(90, 170), x1 - x); h = rnd.uniform(205, 238); s = rnd.choice(("Wood", "Rust", "Metal", "Wood", "Paint")); y = rnd.uniform(-9, 9)
        m.box(x, y - 4, rnd.uniform(0, 14), x + a - 3, y + 4, h, s, False)
        for z in (60, 150): m.box(x - 6, y - 12, z, x + a + 4, y - 4, z + 12, "Wood", False)
        m.beam((x + a / 2, 95, 4), (x + a / 2, 12, h - 40), 10, 8, "Wood", False); x += a
    m.box(x0, -14, 0, x1, 14, 228, "Wood", True, False)
    for i in range(int((x1 - x0) // 62)):                       # sandbags
        for r in range(3):
            c = x0 + 36 + i * 62 + 31 * (r % 2)
            if c < x1 - 30: PT.bag(m, c, -40 + rnd.uniform(-3, 3), r * 15, 66, 40, 18, rnd.uniform(-7, 7), "Sack", seed * 100 + i * 7 + r)
    m.box(x0, -62, 0, x1, -14, 46, "Bamboo", True, False)
    for x in (x0 + 60, x1 - 90): m.box(x - 50, 20, 0, x + 50, 110, 104, "Wood")
    return m


def bus():
    """A city bus that never left. Its roof is a step, its doors stand open: one can go through it."""
    m = Mesh(); L, W, H = 1080.0, 250.0, 296.0; a, b = -L / 2, L / 2
    m.box(a, -W / 2, 24, b, W / 2, 42, "Metal"); m.box(a, -W / 2, H - 10, b, W / 2, H, "Paint"); m.box(a, -W / 2, 42, a + 8, W / 2, H - 10, "RedLacquer")
    m.box(b - 8, -W / 2, 42, b, W / 2, 120, "RedLacquer"); m.box(b - 8, -W / 2, 250, b, W / 2, H - 10, "RedLacquer")
    for s in (-1, 1):
        y0, y1 = sorted((s * W / 2, s * (W / 2 - 7))); doors = ((b - 190, b - 70), (-60, 70)) if s < 0 else ((a + 120, a + 240),); x = a + 8
        for p, q in sorted(doors) + [(b - 8, b - 8)]:
            m.box(x, y0, 42, p, y1, 128, "RedLacquer"); m.box(x, y0, 240, p, y1, H - 10, "Paint")
            for k in range(int((p - x) // 150) + 1): c = min(x + k * 150, p - 8); m.box(c, y0, 128, c + 8, y1, 240, "Metal", False)
            q0 = [(x, s * W / 2, 128), (p, s * W / 2, 128), (p, s * W / 2, 240), (x, s * W / 2, 240)]
            if (k := int(p - x)) > 60: m.col += [q0, q0[::-1]]
            m.box(p, y0, 262, q, y1, H - 10, "Paint") if q > p else None; x = q
        for x in (a + 210, b - 260):
            c = (x, s * (W / 2 - 6), 46); n = 16; f = [(c[0] + 46 * math.cos(i * 2 * math.pi / n), s * (W / 2 + 2), c[2] + 46 * math.sin(i * 2 * math.pi / n)) for i in range(n)]; m.poly(f[::-1] if s > 0 else f, "Dark"); m.box(x - 38, min(c[1], c[1] - s * 24), 0, x + 38, max(c[1], c[1] - s * 24), 80, "Dark", False)
    for i in range(7):
        x = a + 60 + i * 118
        for y in (-72, 72):
            if abs(x) < 110 and y < 0 or (x < a + 270 and y > 0): continue
            m.box(x, y - 44, 42, x + 44, y + 44, 96, "Fabric"); m.box(x, y - 44, 96, x + 10, y + 44, 156, "Fabric")
    m.box(b + .5, -96, 250, b + 3, 96, 284, "Dark", False)
    return m


def camp():
    """Somebody lived up here: a sheet over poles, a mattress, crates, a lantern."""
    m = Mesh(); P = [(-150, -110, 190), (150, -110, 176), (150, 110, 128), (-150, 110, 140)]
    PT.drape(m, *P, "StripeBlue", 8, 6, 16, 2.5, 5); m.col += [P, P[::-1]]
    for x, y, z in P: m.cyl(x, y, 0, z, 3, "Bamboo", 6)
    m.box(-120, -20, 0, 60, 70, 16, "Fabric", False); m.box(-118, 44, 16, -70, 66, 26, "Paint", False); m.box(86, 30, 0, 134, 84, 46, "Wood"); m.box(92, -80, 0, 136, -36, 38, "Wood", False)
    m.cyl(110, 56, 46, 66, 6, "Lamp", 8); m.cyl(108, -58, 38, 60, 5, "Red", 8)
    for i in range(6): m.cyl(-134 + i * 9, -72 + (i * 37) % 23, 0, 12, 3.4, "Metal", 7)
    return m


def scaffold(top=1450.0, w=600.0):
    """Bamboo scaffold on a front whose decks lie left and right in turn, 2.4 m apart: climbed by hand, no ladder. Origin: middle of the wall, out = -Y."""
    m, rnd = Mesh(), random.Random(int(top)); n = max(1, math.ceil((top - 235) / 240)); st = (top - 235) / n if n else 240; zs = [min(240, st + 0) + i * st for i in range(n)]
    for x in (-w / 2, -w / 4, 0, w / 4, w / 2):
        for y in (-14, -146): m.tube([(x, y, 0), (x + rnd.uniform(-4, 4), y, top + rnd.uniform(-60, 40))], 4.6, "Bamboo", 6); m.box(x - 5, y - 5, 0, x + 5, y + 5, top - 60, "Bamboo", True, False)
    for i, z in enumerate(zs):
        x0, x1 = ((-w / 2 - 20, 14), (-14, w / 2 + 20))[i % 2]
        for k in range(5): m.box(x0, -148 + k * 28, z - 4, x1, -148 + k * 28 + 25, z - (k % 2), "Wood", False)
        m.box(x0, -150, z - 9, x1, -8, z, "Wood", True, False)
        for y in (-14, -146): m.tube([(-w / 2 - 40, y, z - 12), (w / 2 + 40, y, z - 12 + rnd.uniform(-4, 4))], 3.8, "Bamboo", 5)
        m.tube([(x0, -150, z + 95), (x1, -150, z + 95)], 3, "Bamboo", 5)
        if i % 2: q = [(x0, -153, z), (x1, -153, z), (x1, -153, z + 200), (x0, -153, z + 200)]; u = [(0, 0), (3, 0), (3, 2), (0, 2)]; m.poly(q, "Net", u); m.poly(q[::-1], "Net", u[::-1])
    flags(m, -w / 2 - 18, -146, max(0, zs[0] - 4))
    return m


def frame(w=1000.0, d=1100.0, F=5):
    """A house that was never finished: columns, slabs, stairs, no walls. Every floor can be entered from the neighbours, the scaffold or the stairs."""
    m, rnd = Mesh(), random.Random(5); H = F * FLOOR_H; sw = kit.stairwell(w)
    m.box(0, 0, -8, w, d, 1, "Concrete")
    for f in range(1, F + 1): kit.slab_holes(m, 0, 0, w, d, f * FLOOR_H - 25, f * FLOOR_H, [sw], "Concrete")
    for f in range(F):
        kit.stairs(m, w, f); z = f * FLOOR_H
        for x in (20, w * .5 - 60, w - 20):
            for y in (20, d * .5, d - 20): 
                if not (x > sw[0] - 20 and x < sw[2] + 20 and sw[1] - 20 < y < sw[3] + 20): m.box(x - 20, y - 20, z, x + 20, y + 20, z + FLOOR_H - 25, "Concrete")
        if f in (1, 3): m.box(0, d - 14, z, w * .55, d, z + 105, "Brick"); m.box(w * .1, 0, z, w * .42, 14, z + 105, "Brick")
        if f: rail(m, (6, 60, z), (6, d - 60, z))
        x, y = rnd.uniform(120, w * .4), rnd.uniform(160, d - 200)
        m.box(x, y, z, x + 120, y + 90, z + 62, "Brick"); m.box(x + 170, y, z, x + 260, y + 60, z + 34, "Bamboo", True)
    for x in (20, w * .5 - 60, w - 20):
        for y in (20, d * .5, d - 20):
            for dx in (-10, 10): m.tube([(x + dx, y, H), (x + dx + rnd.uniform(-8, 8), y, H + rnd.uniform(50, 90))], 1.1, "Rust", 4)
    for f in (1, 2, 4):
        z = f * FLOOR_H; q = [(20, -4, z), (w * .5, -4, z), (w * .5, -4, z + 300), (20, -4, z + 300)]; u = [(0, 0), (5, 0), (5, 3), (0, 3)]; m.poly(q, "Net", u); m.poly(q[::-1], "Net", u[::-1])
    return m


def crane(H=2900.0, J=2600.0):
    """Tower crane. The mast has a ladder (its -Y side), the jib a grated walk along +X; it ends over a roof."""
    m = Mesh(); a = 75.0
    m.box(-150, -150, 0, 150, 150, 46, "Concrete")
    for x in (-a, a):
        for y in (-a, a): m.box(x - 7, y - 7, 46, x + 7, y + 7, H, "Yellow", False)
    z = 46.0; k = 0
    while z < H - 150:
        for (p, q) in (((-a, -a), (a, -a)), ((a, -a), (a, a)), ((a, a), (-a, a)), ((-a, a), (-a, -a))):
            m.beam((*p, z), (*q, z), 6, 6, "Yellow", False); m.beam((*(p if k % 2 else q), z), (*(q if k % 2 else p), z + 170), 5, 5, "Yellow", False)
        z += 170; k += 1
    m.box(-a, -a, 46, a, a, H - 6, "Yellow", True, False)
    m.box(-a, -a, H - 8, a, a, H, "Rust")
    for s in (-1, 1): m.beam((-900, s * 62, H - 12), (J, s * 62, H - 12), 9, 14, "Yellow", False); m.beam((a, s * 62, H + 96), (J, s * 62, H + 96), 6, 6, "Yellow", False)
    m.box(a, -58, H - 8, J, 58, H, "Rust"); m.box(-900, -58, H - 8, -a, 58, H, "Rust"); m.box(-890, -100, H - 150, -640, 100, H - 10, "Concrete")
    n = int((J - a) // 200)
    for i in range(n + 1):
        x = a + i * (J - a) / n
        for s in (-1, 1):
            m.beam((x, s * 62, H), (x, s * 62, H + 96), 5, 5, "Yellow", False)
            if i < n: m.beam((x, s * 62, H), (x + (J - a) / n, s * 62, H + 96), 4, 4, "Yellow", False)
    for s in (-1, 1): q = [(a, s * 62, H), (J - 160, s * 62, H), (J - 160, s * 62, H + 96), (a, s * 62, H + 96)]; m.col += [q, q[::-1]]
    m.box(90, 70, H - 40, 260, 230, H + 190, "Paint"); m.box(258, 80, H + 60, 262, 220, H + 170, "Glass", False)
    m.beam((0, 0, H), (0, 0, H + 520), 26, 26, "Yellow", False)
    for x in (J * .7, -760): m.tube([(0, 0, H + 516), (x, 0, H + 96 if x > 0 else H)], 2.4, "Dark", 4)
    m.cyl(0, 0, H + 520, H + 548, 12, "Lantern", 8); m.cyl(J - 20, 0, H + 100, H + 122, 9, "Lantern", 8)
    m.tube([(J * .55, 0, H - 10), (J * .55, 0, H - 700)], 2, "Dark", 4); m.box(J * .55 - 9, -9, H - 760, J * .55 + 9, 9, H - 700, "Rust", False)
    flags(m, J - 30, 58, H)
    return m


def pipe():
    """Concrete drain pipe to run through or over."""
    m = Mesh(); R0, R1, L, n = 142.0, 124.0, 480.0, 12; p = lambda r, i, x: (x, r * math.cos(i * 2 * math.pi / n), 142 + r * math.sin(i * 2 * math.pi / n))
    for i in range(n):
        o = [p(R0, i, -L / 2), p(R0, i + 1, -L / 2), p(R0, i + 1, L / 2), p(R0, i, L / 2)]; q = [p(R1, i, L / 2), p(R1, i + 1, L / 2), p(R1, i + 1, -L / 2), p(R1, i, -L / 2)]
        m.poly(o, "Concrete", None, True); m.poly(q, "Concrete", None, True)
        for x, s in ((-L / 2, 1), (L / 2, -1)): e = [p(R0, i, x), p(R1, i, x), p(R1, i + 1, x), p(R0, i + 1, x)]; m.poly(e[::-s], "Concrete", None, True)
    for s in (-1, 1): m.box(-160, s * 150 - 14, 0, 160, s * 150 + 14, 26, "Wood", False)
    return m


def tarp_market():
    """Market roof one can run on: a sheet over a stout frame."""
    m = Mesh(); w, d, z = 560.0, 380.0, 246.0
    for i in range(7): m.beam((-w / 2 + i * w / 6, -d / 2, z - 8), (-w / 2 + i * w / 6, d / 2, z - 8), 7, 7, "Bamboo", False)
    for i in range(6): a, b = -w / 2 + i * w / 6 - (16 if i == 0 else 0), -w / 2 + (i + 1) * w / 6 + (16 if i == 5 else 0); PT.drape(m, (a, -d / 2 - 16, z), (b, -d / 2 - 16, z), (b, d / 2 + 16, z), (a, d / 2 + 16, z), "StripeRed", 4, 10, 7, .9, 20 + i, ((b - a) / 100, d / 100 + .32))
    m.box(-w / 2 - 16, -d / 2 - 16, z - 12, w / 2 + 16, d / 2 + 16, z, "Fabric", True, False)
    for s in (-1, 1):
        e = [(-w / 2 - 16, s * (d / 2 + 16), z - 34), (w / 2 + 16, s * (d / 2 + 16), z - 34), (w / 2 + 16, s * (d / 2 + 16), z), (-w / 2 - 16, s * (d / 2 + 16), z)]; PT.drape(m, *e, "StripeRed", 18, 1, 0, 2.2, 40 + s, (w / 100 + .32, .34))
        for x in (-w / 2, 0, w / 2): m.box(x - 5, s * d / 2 - 5, 0, x + 5, s * d / 2 + 5, z - 10, "Bamboo")
    return m


PIECES = {"RoofStair": roof_stair, "LadderFoot": ladder_foot, "Tent": tent, "BarricadeA": lambda: barricade(800, 130, 1), "BarricadeB": lambda: barricade(600, 120, 2), "Bus": bus, "RoofCamp": camp, "Subway": tunnel, "Pipe": pipe, "MarketRoof": tarp_market}
import re  # noqa: E402
SIZED = [(r"Ruin(\d+)", ruin_mesh), (r"Frame(\d+)", frame), (r"Gang(\d+)_(\d+)", gang), (r"Beam(\d+)", beam), (r"Landing(\d+)", landing), (r"Scaffold(\d+)", scaffold), (r"Crane(\d+)_(\d+)", crane)]


def piece(name):
    """Builder of a mesh by name, or None."""
    if name in PIECES: return PIECES[name]
    for rx, f in SIZED:
        q = re.fullmatch(rx, name)
        if q: return lambda: f(*(float(v) for v in q.groups()))
    return None


# ------------------------------------------------------------------------------------------------ geometry of the plan
class Roof:
    def __init__(self, b, i, FC):
        self.b, self.i, self.FC = b, i, FC; p = [FC.local_to_world(b, u, v) for u in (0, b["w"]) for v in (0, b["d"])]
        self.r = (min(q[0] for q in p), min(q[1] for q in p), max(q[0] for q in p), max(q[1] for q in p)); self.F = b["floors"]; self.z = PAVE + self.F * FLOOR_H; self.par = UP[b["kind"]]; self.boxes = []

    def local(self, x, y):
        a = math.radians(self.b["yaw"]); dx, dy = x - self.b["x"], y - self.b["y"]; return dx * math.cos(a) + dy * math.sin(a), -dx * math.sin(a) + dy * math.cos(a)

    def clear(self, x0, y0, x1, y1, inside=True):
        """Nothing stands on this piece of the roof (world rectangle)."""
        p, q = self.local(x0, y0), self.local(x1, y1); a, b, c, d = min(p[0], q[0]), min(p[1], q[1]), max(p[0], q[0]), max(p[1], q[1])
        if inside and (a < -1 or b < -1 or c > self.b["w"] + 1 or d > self.b["d"] + 1): return False
        return not any(u0 < c and u1 > a and v0 < d and v1 > b for u0, v0, u1, v1 in self.boxes)


def measure(L, FC, meshof):
    """All roofs inside the town with what stands on them."""
    out, cache = [], {}
    for i, b in enumerate(L.buildings):
        R = Roof(b, i, FC)
        if max(abs(v) for v in R.r) > 9850: continue               # the houses that close the town
        n = b["mesh"]
        if n not in cache:
            H, w, d = b["floors"] * FLOOR_H, b["w"], b["d"]; c = []
            for vs in meshof(n).col:
                if max(v[2] for v in vs) < H + 14 or min(v[2] for v in vs) > H + 330: continue
                q = (min(v[0] for v in vs), min(v[1] for v in vs), max(v[0] for v in vs), max(v[1] for v in vs))
                if q[2] < 32 or q[0] > w - 32 or q[3] < 32 or q[1] > d - 32: continue          # parapets
                c.append(q)
            cache[n] = c
        R.boxes = list(cache[n]); out.append(R)
        if b["kind"] == "ruin": R.boxes += [(0, 0, b["w"], 735), (24, 640, 230, 900)]
        if b["kind"] == "frame": q = kit.stairwell(b["w"]); R.boxes.append((q[0] - 40, q[1] - 150, q[2] + 40, q[3] + 150))
    return out


def relation(A, B):
    """(gap, axis unit vector from A to B, lateral overlap) or None."""
    dx, dy = max(A.r[0] - B.r[2], B.r[0] - A.r[2]), max(A.r[1] - B.r[3], B.r[1] - A.r[3])
    if dx > dy:
        lo, hi = max(A.r[1], B.r[1]), min(A.r[3], B.r[3]); return (max(dx, 0), (1 if B.r[0] >= A.r[2] - 1 else -1, 0), (lo, hi)) if hi - lo > 150 else None
    lo, hi = max(A.r[0], B.r[0]), min(A.r[2], B.r[2]); return (max(dy, 0), (0, 1 if B.r[1] >= A.r[3] - 1 else -1), (lo, hi)) if hi - lo > 150 else None


class Net:
    """Puts the pieces down and remembers what they join."""
    def __init__(self, L, FC, roofs, meshof):
        self.meshof = meshof; self.L, self.FC, self.R, self.links = L, FC, roofs, []; self.par = {r.i: r.i for r in roofs}
        self.high = [(it["x"], it["y"], it["z"]) for it in L.items if it["z"] > 900 and any(k in it["mesh"] for k in ("Blade", "Roof", "Flat"))] + [(it["x"], it["y"], it["z"] + 1300) for it in L.items + L.up["extra"] if "FireEscape" in it["mesh"]]

    def find(self, i):
        while self.par[i] != i: i = self.par[i]
        return i

    def join(self, A, B): self.par[self.find(A.i)] = self.find(B.i)

    def wall(self, A, d, s):
        """World point on A's edge towards d at lateral position s."""
        return ((A.r[2] if d[0] > 0 else A.r[0]), s) if d[0] else (s, (A.r[3] if d[1] > 0 else A.r[1]))

    def rect(self, p, d, along, side):
        """World rectangle: along = (from, to) in direction d from p, side = (from, to) to the left of d."""
        l = (-d[1], d[0]); q = [(p[0] + d[0] * a + l[0] * s, p[1] + d[1] * a + l[1] * s) for a in along for s in side]; return min(v[0] for v in q), min(v[1] for v in q), max(v[0] for v in q), max(v[1] for v in q)

    def take(self, A, rc):
        p, q = A.local(rc[0], rc[1]), A.local(rc[2], rc[3]); A.boxes.append((min(p[0], q[0]) - 30, min(p[1], q[1]) - 30, max(p[0], q[0]) + 30, max(p[1], q[1]) + 30))

    def spots(self, lo, hi, margin, step=25):
        c = (lo + hi) / 2; v = [lo + margin + i * step for i in range(int((hi - lo - 2 * margin) // step) + 1)]; return sorted(v, key=lambda s: abs(s - c))

    def put(self, mesh, p, z, d, folder="RoofRoutes"): self.L.put(mesh, p[0], p[1], z, math.degrees(math.atan2(d[1], d[0])) % 360, folder=folder, tags=("Climbable",))

    def note(self, kind, A, B, p, d, **k): self.links.append(dict(kind=kind, a=A.i, b=B.i, x=round(p[0], 1), y=round(p[1], 1), d=d, z=A.z, z2=B.z, **k)); self.join(A, B)

    def facade(self, r, rc, z0, z1):
        """How far solid parts stick out of this wall there."""
        p, q = r.local(rc[0], rc[1]), r.local(rc[2], rc[3]); a, b, c, d = min(p[0], q[0]), min(p[1], q[1]), max(p[0], q[0]), max(p[1], q[1]); out = 0.0
        for vs in self.meshof(r.b["mesh"]).col:
            lo, hi = [min(v[k] for v in vs) for k in range(3)], [max(v[k] for v in vs) for k in range(3)]
            if lo[0] < c and hi[0] > a and lo[1] < d and hi[1] > b and lo[2] + PAVE < z1 and hi[2] + PAVE > z0: out = max(out, -lo[0], -lo[1], hi[0] - r.b["w"], hi[1] - r.b["d"])
        return out

    def across(self, A, B, kind):
        """Bridge or beam from the lower roof A to B over a street."""
        gap, d, (lo, hi) = relation(A, B); rise = B.z - A.z
        for s in self.spots(lo, hi, 95):
            p = self.wall(A, d, s); q = (p[0] + d[0] * gap, p[1] + d[1] * gap); deep = 235 if kind == "bridge" else 120; ra, rb = self.rect(p, d, (-deep, -30), (-75, 75)), self.rect(q, d, (30, deep), (-75, 75))
            if not (A.clear(*ra) and B.clear(*rb)): continue
            m = ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2); l = (-d[1], d[0])
            if any(abs((x - m[0]) * l[0] + (y - m[1]) * l[1]) < 330 and abs((x - m[0]) * d[0] + (y - m[1]) * d[1]) < gap / 2 + 200 and z > min(A.z, B.z) - 420 for x, y, z in self.high): continue
            self.put("Gang%d_%d" % (round(gap), round(rise)) if kind == "bridge" else "Beam%d" % round(gap), p, A.z, d); self.take(A, ra); self.take(B, rb); self.note(kind, A, B, p, d, gap=gap); self.high.append((*m, A.z + 500)); return True
        return False

    def alley(self, A, B):
        gap, d, (lo, hi) = relation(A, B)
        for s in self.spots(lo, hi, 90):
            p = self.wall(A, d, s); q = (p[0] + d[0] * gap, p[1] + d[1] * gap); ra, rb = self.rect(p, d, (-130, -30), (-65, 65)), self.rect(q, d, (30, 130), (-65, 65))
            if A.clear(*ra) and B.clear(*rb):
                m = (p[0] + d[0] * gap / 2, p[1] + d[1] * gap / 2); self.L.put("Plank3", *m, A.z + max(A.par, B.par) + 7, (math.degrees(math.atan2(d[1], d[0])) - 90) % 360, folder="RoofRoutes", tags=("Climbable",)); self.take(A, ra); self.take(B, rb); self.note("plank", A, B, p, d, gap=gap); return True
        return False

    def over(self, A, B):
        """Over the gap to the bare wall of the higher house B and up it by ladder."""
        gap, d, (lo, hi) = relation(A, B); l = (-d[1], d[0])
        for s in self.spots(lo, hi, 90):
            p = self.wall(A, d, s); q = (p[0] + d[0] * gap, p[1] + d[1] * gap); ra, rb = self.rect(p, d, (-235, -30), (-75, 75)), self.rect(q, d, (30, 190), (-60, 60)); m = ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
            if not (A.clear(*ra) and B.clear(*rb)): continue
            out = self.facade(B, self.rect(q, d, (-125, -1), (-50, 50)), A.z + 90, B.z + B.par + 60)
            if out > 40 or self.facade(A, self.rect(p, d, (1, 125), (-70, 70)), A.z + 110, A.z + 330) > 15: continue
            if any(abs((x - m[0]) * l[0] + (y - m[1]) * l[1]) < 330 and abs((x - m[0]) * d[0] + (y - m[1]) * d[1]) < gap / 2 + 200 and A.z - 420 < z < B.z + 900 for x, y, z in self.high): continue
            z0 = A.z + 106; h = B.z + B.par + 4 - z0
            self.put("Landing%d" % round(gap), p, A.z, d); self.L.ladders.append((q[0] - d[0] * out, q[1] - d[1] * out, z0, math.degrees(math.atan2(d[1], d[0])) % 360, h)); self.take(A, ra); self.take(B, rb); self.note("landing", A, B, p, d, gap=gap, h=h); self.high.append((*m, A.z + 300)); return True
        return False

    def wall_up(self, A, B):
        """From A up onto the higher neighbour B it touches: stairs for one floor, a ladder for more."""
        gap, d, (lo, hi) = relation(A, B); dF = B.F - A.F; l = (-d[1], d[0]); sgn = l[0] + l[1]
        if dF == 1 and hi - lo > 800:
            for s0 in range(int(lo) + (125 if sgn > 0 else 30), int(hi) - 725 - (30 if sgn > 0 else 125), 20):
                s = s0 if sgn > 0 else s0 + 725; p = self.wall(A, d, s); ra = self.rect(p, d, (-215, -30), (-60, 725)); rb = self.rect((p[0] + l[0] * 625, p[1] + l[1] * 625), d, (30, 240), (0, 100))
                if A.clear(*ra, inside=False) and B.clear(*rb):
                    self.put("RoofStair", p, A.z, d); self.take(A, ra); self.take(B, rb); self.note("stair", A, B, p, d); self.high += [(p[0] + l[0] * t, p[1] + l[1] * t, B.z) for t in (0, 350, 670)]; return True
        for s in self.spots(lo, hi, 80):
            p = self.wall(A, d, s); ra, rb = self.rect(p, d, (-260, -30), (-70, 70)), self.rect(p, d, (30, 190), (-60, 60))
            if A.clear(*ra) and B.clear(*rb) and self.facade(B, self.rect(p, d, (-125, -1), (-50, 50)), A.z + 96, B.z + B.par + 60) < 5:
                self.put("LadderFoot", p, A.z, d); h = B.z + B.par + 4 - (A.z + 96); self.L.ladders.append((p[0], p[1], A.z + 96, math.degrees(math.atan2(d[1], d[0])) % 360, h)); self.take(A, ra); self.take(B, rb); self.note("ladder", A, B, p, d, h=h); return True
        return False


def roofs(L, FC, meshof):
    R = measure(L, FC, meshof); L.items = [it for it in L.items if "Plank3" not in it["mesh"]]; N = Net(L, FC, R, meshof)
    used = [(b["x"], b["y"]) for b in L.up["breakers"]]
    inside = lambda r, x, y: r.r[0] <= x <= r.r[2] and r.r[1] <= y <= r.r[3]
    for r in R:                                                 # the breakers keep their place and the way to it
        for x, y in used:
            if inside(r, x, y): u, v = r.local(x, y); r.boxes.append((u - 130, v - 260, u + 130, v + 130))
    for it in L.items + L.up["extra"]:
        if "FireEscape" in it["mesh"]:
            for r in R:
                x, y = FC.local_to_world(it, 66, 120)
                if inside(r, x, y): u, v = r.local(x, y); r.boxes.append((u - 90, v - 130, u + 90, v + 130))
    pairs = [(A, B, relation(A, B)) for n, A in enumerate(R) for B in R[:n]]; pairs = [(A, B, q) for A, B, q in pairs if q]
    touch = [(A, B) if A.F <= B.F else (B, A) for A, B, q in pairs if q[0] < 50]
    for A, B in touch:
        if A.F == B.F: N.join(A, B); N.links.append(dict(kind="open", a=A.i, b=B.i))
    block = {r.i: r.i for r in R}
    def bf(i):
        while block[i] != i: i = block[i]
        return i
    for A, B, q in pairs:
        if q[0] < 330: block[bf(A.i)] = bf(B.i)
    inner = [(1.0, "plank", A, B) for A, B, q in pairs if 200 < q[0] < 330 and A.F == B.F] + [({1: 1.2, 2: 1.5, 3: 2.2, 4: 3.0}[B.F - A.F] + (.8 if "passage" in (A.b["kind"], B.b["kind"]) else 0), "up", A, B) for A, B in touch if 1 <= B.F - A.F <= 4]
    for _c, kind, A, B in sorted(inner, key=lambda q: (q[0], q[2].i, q[3].i)):
        if N.find(A.i) != N.find(B.i): (N.alley if kind == "plank" else N.wall_up)(A, B)
    seams = {}
    for A, B, q in pairs:
        if 420 < q[0] < 930 and abs(A.F - B.F) <= 1: seams.setdefault(tuple(sorted((bf(A.i), bf(B.i)))), []).append((A, B) if A.F <= B.F else (B, A))
    for key, c in sorted(seams.items()):
        far = lambda p: -abs(p[0].F + p[1].F - 9)
        c.sort(key=lambda p: (p[1].F - p[0].F, "passage" in (p[0].b["kind"], p[1].b["kind"]), p[0].F, p[0].i)); one = next((p for p in c if N.across(*p, "bridge")), None)
        if one:
            got = 0                                              # the shortcuts lie elsewhere and level
            for p in c:
                if p[0].F == p[1].F and p != one and got < 2: got += N.across(*p, "beam")
    # what is still alone: over an alley, then over a street
    rest = sorted(((q[0] > 330, abs(A.F - B.F), n, (A, B) if A.F <= B.F else (B, A)) for n, (A, B, q) in enumerate(pairs) if 200 < q[0] < 930 and A.F != B.F), key=lambda t: t[:3])
    for A, B, q in pairs:                                       # leaps too wide to jump get a girder where nothing else is near
        if 420 < q[0] < 930 and A.F == B.F and sum(l["kind"] == "beam" for l in N.links) < 14 and not any(l.get("x") and l["kind"] in ("beam", "bridge") and {l["a"], l["b"]} & {A.i, B.i} for l in N.links): N.across(A, B, "beam")
    for street, _f, _n, (A, B) in rest:
        if N.find(A.i) != N.find(B.i): (street and B.F - A.F == 1 and N.across(A, B, "bridge")) or N.over(A, B)
    for A, B in touch:
        if B.F - A.F == 5 and N.find(A.i) != N.find(B.i): N.wall_up(A, B)
    for _s in range(2):
        for A, B, q in pairs:
            if 420 < q[0] < 930 and A.F == B.F and N.find(A.i) != N.find(B.i): N.across(A, B, "bridge") or N.across(A, B, "beam")
    return N


def report(N):
    """Reachability of the roofs from each other, and what is still cut off."""
    from collections import Counter
    c = Counter(N.find(r.i) for r in N.R); kinds = Counter(l["kind"] for l in N.links); jumps = 0
    for n, A in enumerate(N.R):
        for B in N.R[:n]:
            q = relation(A, B)
            if q and q[0] > 200:
                hi, lo = (A, B) if A.z >= B.z else (B, A); drop = hi.z + hi.par - lo.z - lo.par
                if q[0] < reach(drop) and hi.z - lo.z < 850: jumps += 1
    return dict(roofs=len(N.R), islands=len(c), biggest=c.most_common(1)[0][1], links=dict(kinds), jumps=jumps, cut_off=[(r.b["kind"], r.F) for r in N.R if c[N.find(r.i)] < 4])


# ------------------------------------------------------------------------------------------------ the four quarters
def wipe(L, x0, y0, x1, y1, z=300.0, keep=("Under", "Roof", "Build", "Fire", "Ground", "Land", "Exit")):
    """Takes loose things (and the light of a stall) out of a world rectangle."""
    x0, x1, y0, y1 = min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1); hit = lambda q: x0 < q["x"] < x1 and y0 < q["y"] < y1 and q["z"] < z
    L.items = [i for i in L.items if not (hit(i) and not i["folder"].startswith(keep))]; L.neon = [n for n in L.neon if not hit(n)]


def swap(L, FC, k, mesh, floors, kind, zones=()):
    """An ordinary house of this quarter gives way to another one of the same plot (10 x 11 m)."""
    if not hasattr(L, "swapped"): L.swapped = []
    c = [b for b in L.buildings if b["kind"] == "shell" and 1000 <= b["w"] <= 1200 and b["w"] % 100 == 0 and "Walkup" not in b["mesh"] and max(abs(b["x"]), abs(b["y"])) < 9850 and b.get("k") == k and "Edge" not in b.get("folder", "")]
    if not c: return None
    b = min(c, key=lambda b: (min([9e9] + [math.dist((b["x"], b["y"]), q) for q in L.swapped]) < 3000, b["mesh"][-1] in "LR", b["Y"] not in (30, 38), abs(b["X0"] - 78)))
    it = next(i for i in L.items if i["x"] == b["x"] and i["y"] == b["y"] and i["mesh"].endswith(b["mesh"])); mesh += "%d" % b["w"]; it["mesh"] = "SM_CT_" + mesh; b.update(mesh=mesh, floors=floors, kind=kind); L.swapped.append((b["x"], b["y"]))
    p = [FC.local_to_world(b, u, v) for u in (-60, b["w"] + 40) for v in (-420, b["d"])]; x0, x1, y0, y1 = min(q[0] for q in p), max(q[0] for q in p), min(q[1] for q in p), max(q[1] for q in p); inside = lambda i: x0 < i["x"] < x1 and y0 < i["y"] < y1
    L.items = [i for i in L.items if not (inside(i) and i["folder"] in ("Neon", "Street", "Market"))]; L.neon = [n for n in L.neon if not inside(n)]
    for f, pop in enumerate(zones):
        if pop: x, y = FC.local_to_world(b, 380, 550); L.zones.append(dict(area="Industrial", x=x, y=y, z=PAVE + f * FLOOR_H + 120, yaw=b["yaw"], ex=300, ey=420, pop=pop, max=pop + 1))
    return b


def replaced(L, FC):
    """Before the roofs are joined: the unfinished house of the works, the fallen ones of the fire and the quarantine."""
    swap(L, FC, 1, "Frame", 5, "frame", (1, 2, 1, 2, 0)); swap(L, FC, 3, "Ruin", 3, "ruin", (0, 1, 1)); swap(L, FC, 3, "Ruin", 3, "ruin", (0, 1, 1)); swap(L, FC, 2, "Ruin", 3, "ruin", (0, 1, 1))


def underpass(L, FC, quarter):
    """Under the X = 99 street of every quarter, from the ring road to the back street: the quiet way past the neon street, or a trap."""
    cut = []
    for k in range(4):
        Q = quarter(L, k); Q.put("Subway", 99, 5.5, 0, 0, folder="Underground", tags=("NoParkour",)); at = lambda x, y: Q.w(99 + x / 100, 5.5 + y / 100)
        for (a, b, c, d) in holes(): p, q = at(a, b), at(c, d); cut.append((min(p[0], q[0]), min(p[1], q[1]), max(p[0], q[0]), max(p[1], q[1]))); wipe(L, *at(a - 190, b - 230), *at(c + 190, d + 230))
        x, y = at(75, 2802); L.ladders.append((x, y, TUBE, (90 * k + 180) % 360, -TUBE + 3))
        for ly, c in ((900, (150, 215, 205)), (1700, (150, 215, 205)), (2500, (255, 70, 46)), (3400, (150, 215, 205)), (4150, (150, 215, 205))): x, y = at(0, ly); L.neon.append(dict(x=x, y=y, z=-105, rgb=c, big=ly == 2500, under=True))
        rnd = random.Random(60 + k)
        for i in range(16): Q.put(rnd.choice(("TrashBag", "Carton", "PlasticCrate", "CrateC", "TrashCan", "Bench")), 99 + rnd.choice((-1, 1)) * (rnd.uniform(1.5, 1.8) if i % 2 else rnd.uniform(4.6, 5.8)), 5.5 + (rnd.uniform(8, 42) if i % 2 else rnd.uniform(21.5, 28)), TUBE, rnd.uniform(0, 360), folder="Underground")
        for X, Y, m, yaw in ((-4.6, 22.6, "Bed", 0), (-4.6, 25, "Bed", 4), (4.7, 22.8, "Bed", 90), (4.8, 27.6, "Desk", 0)): Q.put(m, 99 + X, 5.5 + Y, TUBE, yaw, folder="Underground")
        for ly, ex, ey, pop in ((1300, 1.6, 6, 1 + (k > 0)), (2500, 5, 3.6, 2 + (k > 1)), (3700, 1.6, 6, 1 + (k == 3))): x, y = at(0, ly); L.zones.append(dict(area="Alley", x=x, y=y, z=TUBE + 100, yaw=90 * k, ex=ex * 100, ey=ey * 100, pop=pop, max=pop + 1))
    L.cut = cut


def scaffolds(L, FC, N, k, n):
    """Hand over hand up a front: the fast and naked way up."""
    done = []
    for r in sorted((r for r in N.R if r.b.get("k") == k and r.F in (3, 4, 5) and r.b["kind"] in ("shell", "house", "frame") and "Walkup" not in r.b["mesh"]), key=lambda r: (r.b["kind"] != "frame", -r.F, r.i)):
        if len(done) >= n: break
        b = r.b; best = None
        for u in range(330, int(b["w"]) - 320, 40):
            p = [FC.local_to_world(b, a, v) for a in (u - 340, u + 340) for v in (-170, -1)]; rc = min(q[0] for q in p), min(q[1] for q in p), max(q[0] for q in p), max(q[1] for q in p)
            top = [FC.local_to_world(b, a, v) for a in (u - 320, u + 320) for v in (30, 140)]
            out = N.facade(r, rc, PAVE + 235, r.z + r.par + 200)
            if out <= 45 and r.clear(min(q[0] for q in top), min(q[1] for q in top), max(q[0] for q in top), max(q[1] for q in top)) and (b["kind"] != "house" or abs(u - b["w"] / 2) > 370 or True): best = (out, u) if best is None or out < best[0] else best
        x, y = FC.local_to_world(b, b["w"] / 2, -100)
        if best is None or any(math.dist((x, y), q) < 2500 for q in done): continue
        out, u = best; x0, y0 = FC.local_to_world(b, u, -out); p = [FC.local_to_world(b, a, v) for a in (u - 420, u + 420) for v in (-520, 0)]
        L.items = [i for i in L.items if not (i["folder"] in ("Neon", "Street", "Market", "Lamps", "Overhead") and min(q[0] for q in p) < i["x"] < max(q[0] for q in p) and min(q[1] for q in p) < i["y"] < max(q[1] for q in p))]
        L.put("Scaffold%d" % round(b["floors"] * FLOOR_H + r.par), x0, y0, PAVE, b["yaw"], folder="RoofRoutes", tags=("Climbable",)); done.append((x, y))
    return done


def tower(L, FC, N, Q):
    """The crane of the works: a landmark over the whole town, and the way from the street straight onto the highest roof."""
    best = None
    for X, Y in ((57, 66), (99, 66.5), (57, 45), (99, 45)):
        bx, by = Q.w(X, Y)
        for r in N.R:
            if r.F < 5: continue
            for fx in (.25, .5, .75):
                for fy in (.3, .5, .7):
                    x, y = r.r[0] + (r.r[2] - r.r[0]) * fx, r.r[1] + (r.r[3] - r.r[1]) * fy; J = math.dist((bx, by), (x, y))
                    if not 1300 < J < 3400 or not r.clear(x - 150, y - 150, x + 150, y + 150): continue
                    over = max(o.z + (330 if o.b["kind"] == "house" else 300) for o in N.R if any(o.r[0] - 80 < bx + (x - bx) * t / 40 < o.r[2] + 80 and o.r[1] - 80 < by + (y - by) * t / 40 < o.r[3] + 80 for t in range(41))); drop = over - r.z
                    if drop > 640: continue
                    s = r.F * 100 - drop * .3 + J * .02
                    if best is None or s > best[0]: best = (s, X, Y, bx, by, x, y, J, over, r)
    if not best: return None
    _s, X, Y, bx, by, x, y, J, H, r = best; yaw = math.degrees(math.atan2(y - by, x - bx)) % 360; wipe(L, bx - 330, by - 330, bx + 330, by + 330)
    L.put("Crane%d_%d" % (round(H), round(J)), bx, by, 0, yaw, folder="Landmarks", tags=("Climbable",)); a = math.radians(yaw); L.ladders.append((bx + 75 * math.sin(a), by - 75 * math.cos(a), 46.0, (yaw + 90) % 360, H - 46)); r.boxes.append((*[v - 150 for v in r.local(x, y)], *[v + 150 for v in r.local(x, y)]))
    L.neon.append(dict(x=bx, y=by, z=H + 560, rgb=(255, 40, 30), big=True)); return dict(base=(X, Y), height=H, jib=J, drop=H - r.z, floors=r.F)


def districts(L, FC, N, quarter):
    info = {}
    for k, name in enumerate(THEMES):
        Q = quarter(L, k); rnd = random.Random(700 + k); put = Q.put
        def lamp(X, Y, warm=False, z=430, flick=False): x, y = Q.w(X, Y); L.lamps.append(dict(x=x, y=y, z=z, kind="post", flicker=flick, warm=warm))
        def fire(X, Y, z=0.0): x, y = Q.w(X, Y); L.put("FireBarrel", x, y, z, 0, folder="Street"); L.fires.append((x, y, z + 95.0))
        def block(X, Y, yaw, mesh, half): a, b = Q.w(X - (half if yaw % 180 == 0 else 1.6), Y - (1.6 if yaw % 180 == 0 else half)), Q.w(X + (half if yaw % 180 == 0 else 1.6), Y + (1.6 if yaw % 180 == 0 else half)); wipe(L, *a, *b); put(mesh, X, Y, 0, yaw, folder="Barricades", tags=("Climbable",))
        mine = lambda i: (lambda v: v[1] > 3000 and -11000 < v[0] < 3000)(FC.rot(i["x"], i["y"], (4 - k) % 4))
        if name != "market": L.items = [i for i in L.items if not (mine(i) and "Stall" in i["mesh"] and (name != "works" or rnd.random() < .6))]
        info[name] = dict(scaffolds=len(scaffolds(L, FC, N, k, {"market": 1, "works": 4, "quarantine": 1, "fire": 1}[name])))
        if name == "market":                                   # full of stalls; one runs over their roofs
            for X in (22.5, 30.5, 38.5, 46.5, 67, 75, 83, 91, 109, 117, 125, 133):
                wipe(L, *Q.w(X - 3.2, 32.4), *Q.w(X + 3.2, 36.6), 200); put("MarketRoof", X, 34.5, 0, 0, folder="Market", tags=("Climbable",))
                put("Stall%d" % rnd.randrange(4), X - 1.2, 35.4, 0, rnd.uniform(-4, 4), folder="Market"); put(rnd.choice(("CrateB", "CrateA", "Table")), X + 2.2, 33.6, 0, rnd.uniform(0, 360), folder="Market"); x, y = Q.w(X, 35.6); L.neon.append(dict(x=x, y=y, z=205, rgb=(255, 150, 70), big=False))
            for X, Y in ((26.4, 34.8), (71, 35), (113, 34.9)): put("CrateB", X, Y, 0, 8, folder="Market"); put("CrateB", X + .1, Y, 70, 24, folder="Market")
            block(57, 47, 0, "BarricadeB", 3)
        if name == "works":
            info[name]["crane"] = tower(L, FC, N, Q)
            for X, Y, yaw in ((30, 34, 4), (37.2, 32.4, 5), (110, 33.2, -6), (128, 35.6, -4)): wipe(L, *Q.w(X - 2.9, Y - 2.9), *Q.w(X + 2.9, Y + 2.9), 200); put("Pipe", X, Y, 0, yaw, folder="Works", tags=("Climbable",))
            for X, Y, z, yaw in ((74, 35.8, 0, 2), (74.3, 35.7, 259, -5), (81, 35.6, 0, 1), (44, 65.6, 0, 1)): wipe(L, *Q.w(X - 3.3, Y - 1.5), *Q.w(X + 3.3, Y + 1.5), 200) if not z else None; put("Container", X, Y, z, yaw, folder="Works", tint=rnd.randrange(8), tags=("Climbable",))
            for X, Y in ((25, 36.6), (41, 32), (68, 32.4), (87, 35.8), (118, 36), (134, 34), (47, 65), (104, 65)): put(rnd.choice(("Cement", "Cement", "HandTruck")), X, Y, 0, rnd.uniform(0, 360), folder="Works"); put("BarrierB", X + 1.8, Y, 0, rnd.uniform(0, 180), folder="Works")
            block(48.5, 34, 90, "BarricadeA", 4); block(99, 60.5, 180, "BarricadeB", 3)
            for X, Y in ((33, 32), (78, 33.5), (122, 34)): lamp(X, Y, False, 700)
        if name == "quarantine":                               # the evacuation that did not work out
            for X, Y, yaw in ((27, 34, 0), (36, 34.2, 3), (76, 34, -2), (87, 34.1, 2)):
                wipe(L, *Q.w(X - 3.2, Y - 2.4), *Q.w(X + 3.2, Y + 2.4), 440); put("Tent", X, Y, 0, yaw, folder="Quarantine", tags=("Climbable",)); lamp(X, Y, False, 262, rnd.random() < .5)
                for i in range(3): put("Bed", X - 1.9 + i * 1.9, Y + .72, 2, 90 + rnd.uniform(-8, 8), folder="Quarantine")
                put("Desk", X + 1.2, Y - 1.2, 2, 0, folder="Quarantine"); put("Carton", X - 1.6, Y - 1.2, 2, 20, folder="Quarantine")
            wipe(L, *Q.w(104, 30), *Q.w(116, 38), 300); put("Bus", 110, 34.2, 0, 27, folder="Quarantine", tags=("Climbable",)); put("Car", 103.6, 32.2, 0, 70, folder="Quarantine", tint=2, tags=("Climbable",))
            for X in (43.2, 45.4): 
                for i in range(3): put(("Barrier", "BarrierB")[i % 2], X, 31.6 + i * 2.0 + (X > 44) * 1.0, 0, 90 + rnd.uniform(-6, 6), folder="Quarantine")
            block(93.8, 34, 90, "BarricadeA", 4); block(57, 20, 0, "BarricadeB", 3)
            for X, Y in ((44.3, 31), (44.3, 37), (100, 31), (118, 37)): lamp(X, Y, False, 620)
        if name == "fire":                                     # no power, only what still burns
            dead = ("Lanterns", "Bulbs"); L.items = [i for i in L.items if not (mine(i) and (i["mesh"].replace("SM_CT_", "").startswith(dead) or i["folder"] == "Neon" and rnd.random() < .8))]
            signs = [(i["x"], i["y"]) for i in L.items if i["folder"] == "Neon"]; L.neon = [n for n in L.neon if n.get("under") or not mine(n) or any(math.dist((n["x"], n["y"]), s) < 330 for s in signs)]
            L.lamps = [l for i, l in enumerate(L.lamps) if not (mine(l) and i % 3)]
            for X, Y in ((24, 35), (39, 32.6), (50.5, 36), (70, 33), (88, 35.6), (104.5, 34), (121, 32.4), (134, 35.8), (57.6, 14), (57, 52), (30, 65.6), (108, 65.4), (15.5, 44)): fire(X, Y)
            for X, Y, yaw in ((31, 34.6, 40), (66, 36, 110), (84, 32.6, 20), (112, 35.4, 75), (129, 33, 130), (15.4, 32, 60), (74, 66, 15)): put("RubblePile", X, Y, 0, yaw, folder="Fire", tags=("Climbable",))
            for X, Y, yaw in ((45, 33.2, 48), (47.6, 36, 100), (116, 33.6, 140), (99.4, 63.5, 20)): put("Car", X, Y, 0, yaw, folder="Fire", tint=7, tags=("Climbable",))
            block(62.5, 34, 90, "BarricadeA", 4); block(57, 58, 0, "BarricadeB", 3)
        # people who lived on the roofs, with a light one sees from the next roof; and who is left up there
        roofs_ = [r for r in N.R if r.b.get("k") == k and r.b["kind"] in ("shell", "house") and r.F >= 4]; rnd.shuffle(roofs_); camps, dead_ = 0, 0
        for r in roofs_:
            spot = next(((x, y) for x in range(int(r.r[0]) + 220, int(r.r[2]) - 219, 60) for y in range(int(r.r[1]) + 220, int(r.r[3]) - 219, 60) if r.clear(x - 190, y - 190, x + 190, y + 190)), None)
            if spot and camps < 3:
                camps += 1; L.put("RoofCamp", *spot, r.z, rnd.choice((0, 90, 180, 270)), folder="RoofCamps"); u, v = r.local(*spot); r.boxes.append((u - 190, v - 190, u + 190, v + 190)); L.neon.append(dict(x=spot[0], y=spot[1], z=r.z + 110, rgb=(255, 150, 70), big=True))
            elif dead_ < 2 + k: dead_ += 1; L.zones.append(dict(area="Rooftop", x=(r.r[0] + r.r[2]) / 2, y=(r.r[1] + r.r[3]) / 2, z=r.z + 120, yaw=0, ex=(r.r[2] - r.r[0]) / 2 - 120, ey=(r.r[3] - r.r[1]) / 2 - 120, pop=1 + (k > 1), max=2))
        info[name].update(camps=camps, roof_zones=dead_)
    return info


def way_back(L, FC, meshof):
    """Who leaps onto the houses that close the town gets down again: one ladder to the street per side."""
    class W: pass
    n = 0; w = W(); w.meshof = meshof
    for k in range(4):
        for side in ("S", "E"):
            for b in sorted((b for b in L.buildings if b.get("k") == k and b["Y"] == (69 if side == "S" else 11) and b["facing"] == side and b["kind"] == "shell"), key=lambda b: b["floors"]):
                r = Roof(b, 0, FC); r.par = 90; got = False
                for u in range(90, int(b["w"]) - 80, 30):
                    p = [FC.local_to_world(b, a, v) for a in (u - 50, u + 50) for v in (-125, -1)]; out = Net.facade(w, r, (min(q[0] for q in p), min(q[1] for q in p), max(q[0] for q in p), max(q[1] for q in p)), PAVE, r.z + 150)
                    if out <= 40: x, y = FC.local_to_world(b, u, -out); L.ladders.append((x, y, PAVE, (b["yaw"] + 90) % 360, r.z + 94 - PAVE)); L.items = [i for i in L.items if not (i["folder"] in ("Neon", "Street") and math.dist((i["x"], i["y"]), (x, y)) < 260)]; got = True; n += 1; break
                if got: break
    return n


def apply(L, FC, quarter, meshof):
    """Everything of this file, in order. Leaves the bookkeeping in L.routes."""
    replaced(L, FC); L.up = FC.roofs(L, lambda n: meshof(n.replace("SM_CT_", ""))); N = roofs(L, FC, meshof); underpass(L, FC, quarter); d = districts(L, FC, N, quarter); back = way_back(L, FC, meshof)
    L.net = N; import tidy, layout                               # noqa: E401 (needs the finished plan)
    f = layout.all_meshes(L); L.routes = dict(report(N), districts=d, back=back, tidy=tidy.run(L, f))
