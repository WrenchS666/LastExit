"""
LAST EXIT - furniture for the flats, modelled here: make(name, rnd) -> Mesh in cm, centred, standing on 0, back to -y, front to +y (or None).
The names are the ones interior.py asks for.
"""
import math
import random

from interior import bevel, loft
from kit import Mesh

CLOTHS = ("LinenBlue", "LinenRed", "LinenGrey", "CurtainB")


def cushion(m, x0, y0, z0, x1, y1, z1, slot, puff=5.0, n=8, k=5):
    """Upholstery: a box with a full, soft top and round edges."""
    X = lambda i: x0 + (x1 - x0) * i / n; Y = lambda j: y0 + (y1 - y0) * j / k
    def top(i, j): u, v = 2 * i / n - 1, 2 * j / k - 1; return z1 + puff * (1 - abs(u) ** 5) * (1 - abs(v) ** 5) - puff * .9 * (max(abs(u), abs(v)) ** 14)
    for i in range(n):
        for j in range(k): m.poly([(X(i), Y(j), top(i, j)), (X(i + 1), Y(j), top(i + 1, j)), (X(i + 1), Y(j + 1), top(i + 1, j + 1)), (X(i), Y(j + 1), top(i, j + 1))], slot)
        m.poly([(X(i), y0, z0), (X(i + 1), y0, z0), (X(i + 1), y0, top(i + 1, 0)), (X(i), y0, top(i, 0))], slot); m.poly([(X(i + 1), y1, z0), (X(i), y1, z0), (X(i), y1, top(i, k)), (X(i + 1), y1, top(i + 1, k))], slot)
    for j in range(k): m.poly([(x0, Y(j + 1), z0), (x0, Y(j), z0), (x0, Y(j), top(0, j)), (x0, Y(j + 1), top(0, j + 1))], slot); m.poly([(x1, Y(j), z0), (x1, Y(j + 1), z0), (x1, Y(j + 1), top(n, j + 1)), (x1, Y(j), top(n, j))], slot)


def leg(m, x, y, h, r=2.6, slot="DarkWood", lean=(0, 0)):
    ring = lambda z, q, dx, dy: [(x + dx + q * math.cos(t), y + dy + q * math.sin(t), z) for t in (i * math.pi / 4 for i in range(8))]
    loft(m, [ring(0, r * .7, *lean), ring(h * .5, r * .95, lean[0] * .5, lean[1] * .5), ring(h, r * 1.15, 0, 0)], slot, True, False)


def sofa(rnd, w=196, seats=3):
    m, c = Mesh(), rnd.choice(CLOTHS); d = 88
    bevel(m, -w / 2 + 14, -d / 2 + 12, 14, w / 2 - 14, d / 2 - 6, 30, c, 2); a, b = -w / 2 + 18, w / 2 - 18; s = (b - a) / seats
    for i in range(seats): sag = rnd.uniform(-2, 1); cushion(m, a + i * s + .4, -d / 2 + 26, 30, a + (i + 1) * s - .4, d / 2 - rnd.uniform(1, 4), 43 + sag, c, 5)
    for i in range(seats):                                     # back cushions lean on the back
        g = Mesh(); cushion(g, -s / 2 + .5, -24, 0, s / 2 - .5, 24, 13, c, 5, 6, 6); x = a + (i + .5) * s; t = math.radians(74 + rnd.uniform(-4, 3)); q = lambda v: (x + v[0], -d / 2 + 24 - v[2] * math.sin(t) * -1 - (v[1] + 24) * math.cos(t), 43 + (v[1] + 24) * math.sin(t) + v[2] * math.cos(t))
        m.polys += [([q(v) for v in vs][::-1] if False else [q(v) for v in vs], sl, uv) for vs, sl, uv in g.polys]
    bevel(m, -w / 2 + 8, -d / 2, 12, w / 2 - 8, -d / 2 + 18, 82, c, 4)
    for e in (-1, 1):                                          # rolled arms
        x = e * (w / 2 - 9); bevel(m, x - 8, -d / 2 + 2, 12, x + 8, d / 2 - 3, 54, c, 2); n = 12; R = 10.5; ring = lambda y: [(x + R * math.cos(t), y, 55 + R * math.sin(t)) for t in (i * 2 * math.pi / n for i in range(n))]; A, B = ring(-d / 2 + 2), ring(d / 2 - 2)
        for i in range(n): j = (i + 1) % n; m.poly([A[j], A[i], B[i], B[j]][::-1], c)
        m.poly(B[::-1], c); m.poly(A, c)
        for y in (-d / 2 + 10, d / 2 - 12): leg(m, x, y, 13)
    return m


