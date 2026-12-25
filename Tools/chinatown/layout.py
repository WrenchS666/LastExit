"""
LAST EXIT - Chinatown, a night in the nineties: the plan (pure Python). `python3 layout.py <out_dir>` writes ct_level.json,
ct_height.png (ground and roofs for the rain) and ct_plan.png.

220 x 220 m, closed on all sides by houses. Four quarters laid out like a pinwheel, all with the same distances: a corner
where a team starts, a back street, a neon street 8 m wide with a gate over it, six blocks with a 3 m alley inside, a
landmark with a generator, a ring road, the walled hotel in the middle. Quarter frame in metres: X 0 (outer edge) .. 140,
Y 0 (wall of the hotel) .. 80 (outer edge).
"""
import importlib.util
import json
import math
import os
import random
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import parts as PT  # noqa: E402  (puts forestcity on the path and adds the building styles)
import kit  # noqa: E402
import landmarks  # noqa: E402
import sites  # noqa: E402

_s = importlib.util.spec_from_file_location("fc_layout", os.path.join(HERE, "..", "forestcity", "layout.py"))
FC = importlib.util.module_from_spec(_s); _s.loader.exec_module(FC)
FLOOR_H, DEPTH, PAVE = kit.FLOOR_H, 1100, 12.0
HALF, E = 11000.0, 15500.0                       # edge of the town; half width of the height map (fixed in the rain shader)
SCANS = set(json.load(open(os.environ.get("LE_MODELS", "/home/claude/work/fc/fbx/models.json"))))
BLOCKS = [(18, 5, 54, 30), (60, 5, 96, 30), (102, 5, 138, 30), (18, 38, 54, 63), (102, 38, 138, 63)]
SITE = (60, 38, 96, 63)
SPAWNS = [(14.5, 60), (14.5, 66), (20.5, 66)]
SITE_BUILDERS = [("ClockTower", landmarks.clock_tower, (7, 7)), ("Factory", sites.factory, (30, 20)), ("Church", sites.church, (26, 13)), ("MarketHall", sites.bazaar, (36, 13))]
SHELLS, HOUSES, PASSAGES = {}, {}, {}
RGB = {"red": (255, 60, 46), "pink": (255, 80, 160), "cyan": (70, 215, 255), "green": (80, 255, 140), "yellow": (255, 196, 80), "white": (255, 226, 190), "blue": (86, 130, 255), "orange": (255, 130, 46), "violet": (178, 100, 255)}