def table(w, d, h, slot="KitchenWood", round_legs=False, shelf=False):
    m = Mesh(); bevel(m, -w / 2, -d / 2, h - 3.4, w / 2, d / 2, h, slot, 1, False, True)
    for y in (-d / 2 + 6, d / 2 - 8): m.box(-w / 2 + 8, y, h - 13, w / 2 - 8, y + 2, h - 3.4, slot, False)
    for x in (-w / 2 + 6, w / 2 - 8): m.box(x, -d / 2 + 8, h - 13, x + 2, d / 2 - 8, h - 3.4, slot, False)
    for i in (-1, 1):
        for j in (-1, 1): x, y = i * (w / 2 - 7), j * (d / 2 - 7); leg(m, x, y, h - 3.4, 3.2, slot, (i * 2, j * 2)) if round_legs else bevel(m, x - 3, y - 3, 0, x + 3, y + 3, h - 3.4, slot, .7)
    if shelf: bevel(m, -w / 2 + 6, -d / 2 + 6, h * .32, w / 2 - 6, d / 2 - 6, h * .32 + 2, slot, .5, False, True)
    return m


def chair(slot="KitchenWood", seat="KitchenWood"):
    m = Mesh(); cushion(m, -21, -20, 42.6, 21, 21, 45.4, seat, 1.6 if seat == slot else 4, 6, 4); m.poly([(-21, 21, 42.6), (21, 21, 42.6), (21, -20, 42.6), (-21, -20, 42.6)], slot)
    for x in (-18, 18): leg(m, x, 18, 43, 2, slot, (0, 2)); m.beam((x, -19, 43), (x, -23, 0), 3.4, 3.4, slot, False); m.beam((x, -18.5, 43), (x * .97, -27, 91), 3.4, 3, slot, False); m.beam((x, 17, 20), (x, -20, 20), 2, 2.4, slot, False)
    for z, h in ((90, 9), (74, 5), (60, 5)): y = -18.5 - 8.5 * (z - 43) / 48; m.box(-18, y - 1, z - h, 18, y + 1, z, slot, False)
    m.box(-18, 16, 24, 18, 18, 27, slot, False); return m


def cabinet(rnd, w=120, h=78, d=42, doors=2, drawers=1, slot="DarkWood", legs=9):
    m = Mesh(); bevel(m, -w / 2, -d / 2, legs, w / 2, d / 2 - 2, h - 2.4, slot, .6, False, True); bevel(m, -w / 2 - 1.6, -d / 2, h - 2.4, w / 2 + 1.6, d / 2 + 1, h, slot, .7, False, True); y = d / 2 - 2; top = h - 4
    for i in (-1, 1):
        for j in (-1, 1): leg(m, i * (w / 2 - 5), j * (d / 2 - 7), legs, 2.4, slot)
    dh = 16 if drawers else 0; k = max(doors, 1)
    for i in range(k):
        x0, x1 = -w / 2 + 2 + (w - 4) * i / k + .5, -w / 2 + 2 + (w - 4) * (i + 1) / k - .5
        if drawers: o = rnd.choice((0, 0, 0, 7)); bevel(m, x0, y - .4, top - dh, x1, y + 1.8 + o, top, slot, .5, False, True); m.cyl((x0 + x1) / 2, y + 3 + o, top - dh / 2 - 1.2, top - dh / 2 + 1.2, 1.3, "Brass", 8)
        if doors: bevel(m, x0, y - .4, legs + 2, x1, y + 1.8, top - dh - 1, slot, .5, False, True); bevel(m, x0 + 5, y + 1.6, legs + 8, x1 - 5, y + 2.6, top - dh - 7, slot, .8, False, True); m.cyl(x1 - 3 if i % 2 == 0 else x0 + 3, y + 3, (legs + top - dh) / 2 - 1.4, (legs + top - dh) / 2 + 1.4, 1.2, "Brass", 8)
    return m


def drawers(rnd, w=84, h=98, d=46, n=4, slot="KitchenWood"):
    m = Mesh(); bevel(m, -w / 2, -d / 2, 6, w / 2, d / 2 - 2, h, slot, .7, False, True); y = d / 2 - 2; s = (h - 12) / n; m.box(-w / 2 + 3, -d / 2 + 3, 0, w / 2 - 3, d / 2 - 6, 6, slot, False)
    for i in range(n):
        o = rnd.choice((0, 0, 0, 6, 14)); z = 9 + i * s; bevel(m, -w / 2 + 2, y - .5, z, w / 2 - 2, y + 1.8 + o, z + s - 1.6, slot, .5, False, True)
        for x in (-w * .26, w * .26): m.cyl(x, y + 3 + o, z + s * .5 - 1.3, z + s * .5 + 1.3, 1.4, "Brass", 8)
    return m


def shelf(rnd, w=92, h=186, d=28, n=5, slot="DarkWood"):
    """Bookcase with what is left of the books."""
    m = Mesh(); 
    for x in (-w / 2, w / 2 - 2.2): bevel(m, x, -d / 2, 0, x + 2.2, d / 2, h, slot, .4)
    m.box(-w / 2, -d / 2, 0, w / 2, -d / 2 + 1, h, slot, False); bevel(m, -w / 2 - 1, -d / 2, h - 1, w / 2 + 1, d / 2 + 1, h + 1.6, slot, .5, False, True)
    for i in range(n):
        z = 5 + i * (h - 8) / n; m.box(-w / 2 + 2, -d / 2 + 1, z, w / 2 - 2, d / 2 - .6, z + 2, slot, False); x = -w / 2 + 3
        while x < w / 2 - 12:
            if rnd.random() < .16: x += rnd.uniform(6, 22); continue
            t, bh, bd = rnd.uniform(2, 5), rnd.uniform(18, 27), rnd.uniform(13, 19); bh = min(bh, (h - 8) / n - 5); s = rnd.choice(("LinenRed", "LinenBlue", "CurtainB", "DoorWood", "Paper", "CurtainA", "Dark", "DarkWood")); bevel(m, x, -d / 2 + 2, z + 2, x + t, -d / 2 + 2 + bd, z + 2 + bh, s, .35); x += t + .3
    return m


def tv(rnd):
    """Tube set of the nineties."""
    m = Mesh(); w, h, d = 58, 48, 20; bevel(m, -w / 2, 0, 0, w / 2, d, h, "Dark", 2.4, False, True); a = [(-w / 2 + 2, 0, 4), (w / 2 - 2, 0, 4), (w / 2 - 2, 0, h - 3), (-w / 2 + 2, 0, h - 3)]; b = [(-17, -24, 8), (17, -24, 8), (17, -24, 32), (-17, -24, 32)]
    for i in range(4): j = (i + 1) % 4; m.poly([a[i], a[j], b[j], b[i]], "Dark")
    m.poly(b, "Dark"); X = lambda i: -w / 2 + 5 + (w - 10) * i / 8; Z = lambda j: 11 + (h - 16) * j / 6; f = lambda i, j: (X(i), d - .2 + 2.6 * (1 - (i / 4 - 1) ** 4) * (1 - (j / 3 - 1) ** 4), Z(j))
    for i in range(8):
        for j in range(6): m.poly([f(i + 1, j), f(i, j), f(i, j + 1), f(i + 1, j + 1)], "Glass")
    for i in range(4): m.box(6 + i * 5, d, 4, 9 + i * 5, d + .8, 6.5, "Chrome", False)
    return m