def catalogue():
    seed = 300
    for style, floors in (("tenement", (4, 5)), ("tonglau", (5, 7)), ("block", (6, 8))):
        for corner in ("", "L", "R"):
            for w in ((800, 900, 1000, 1100, 1200) if not corner else (1000, 1200)):
                seed += 7; r = random.Random(seed)
                SHELLS["%s%d%s" % (style.capitalize(), w // 100, corner)] = dict(w=w, d=DEPTH, floors=r.randint(*floors), style=style, corner=corner, roof="flat", seed=seed, lit=.36, ground="shop")
    for w in (900, 1000, 1200):                  # a fire escape one can climb hangs on these
        seed += 7; SHELLS["Walkup%d" % (w // 100)] = dict(w=w, d=DEPTH, floors=3 if w == 1000 else 4, style="tenement", corner="", roof="flat", seed=seed, lit=.36, ground="shop", climb=True)
    for i, (w, F, corner, style) in enumerate(((900, 3, "", "tonglau"), (1000, 4, "", "tenement"), (1100, 3, "", "tenement"), (1200, 4, "", "tonglau"), (1000, 3, "L", "tenement"), (1000, 4, "R", "tonglau"), (1200, 4, "L", "tonglau"), (1200, 3, "R", "tenement"))):
        ops = {"f": [], "b": [], "l": [], "r": []}
        for f in range(F):
            for u in (w * .2, w * .5, w * .8):
                ops["f"].append(dict(floor=f, u=u, kind="door" if f == 0 and u == w * .5 else "window", glass=(f * 3 + int(u / 100)) % 3 == 0))
                if u != w * .2 or f: ops["b"].append(dict(floor=f, u=u, kind="door" if f == 0 and u == w * .5 else "window", glass=f % 2 == 1))
            if corner == "L": ops["l"] += [dict(floor=f, u=250, kind="window", glass=f == 1), dict(floor=f, u=850, kind="window", glass=f == 2)]
            if corner == "R": ops["r"] += [dict(floor=f, u=170, kind="window", glass=f == 2), dict(floor=f, u=920, kind="window", glass=False)]
        HOUSES["House%d%s%d" % (w // 100, corner, F)] = dict(w=w, d=DEPTH, floors=F, style=style, corner=corner, openings=ops, seed=930 + i * 13, sign=(i * 5) % 14)
    for i, (F, style) in enumerate(((3, "tonglau"), (4, "tenement"))): PASSAGES["Passage%d" % F] = (300, F, style, 60 + i)


catalogue()


def house(spec):
    """Enterable house of the kit, with cages and machines on the upper floors of the front."""
    m = kit.house(spec); rnd = random.Random(spec["seed"]); S = kit.Side(m, "f", spec["w"], spec["d"])
    for f in range(1, spec["floors"]):
        for u in (.35, .65):
            if rnd.random() < .7: kit.ac_unit(S, spec["w"] * u, f * FLOOR_H + rnd.choice((40, 70, 220)))
    return m


def ground(cut=()):
    """The street, in plates; cut: openings of the subway."""
    m = kit.Mesh(); n = 8; s = 2 * HALF / n; xs, ys = (sorted({-HALF + i * s for i in range(n + 1)} | {v for c in cut for v in (c[a], c[a + 2])}) for a in (0, 1))
    for a, c in zip(xs, xs[1:]):
        for b, d in zip(ys, ys[1:]):
            if c - a > .5 and d - b > .5 and not any(q[0] < (a + c) / 2 < q[2] and q[1] < (b + d) / 2 < q[3] for q in cut): m.poly([(a, b, 0), (c, b, 0), (c, d, 0), (a, d, 0)], "Asphalt", col=True)
    return m


def paint():
    """Zebra crossings at the crossroads, broken centre line in the neon street, in all quarters."""
    r = []
    for k in range(4):
        def add(x0, y0, x1, y1):
            a, b = FC.rot(-HALF + x0 * 100, 3000 + y0 * 100, k), FC.rot(-HALF + x1 * 100, 3000 + y1 * 100, k); r.append((min(a[0], b[0]), min(a[1], b[1]), max(a[0], b[0]), max(a[1], b[1])))
        for X in (52.2, 61.0, 94.2, 103.0):
            for i in range(9): add(X, 30.35 + i * .85, X + 2.6 if X < 90 else X + 2.6, 30.8 + i * .85)
        for X in range(20, 138, 5):
            if not (50 < X < 65 or 92 < X < 107): add(X, 33.94, X + 2.2, 34.06)
        for X in (55, 97):
            for i in range(6): add(X + .2 + i * .85, 38.8, X + .65 + i * .85, 41.0)
    return PT.road_paint(r)


SPAN8, SPAN6, SPAN3 = 800, 600, 300
KIT = {"LampWall": sites.lamp_wall, "Dumpster": sites.dumpster, "Container": sites.container, "FireBarrel": sites.fire_barrel, "RubblePile": lambda: sites.rubble_pile(1), "YardGate3": lambda: sites.gate_wall(300, 320, 170),
       "BlastWall10": lambda: sites.compound_wall(1000), "BlastWall7": lambda: sites.compound_wall(700), "FireEscape3": lambda: landmarks.fire_escape(3), "FireEscape4": lambda: landmarks.fire_escape(4), "Genset": landmarks.genset,
       "GensetTrailer": lambda: landmarks.genset(True), "ClockMovement": landmarks.clock_movement, "Repeater": landmarks.repeater, "SawLine": landmarks.sawmill_line, "Cables6": lambda: sites.street_cables(600, 2), "Cables8": lambda: sites.street_cables(800, 3),
       "Plank3": lambda: sites.plank_bridge(300), "SteelGate": FC.steel_gate, "Ground": ground, "RoadPaint": paint, "Paifang": PT.paifang, "Cart": PT.cart, "PhoneBooth": PT.phone_booth, "Bamboo": lambda: PT.bamboo(620, 3), "SteamVent": PT.steam_vent,
       "Hotel": lambda: sites.exit_building()[0]}
KIT.update({n: (lambda f=f: f()[0]) for n, f, _ in SITE_BUILDERS})
KIT.update({"Blade%d" % i: (lambda i=i: PT.blade(i)) for i in range(8)}); KIT.update({"Board%d" % i: (lambda i=i: PT.board(i)) for i in range(16)}); KIT.update({"Flat%d" % i: (lambda i=i: PT.flat(i)) for i in range(16)}); KIT.update({"Roof%d" % i: (lambda i=i: PT.roof_sign(i)) for i in (0, 3, 6, 10, 13)})
KIT.update({"Lanterns8_%d" % i: (lambda i=i: PT.lantern_string(SPAN8, i)) for i in range(2)}); KIT.update({"Lanterns6_%d" % i: (lambda i=i: PT.lantern_string(SPAN6, 7 + i, 5)) for i in range(2)}); KIT["Bulbs6"] = lambda: PT.bulbs(SPAN6, 1)
KIT.update({"Laundry%d_%d" % (s, i): (lambda s=s, i=i: PT.laundry(s * 100, s * 10 + i)) for s in (3, 6) for i in range(3)}); KIT.update({"Stall%d" % i: (lambda i=i: PT.stall(i + 1)) for i in range(4)}); KIT.update({"Bills%d" % i: (lambda i=i: PT.poster_wall(i + 1)) for i in range(4)})


class Level(FC.Level):
    def __init__(self):
        super().__init__(); self.neon = []

    def put(self, mesh, x, y, z=0.0, yaw=0.0, ground=False, **kw):
        mesh = mesh.replace("SM_FC_", "").replace("SM_CT_", ""); mesh = {"Hospital": "Hotel"}.get(mesh, mesh)
        super().put(("SM_FC_" if "SM_FC_" + mesh in SCANS else "SM_CT_") + mesh, x, y, z, yaw, **kw)
        if mesh[:5] in ("Blade", "Board") or mesh[:4] in ("Flat", "Roof") and mesh[4:].isdigit():
            i = int("".join(c for c in mesh if c.isdigit())); import ct_textures as TX
            c = (TX.BLADES if mesh[:5] == "Blade" else TX.BOARDS)[i][2]; a = math.radians(yaw)
            out, up = {"Bla": (95, 230), "Boa": (280, -30), "Fla": (150, 60), "Roo": (220, 330)}[mesh[:3]]
            self.neon.append(dict(x=x + math.sin(a) * out, y=y - math.cos(a) * out, z=z + up, rgb=RGB[c], big=mesh[:4] in ("Boar", "Roof")))


class Quarter(FC.Quarter):
    def w(self, X, Y): return FC.rot(-HALF + X * 100, 3000 + Y * 100, self.k)


FC.SHELLS, FC.HOUSES, FC.PASSAGES = SHELLS, HOUSES, PASSAGES
import routes as RT  # noqa: E402


def row(Q, a0, a1, front, facing, rnd, folder, houses=.4, tall=0, corners=True):
    """Buildings side by side between a0 and a1. S / N: along X, the front on Y = front; E: along Y, the front on X = front."""
    out, cur, nh = [], a0, 0; widths = FC.fill(int(a1 - a0), rnd); flip = facing == "N"
    for i, wd in enumerate(widths):
        first, last = i == 0, i == len(widths) - 1
        corner = ("L" if first != flip else "R") if (first or last) and corners else ""
        if wd == 3: name = rnd.choice(sorted(PASSAGES)) if houses else None
        else:
            hs = [n for n, s in HOUSES.items() if s["w"] == wd * 100 and s["corner"] == corner]; ss = [n for n, s in SHELLS.items() if s["w"] == wd * 100 and s["corner"] == corner and s["floors"] >= tall]
            want = houses and hs and (rnd.random() < houses or (last and nh == 0)); nh += bool(want)
            used = {o["mesh"] for o in out[-2:]}
            name = rnd.choice(hs) if want else rnd.choice([s for s in ss if s not in used] or ss)
        x, y = Q.w(front, cur) if facing == "E" else Q.w(cur + wd if flip else cur, front)
        yaw = {"S": 0, "N": 180, "E": 90}[facing] + 90 * Q.k
        if name is None: name = "Passage4"
        b = FC.place_building(Q.L, name, x, y, yaw, rnd, folder); b.update(X0=cur, X1=cur + wd, Y=front, facing=facing, k=Q.k, folder=folder); out.append(b); cur += wd
    return out


def on(b, u, v=0.0):
    """Point on the front of a building: u cm from its left end, v cm out."""
    return FC.local_to_world(b, u, -v)


def signs(L, b, rnd, density, main):
    """Neon on one front. Blades hang on the party walls, boards reach over the street."""
    if b["kind"] == "passage": return
    H, y = b["floors"] * FLOOR_H + PAVE, b["yaw"]
    climb = "Walkup" in b["mesh"]
    if rnd.random() < density: L.put("Blade%d" % rnd.randrange(8), *on(b, b["w"] - 14), rnd.choice((400, 440, 500)), y, folder="Neon")
    if main and rnd.random() < density * .75 and not climb: L.put("Board%d" % rnd.randrange(16), *on(b, 12), rnd.choice((560, 640, 760)), y, folder="Neon")
    if rnd.random() < density * .22 and H > 1700: L.put("Blade%d" % rnd.randrange(8), *on(b, 10), 1040, y, folder="Neon")
    if main and rnd.random() < .16 and b["kind"] == "shell": L.put("Roof%d" % rnd.choice((0, 3, 6, 10, 13)), *on(b, b["w"] / 2, -60), H + 2, y, folder="Neon")


def quarter(L, k):
    Q, rnd, same, F = Quarter(L, k), random.Random(900 + k * 23), random.Random(42), "Q%d" % k
    rows = []                                    # (buildings, main street?)
    for (x0, y0, x1, y1) in BLOCKS:
        s, n = row(Q, x0, x1, y0, "S", rnd, F), row(Q, x0, x1, y1, "N", rnd, F)
        rows += [(s, y0 == 38), (n, y1 == 30)]
        L.slabs.append((*Q.w(x0 - 1.0, y0 - 1.5), *Q.w(x1 + 1.0, y1 + 1.5)))
        gm = (y0 + y1) / 2
        for X in (x0 + .3, x1 - .3): Q.put("YardGate3", X, gm, PAVE, 90, tint=rnd.randrange(8), folder="Yards")
        L.zones.append(FC.zone(Q, "Alley", (x0 + x1) / 2, gm, (x1 - x0) / 2 - 2, 1.0, 1 + same.randrange(2), 3))
        for _ in range(8): Q.put(rnd.choice(("TrashBag", "TrashBag", "TrashCan", "Carton", "PlasticCrate", "CrateC", "BarrelB")), rnd.uniform(x0 + 3, x1 - 3), gm + rnd.choice((-1, 1)) * 1.1, PAVE, rnd.uniform(0, 360), folder="Yards")
        for i in range(4): Q.put("Laundry3_%d" % rnd.randrange(3), x0 + 6 + i * 8 + rnd.uniform(-2, 2), gm, PAVE + rnd.choice((400, 640, 700, 980)), rnd.uniform(-4, 4), folder="Overhead")
        X = rnd.uniform(x0 + 8, x1 - 8); L.lamps.append(dict(zip("xy", Q.w(X, gm)), z=400, kind="post", flicker=rnd.random() < .6, warm=True))
    # the houses that close the town: only fronts to look at
    north, west = row(Q, 11, 140, 69, "S", rnd, F + "Edge", 0, 5, False), row(Q, 0, 80, 11, "E", rnd, F + "Edge", 0, 5, False)
    rows += [(north, False), (west, False)]
    L.slabs += [(*Q.w(9.5, 67.5), *Q.w(140, 80)), (*Q.w(0, 0), *Q.w(12.5, 80))]
    for b in north + west:                       # nobody walks through the passages here
        if b["kind"] == "passage": x, y = on(b, 150, -60); L.put("YardGate3", x, y, PAVE, b["yaw"], folder="Yards")
    for r, main in rows:
        for b in r: signs(L, b, rnd, .85 if main else .58, main)
    # ways up
    for r, _m in rows[:-2]:
        for b in r:
            if "Walkup" in b["mesh"]: L.put("FireEscape%d" % b["floors"], *on(b, b["w"] / 2), PAVE, b["yaw"], folder="FireEscapes", tags=("Climbable",))
    # landmark with the generator
    x0, y0, x1, y1 = SITE; name, fn, dims = SITE_BUILDERS[k]
    ox, oy = (x0 + x1) / 2 - dims[0] / 2, (y0 + y1) / 2 - dims[1] / 2
    b = dict(zip("xy", Q.w(ox, oy)), yaw=90 * k % 360)
    L.put(name, b["x"], b["y"], PAVE, b["yaw"], tint=k, tags=("Climbable",), folder="Landmarks"); L.slabs.append((*Q.w(x0 - 1, y0 - 1.5), *Q.w(x1 + 1, y1 + 1.5)))
    a = fn()[1]
    for (lx, ly, lz, lyaw, h) in a["ladders"]: L.ladders.append((*FC.local_to_world(b, lx, ly), PAVE + lz, b["yaw"] + lyaw, h))
    for (mesh, lx, ly, lz, lyaw) in a["props"]:
        L.put(mesh, *FC.local_to_world(b, lx, ly), PAVE + lz, b["yaw"] + lyaw, folder="Landmarks", tint=k); L.items[-1]["cull"] = 6000
    gx, gy, gz, gyaw, gh = a["generator"]; wx, wy = FC.local_to_world(b, gx, gy)
    L.stations.append(dict(x=wx, y=wy, z=PAVE + gz, yaw=(b["yaw"] + gyaw) % 360, h=gh, name=name))
    L.zones += [FC.zone(Q, "Guard", ox + dims[0] / 2, oy + dims[1] / 2, max(2.5, dims[0] / 2 - 2), max(2.5, dims[1] / 2 - 2), 4, 6), FC.zone(Q, "Plaza", 78, 50.5, 17, 11.5, 2, 5)]
    for X, Y in ((61.5, 39.5), (94.5, 39.5), (61.5, 61.5), (94.5, 61.5)):          # the square of the landmark
        Q.put("StreetLamp", X, Y, PAVE, 0, folder="Lamps"); x, y = Q.w(X, Y); L.lamps.append(dict(x=x, y=y, z=430, kind="post", flicker=False, warm=True))
    for X in (64, 70, 86, 92): Q.put("Bulbs6", X, 41.2, 470, rnd.uniform(-8, 8), folder="Overhead"); x, y = Q.w(X, 41.5); L.neon.append(dict(x=x, y=y, z=400, rgb=(255, 176, 90), big=True))
    street(Q, rnd)
    for (X, Y) in SPAWNS: x, y = Q.w(X, Y); L.spawns.append(dict(team=k, x=x, y=y, z=105.0, yaw=(-60 + 90 * k) % 360))
    for (X, Y, ex, ey, p) in ((36, 34, 16, 2.6, 2), (78, 34, 16, 2.6, 3), (120, 34, 16, 2.6, 3), (57, 17, 1.8, 11, 1), (99, 17, 1.8, 11, 1), (57, 50, 1.8, 11, 1), (99, 50, 1.8, 11, 1), (60, 66, 18, 1.8, 1), (110, 66, 22, 1.8, 2), (14.5, 25, 2, 18, 1), (60, 2.4, 30, 1.2, 2), (116, 2.4, 18, 1.2, 1)):
        L.zones.append(FC.zone(Q, "Street", X, Y, ex, ey, p, p + 2))


def street(Q, rnd):
    L = Q.L
    Q.put("Paifang", 57, 34, 0, 90, folder="Street", tags=("Climbable",))
    for X in range(23, 138, 9):                   # over the neon street
        if abs(X - 57) < 5: continue
        Q.put(rnd.choice(("Lanterns8_0", "Lanterns8_1", "Lanterns8_0", "Cables8")), X + rnd.uniform(-1, 1), 34, rnd.choice((480, 520, 860)), rnd.uniform(-5, 5), folder="Overhead")
    for X in range(28, 138, 13):
        if 54 < X < 60 or 96 < X < 102: continue
        Q.put(rnd.choice(("Laundry6_0", "Laundry6_1", "Laundry6_2", "Lanterns6_0", "Cables6")), X, 66, rnd.choice((520, 700, 900)), rnd.uniform(-5, 5), folder="Overhead") if not 60 < X < 96 else None
    for X in (57, 99):
        for Y in (11, 20, 45, 56):
            if X == 57 or True:
                if (60 <= X + 4 <= 96 or 60 <= X - 4 <= 96) and Y > 38: continue
                Q.put(rnd.choice(("Lanterns6_0", "Lanterns6_1", "Bulbs6")), X, Y, rnd.choice((460, 500, 700)), 90, folder="Overhead")
    # night market: stalls along the south side of the neon street, more round the landmark
    for X in (24, 29, 41, 46, 72, 77, 82, 108, 113, 128):
        x, y = Q.w(X, 31.9 if X % 2 else 32.0); Q.put("Stall%d" % rnd.randrange(4), X, 32.1, 0, 180 + rnd.uniform(-3, 3), folder="Market"); L.neon.append(dict(x=x, y=y, z=175, rgb=(255, 196, 120), big=False))
    for X, Y, yaw in ((35, 36.6, 0), (87, 36.3, 0), (122, 36.5, 0), (66, 65.0, 180), (20.5, 40, 80)):
        x, y = Q.w(X, Y); Q.put("Cart", X, Y, 0, yaw + rnd.uniform(-6, 6), folder="Market"); L.neon.append(dict(x=x, y=y, z=170, rgb=(255, 180, 96), big=False))
    for X, Y, yaw in ((52.8, 37.3, 0), (103.5, 29.4, 180), (62, 64.2, 0)): Q.put("PhoneBooth", X, Y, PAVE if Y < 30 or 36.5 < Y < 64.4 else 0, yaw, folder="Street"); x, y = Q.w(X, Y); L.neon.append(dict(x=x, y=y, z=200, rgb=(255, 210, 150), big=False))
    for X, Y in ((48, 34.6), (92, 33.4), (126, 34.4), (57.4, 22), (99, 52), (14.4, 30), (84, 66)): Q.put("Manhole", X, Y, .5, rnd.uniform(0, 360), folder="Street")
    for X, Y in ((65, 34.2), (14.6, 12), (112, 66)): Q.put("SteamVent", X, Y, 0, 0, folder="Street"); L.steam = getattr(L, "steam", []) + [(*Q.w(X, Y), 178.0)]
    for X, Y, yaw in ((62, 31.5, 92), (90, 36.6, 88), (134, 31.4, 91), (13.0, 47, 2), (13.0, 20, -2), (58.8, 10, 3), (100.4, 24, 178), (100.6, 58, 2), (44, 67.4, 92), (118, 64.8, 89), (131, 67.2, 88), (74, 1.9, 91), (110, 3.4, 90), (36, 3.4, 268)): Q.put("Car", X, Y, 0, yaw + rnd.uniform(-3, 3), tint=rnd.randrange(8), folder="Street")
    for X, Y, yaw in ((40, 64.3, 0), (124, 64.4, 0), (16.8, 56, 90), (55.0, 46, 90), (101.0, 14, 90)): Q.put("Dumpster", X, Y, 0, yaw, folder="Street")
    Q.put("Container", 80, 62.0, PAVE, 2, folder="Street", tint=rnd.randrange(8), tags=("Climbable",))
    n = 0
    for X, Y, yaw in [(X, 38.0, 180) for X in (22, 49, 68, 90, 105, 133)] + [(X, 68.2, 180) for X in (30, 52, 76, 98, 122)] + [(X, 3.8, 0) for X in (24, 50, 82, 106, 130)] + [(11.9, Y, 90) for Y in (12, 36, 54)]:
        n += 1; Q.put("StreetLamp", X, Y, PAVE if Y != 3.8 else PAVE, yaw, folder="Lamps")
        if Y != 38.0: x, y = Q.w(X, Y); L.lamps.append(dict(x=x, y=y, z=430, kind="post", flicker=n % 4 == 0, warm=n % 3 != 0))
    for (X, Y, yaw) in ((41, 63.0, 180), (116, 30.0, 180), (30, 5.0, 0), (92, 5.0, 0)): Q.put("Bills%d" % rnd.randrange(4), X, Y, 60, yaw, folder="Street")
    for _ in range(46):                           # what lies about on the pavements
        r = rnd.random(); X = rnd.uniform(19, 137)
        if 53 < X < 61 or 95 < X < 103: continue
        Y, yaw = rnd.choice(((4.4, 0), (37.4, 0), (63.6, 180), (68.4, 0), (30.6, 180)))
        if 60 < X < 96 and Y in (37.4, 63.6): continue
        Q.put(rnd.choice(("TrashBag", "TrashBag", "TrashCan", "UtilityBox", "Carton", "Carton", "PlasticCrate", "CrateA", "CrateC", "Bench", "Propane", "HandTruck")), X, Y, PAVE, yaw + rnd.uniform(-9, 9), folder="Street")
    for X, Y in ((23, 31.0), (68, 37.4), (117, 31.0), (70, 63.4)): Q.put("Hydrant", X, Y, PAVE, 0, folder="Street")
    for i, t in enumerate((-1.6, .6)): Q.put(("Barrier", "BarrierB")[i], 97.5 + i, 34 + t, 0, 90 + rnd.uniform(-14, 14), folder="Street")
    x, y = Q.w(15.8, 34); L.put("FireBarrel", x, y, 0, 0, folder="Street"); L.fires.append((x, y, 95.0))


def pavements(L):
    m = kit.Mesh()
    for (a, b, c, d) in L.slabs: m.box(min(a, c), min(b, d), -40, max(a, c), max(b, d), PAVE, "Pavement")
    return m


_shapes = {}


def shape(n):
    """Kit mesh by its short name, built once."""
    if n not in _shapes: _shapes[n] = (RT.piece(n) or (lambda: PT.shell(SHELLS[n]) if n in SHELLS else house(HOUSES[n]) if n in HOUSES else sites.passage(*PASSAGES[n]) if n in PASSAGES else KIT[n]()))()
    return _shapes[n]


def build_level():
    L = Level(); L.steam = []
    for k in range(4): quarter(L, k)
    FC.exit_compound(L)
    for g in L.gates: g["mesh"] = "SM_CT_SteelGate"
    for n in ("Pavements", "Ground", "RoadPaint"): L.put(n, 0, 0, 0, 0, folder="Ground")
    for k in range(4):                            # the hotel glows over the roofs
        a = FC.rot(0, -1200, k); L.put("Flat13", a[0], a[1], 2100, 90 * k, folder="Neon"); L.put("Flat13", a[0] * 1.02, a[1] * 1.02, 480, 90 * k, folder="Neon"); L.put("Blade2", *FC.rot(900, -1200, k), 700, 90 * k, folder="Neon")
    RT.apply(L, FC, Quarter, shape)
    return L


def all_meshes(L=None):
    out = {"SM_CT_" + n: (lambda s=s: PT.shell(s)) for n, s in SHELLS.items()}
    out.update({"SM_CT_" + n: (lambda s=s: house(s)) for n, s in HOUSES.items()}); out.update({"SM_CT_" + n: (lambda a=a: sites.passage(*a)) for n, a in PASSAGES.items()})
    out.update({"SM_CT_" + n: f for n, f in KIT.items()})
    L = L or build_level(); out["SM_CT_Pavements"] = lambda: pavements(L); out["SM_CT_Ground"] = lambda: ground(L.cut)
    for n in {i["mesh"] for i in L.items}:
        f = RT.piece(n.replace("SM_CT_", ""))
        if f: out[n] = f
    return out


def main(out):
    import cv2
    L = build_level(); fns = all_meshes(L)
    kitted = sorted({i["mesh"] for i in L.items if i["mesh"] in fns} | {g["mesh"] for g in L.gates}); missing = {i["mesh"] for i in L.items} - set(kitted) - SCANS
    assert not missing, missing
    cache = {n: fns[n]() for n in kitted}; N = 2048; roof, seen = np.zeros((N, N), np.float32), 0
    for it in L.items:
        if it["mesh"] not in cache or not cache[it["mesh"]].col: continue
        a = math.radians(it["yaw"]); c, s = math.cos(a), math.sin(a)
        for vs in cache[it["mesh"]].col:
            n = kit.cross(kit.sub(vs[1], vs[0]), kit.sub(vs[2], vs[0]))
            if n[2] <= 1e-3 * (abs(n[0]) + abs(n[1])) or n[2] <= 0: continue
            z = sum(v[2] for v in vs) / len(vs) + it["z"]
            q = np.round((np.array([(it["x"] + v[0] * c - v[1] * s, it["y"] + v[0] * s + v[1] * c) for v in vs]) + E) / (2 * E) * N * 16).astype(np.int32)
            x0, y0 = np.maximum(q.min(0) // 16 - 1, 0); x1, y1 = np.minimum(q.max(0) // 16 + 2, N); t = np.zeros((max(y1 - y0, 1), max(x1 - x0, 1)), np.uint8)
            cv2.fillConvexPoly(t, q - np.array([x0, y0]) * 16, 1, cv2.LINE_8, 4); r = roof[y0:y1, x0:x1]; r[t > 0] = np.maximum(r[t > 0], z)
    v = np.clip(roof / 4000 * 65535, 0, 65535).astype(np.uint16); cv2.imwrite(os.path.join(out, "ct_height.png"), np.dstack([np.zeros_like(v), v & 255, v >> 8]).astype(np.uint8))
    # two neon lights on one spot say nothing more than one
    keep = []
    for l in L.neon:
        if all((l["x"] - q["x"]) ** 2 + (l["y"] - q["y"]) ** 2 + (l["z"] - q["z"]) ** 2 > 420 ** 2 for q in keep): keep.append(l)
    L.neon = keep
    im = np.dstack([np.clip(34 + roof / 16, 0, 255)] * 3).astype(np.uint8); P = lambda x, y: tuple(int((q + E) / (2 * E) * N) for q in (x, y))
    for l in L.neon: cv2.circle(im, P(l["x"], l["y"]), 7, l["rgb"][::-1], -1, cv2.LINE_AA)
    for s in L.spawns: cv2.circle(im, P(s["x"], s["y"]), 11, [(255, 90, 60), (60, 220, 60), (60, 60, 255), (0, 220, 255)][s["team"]], -1)
    for s in L.stations: cv2.drawMarker(im, P(s["x"], s["y"]), (0, 255, 255), cv2.MARKER_STAR, 34, 4)
    for q in L.gates: cv2.circle(im, P(q["x"], q["y"]), 9, (0, 140, 255), -1)
    o = P(-HALF - 200, -HALF - 200); e = P(HALF + 200, HALF + 200); cv2.imwrite(os.path.join(out, "ct_plan.png"), im[o[1]:e[1], o[0]:e[0]])
    up = L.up; print("routes", L.routes); print("breakers", [(r["station"], r["dist"]) for r in up["breakers"]], "ways up", len(up["ways"]))
    json.dump(dict(roofs=up, items=L.items, ladders=L.ladders, glass=L.glass, lamps=L.lamps, neon=L.neon, steam=L.steam, spawns=L.spawns, zones=L.zones, stations=L.stations, gates=L.gates, fires=L.fires, extraction=L.extraction, links=L.net.links, half=HALF, height_max=4000.0), open(os.path.join(out, "ct_level.json"), "w"))
    tri = lambda n: sum(len(p[0]) - 2 for p in cache[n].polys)
    print("items %d, buildings %d (houses %d), neon lights %d, lamps %d, ladders %d, glass %d, zones %d (population %d)" % (len(L.items), len(L.buildings), sum(b["kind"] == "house" for b in L.buildings), len(L.neon), len(L.lamps), len(L.ladders), len(L.glass), len(L.zones), sum(z["pop"] for z in L.zones)))
    print("meshes", len(kitted), "triangles in the level %.2f M" % (sum(tri(i["mesh"]) for i in L.items if i["mesh"] in cache) / 1e6), "largest", sorted(((tri(n), n) for n in kitted), reverse=True)[:6])


if __name__ == "__main__":
    main(sys.argv[1])