def frame(w=46, h=58, slot="DarkWood", pic="Paper", b=5):
    """On the wall: z is the middle."""
    m = Mesh()
    for q in ((-w / 2, -h / 2, w / 2, -h / 2 + b), (-w / 2, h / 2 - b, w / 2, h / 2), (-w / 2, -h / 2 + b, -w / 2 + b, h / 2 - b), (w / 2 - b, -h / 2 + b, w / 2, h / 2 - b)): bevel(m, q[0], 0, q[1], q[2], 3, q[3], slot, .9, False, True)
    m.poly([(w / 2 - b, .9, -h / 2 + b), (-w / 2 + b, .9, -h / 2 + b), (-w / 2 + b, .9, h / 2 - b), (w / 2 - b, .9, h / 2 - b)], pic, [(1, 0), (0, 0), (0, 1), (1, 1)]); return m


def plant(rnd):
    """Dead long ago: pot, dry stalks."""
    m = Mesh(); R = lambda r, z: [(r * math.cos(t), r * math.sin(t), z) for t in (i * math.pi / 7 for i in range(14))]
    loft(m, [R(10, 0), R(14, 24), R(15.5, 24), R(15.5, 29), R(13.5, 29), R(13, 25)], "Brick", True, True)
    for _ in range(16):
        a, l, h = rnd.uniform(0, 6.283), rnd.uniform(10, 38), rnd.uniform(20, 62); m.tube([(3 * math.cos(a), 3 * math.sin(a), 24), (l * .45 * math.cos(a), l * .45 * math.sin(a), 24 + h), (l * math.cos(a), l * math.sin(a), 24 + h * rnd.uniform(.4, .8))], .5, "LogBark", 4)
    return m


def lamp(rnd):
    m = Mesh(); R = lambda r, z: [(r * math.cos(t), r * math.sin(t), z) for t in (i * math.pi / 8 for i in range(16))]
    loft(m, [R(8, 0), R(8, 1.5), R(2, 3), R(4.5, 10), R(5, 14), R(1.2, 21), R(1.2, 27)], "Ceramic", True); a, b = R(14, 24), R(8.5, 42)
    for i in range(16): j = (i + 1) % 16; m.poly([a[i], a[j], b[j], b[i]], "LinenGrey"); m.poly([a[j], a[i], b[i], b[j]], "LinenGrey")
    return m


def stuff(rnd, kind):
    m = Mesh(); R = lambda r, z, x=0, y=0: [(x + r * math.cos(t), y + r * math.sin(t), z) for t in (i * math.pi / 7 for i in range(14))]
    if kind == "tea":
        for x, y in ((-14, 6), (12, -9), (18, 13)): loft(m, [R(3, 0, x, y), R(7.5, 1.2, x, y), R(7.5, 1.6, x, y), R(3, .8, x, y)], "Ceramic", True, True); loft(m, [R(2, 1, x, y), R(3.6, 4, x, y), R(3.9, 7, x, y), R(3.4, 7, x, y), R(2.6, 3, x, y)], "Ceramic", False, True)
        loft(m, [R(6, 0, 0, 4), R(8.6, 5, 0, 4), R(7.6, 11, 0, 4), R(4.2, 13, 0, 4), R(1.2, 14, 0, 4), R(1.4, 15.6, 0, 4)], "Enamel", True, True); m.tube([(7, 4, 5), (12, 4, 9), (14, 4, 12)], 1.3, "Enamel", 7)
    elif kind == "bottle": loft(m, [R(4, 0), R(4.4, 3), R(4.4, 15), R(1.6, 20), R(1.8, 23)], "WhitePlastic", True, True)
    elif kind == "clock": bevel(m, -7, -3.5, 0, 7, 3.5, 9, "WhitePlastic", 1); m.poly([(5.6, 3.7, 1.8), (-5.6, 3.7, 1.8), (-5.6, 3.7, 7.6), (5.6, 3.7, 7.6)], "Glass")
    elif kind == "radio":
        bevel(m, -21, -6, 0, 21, 6, 22, "Dark", 1.6); m.tube([(-17, 0, 21), (-17, 0, 27), (17, 0, 27), (17, 0, 21)], .9, "Chrome", 7)
        for x in (-13, 13): n = 14; p = [(x + 6 * math.cos(-t), 6.4, 8 + 6 * math.sin(-t)) for t in (i * 2 * math.pi / n for i in range(n))]; m.poly(p[::-1], "Steel")
        m.box(-5, 5.8, 10, 5, 6.5, 18, "Steel", False)
    elif kind == "books":
        for i in range(5): t = rnd.uniform(2.6, 4.6); z = i * 4.7; bevel(m, -11 + rnd.uniform(-2, 2), -8, z, 11 + rnd.uniform(-2, 2), 8 + rnd.uniform(-2, 2), z + 4.6, rnd.choice(("LinenRed", "LinenBlue", "DoorWood", "CurtainB")), .4)
    elif kind == "pillow": cushion(m, -21, -9, 0, 21, 9, 30, rnd.choice(CLOTHS), 6, 6, 4)
    elif kind == "broom": m.beam((0, 0, 0), (0, -8, 134), 2.6, 2.6, "KitchenWood", False); m.box(-15, -4, 0, 15, 4, 10, "DoorWood", False)
    elif kind == "pot":
        loft(m, [R(9, 0), R(10.5, 1.5), R(10.5, 12), R(11.2, 12.4), R(9.8, 12.4), R(9.8, 3)], "Enamel", True, True)
        for e in (-1, 1): m.tube([(e * 10, -3, 9.5), (e * 14, -3, 10), (e * 14, 3, 10), (e * 10, 3, 9.5)], .8, "Dark", 6)
    elif kind == "plunger": loft(m, [R(7, 0), R(6.4, 5), R(2, 9), R(1.4, 10), R(1.4, 52)], "Brick", True, True)
    return m


def stove():
    """White enamel cooker: four plates, oven door with a window, knobs."""
    m = Mesh(); w, d, h = 60, 60, 86; bevel(m, -w / 2, -d / 2, 5, w / 2, d / 2 - 3, h, "Enamel", 1, False, True); m.box(-w / 2 + 3, -d / 2 + 3, 0, w / 2 - 3, d / 2 - 8, 5, "Dark", False); y = d / 2 - 3
    bevel(m, -w / 2 + 1, y - .5, 16, w / 2 - 1, y + 2.4, 68, "Enamel", 1, False, True); m.poly([(20, y + 2.6, 28), (-20, y + 2.6, 28), (-20, y + 2.6, 56), (20, y + 2.6, 56)], "Glass"); m.tube([(-22, y + 2, 63), (-22, y + 6, 63), (22, y + 6, 63), (22, y + 2, 63)], 1, "Chrome", 8)
    for i in range(5): x = -22 + i * 11; m.box(x - 2.2, y, 74, x + 2.2, y + 3, 79, "Dark", False)
    for x, yy, r in ((-14, -14, 9), (14, -14, 7.5), (-14, 12, 7.5), (14, 12, 9)): m.cyl(x, yy, h, h + 1.4, r, "Dark", 18); m.cyl(x, yy, h, h + .6, r + 1.4, "Chrome", 18)
    bevel(m, -w / 2, -d / 2, h, w / 2, -d / 2 + 2, h + 12, "Enamel", .7); return m


def clock(rnd):
    m = Mesh(); bevel(m, -24, -13, 0, 24, 13, 34, "DarkWood", 1.2); bevel(m, -18, -11, 34, 18, 9, 146, "DarkWood", 1); bevel(m, -23, -13, 146, 23, 12, 192, "DarkWood", 1.2); bevel(m, -26, -14, 192, 26, 15, 198, "DarkWood", 1.5); n = 20
    m.poly([(15 * math.cos(t), 12.4, 169 + 15 * math.sin(t)) for t in (-i * 2 * math.pi / n for i in range(n))][::-1], "Dial"); m.beam((0, 12.8, 169), (6, 12.8, 176), 1, .5, "Dark", False); m.beam((0, 12.8, 169), (-2, 12.8, 181), .7, .5, "Dark", False)
    m.poly([(11, 9.3, 44), (-11, 9.3, 44), (-11, 9.3, 136), (11, 9.3, 136)], "Glass"); return m


def make(n, rnd):
    if n in ("Sofa_01", "sofa_02", "sofa_03"): return sofa(rnd, rnd.choice((176, 196)))
    if n in ("ArmChair_01", "modern_arm_chair_01", "Rockingchair_01"): return sofa(rnd, 92, 1)
    if n in ("CoffeeTable_01", "small_wooden_table_01"): return table(104, 56, 43, "DarkWood", True, True)
    if n in ("dining_table", "WoodenTable_01"): return table(124, 78, 75, "KitchenWood")
    if n in ("side_table_01", "ClassicConsole_01"): return table(78, 34, 78, "DarkWood", True)
    if n in ("SchoolDesk_01", "metal_office_desk", "WoodenTable_02"): m = table(130, 64, 75, "DarkWood"); m.merge(drawers(rnd, 40, 60, 56, 3, "DarkWood"), 40, 0, 0); return m
    if n in ("dining_chair_02", "WoodenChair_01", "painted_wooden_chair_01", "SchoolChair_01"): return chair(rnd.choice(("KitchenWood", "DarkWood")))
    if n == "GreenChair_01": return chair("DarkWood", "CurtainB")
    if n == "Ottoman_01": m = Mesh(); c = rnd.choice(CLOTHS); cushion(m, -28, -24, 8, 28, 24, 38, c, 5); [leg(m, i * 22, j * 18, 9) for i in (-1, 1) for j in (-1, 1)]; return m
    if n in ("modern_wooden_cabinet",): return cabinet(rnd)
    if n == "drawer_cabinet": return cabinet(rnd, 108, 72, 44, 2, 0, "KitchenWood")
    if n == "vintage_cabinet_01": return drawers(rnd)
    if n in ("ClassicNightstand_01", "painted_wooden_nightstand"): return cabinet(rnd, 44, 56, 38, 1, 1, rnd.choice(("DarkWood", "KitchenWood")))
    if n in ("Shelf_01", "wooden_bookshelf_worn"): return shelf(rnd)
    if n == "Television_01": return tv(rnd)
    if n.startswith("hanging_picture_frame"): return frame(*rnd.choice(((46, 58), (34, 42), (60, 44))))
    if n == "fancy_picture_frame_01": return frame(92, 64, "Brass", "Paper", 7)
    if n == "ornate_mirror_01": return frame(56, 78, "Brass", "Mirror", 6)
    if n == "vintage_grandfather_clock_01": return clock(rnd)
    if n == "potted_plant_01": return plant(rnd)
    if n == "desk_lamp_arm_01": return lamp(rnd)
    if n == "electric_stove": return stove()
    k = {"pot_enamel_01": "pot", "all_purpose_cleaner": "bottle", "tea_set_01": "tea", "bleach_bottle": "bottle", "alarm_clock_01": "clock", "cassette_player": "radio", "boombox": "radio", "book_encyclopedia_set_01": "books", "throw_pillows_01": "pillow", "plastic_broom": "broom", "plunger": "plunger"}.get(n)
    return stuff(rnd, k) if k else None


def furnish(m, things, seed):
    """Puts everything into the mesh m; "top": on whatever stands there already."""
    rnd, tops, no = random.Random(seed), [], set()
    for it in things:
        if not it: continue
        n, x, y, z, yaw, solid = it; g = make(n, rnd)
        if g is None: no.add(n); continue
        if z == "top":
            z = next((t for (a, b, r, t) in reversed(tops) if math.hypot(a - x, b - y) < r), None)
            if z is None: continue
        P = [v for p in g.polys for v in p[0]]; lo, hi = [min(v[i] for v in P) for i in range(3)], [max(v[i] for v in P) for i in range(3)]; tops.append((x, y, max(hi[0] - lo[0], hi[1] - lo[1]) * .5, z + (75 if n in ("SchoolDesk_01", "metal_office_desk", "WoodenTable_02") else hi[2])))
        if solid: g.box(lo[0] + 3, lo[1] + 2, 0, hi[0] - 3, hi[1] - 3, hi[2] if hi[2] > 100 or n.startswith(("dining", "Wooden", "Coffee")) else min(hi[2], 82), "Wood", True, False)
        m.merge(g, x, y, z, yaw)
    return no
