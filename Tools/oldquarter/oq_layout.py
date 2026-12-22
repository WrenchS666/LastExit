"""
LAST EXIT - Old Quarter: the city plan (pure Python). `python3 oq_layout.py <out_dir>` writes oq_level.json (everything the
Unreal builder places), oq_height.png (16-bit roof height map: rain and wetness stop under roofs) and oq_plan.png.

Plan: four identical quarters in a pinwheel around the walled exit building, so all four teams have the same distances, but
every quarter has its own buildings and landmark. A quarter is 174 x 106 m; its local frame has X from the outer corner to
the ring street and Y from the ring street to the map edge. Streets are 3-7 m wide and staggered: no long sight lines.
Units: metres in the plan below, centimetres in the output.
"""
import json
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402
import sites  # noqa: E402

FLOOR_H = kit.FLOOR_H
DEPTH = 1100
PAVE = 12.0
HALF = 14000.0

# (x0, y0, x1, y1, kind) of the block fronts
BLOCKS = [(3, 4, 42, 29, "double"), (46, 4, 84, 29, "double"), (88, 4, 126, 29, "double"), (129, 4, 171, 29, "double"),
          (3, 34, 38, 68, "court"), (42, 34, 79, 68, "court"), (125, 34, 171, 68, "court"),
          (3, 74, 50, 99, "double"), (55, 74, 92, 99, "double"), (95, 74, 131, 99, "double"), (136, 74, 171, 99, "double")]
SITE = (84, 34, 120, 68)
# streets as rectangles (x0, y0, x1, y1, along)
STREETS = [(0, 29, 174, 34, "x"), (0, 68, 174, 74, "x"), (0, 99, 174, 106, "x"),
           (42, 4, 46, 29, "y"), (84, 4, 88, 29, "y"), (126, 4, 129, 29, "y"), (38, 34, 42, 68, "y"), (79, 34, 84, 68, "y"), (120, 34, 125, 68, "y"),
           (50, 74, 55, 99, "y"), (92, 74, 95, 99, "y"), (131, 74, 136, 99, "y"), (0, 0, 3, 99, "y"), (171, 0, 174, 99, "y")]
SPAWNS = [(1.6, 88), (26, 102.5), (52.5, 82)]
# street blockages: what, x, y, yaw. Every one can be crossed, but it costs a vault, a climb or a detour.
BLOCKAGES = [("container", 16, 31.5, 0), ("rubble", 44, 17, 90), ("cars", 62, 71, 0), ("barriers", 112, 31.5, 90), ("rubble", 127.5, 12, 90), ("container", 122.5, 50, 90),
             ("cars", 86, 14, 90), ("barriers", 40, 50, 0), ("fence", 93.5, 86, 0), ("cars", 148, 102.5, 0), ("rubble", 133.5, 84, 90), ("container", 98, 71, 90), ("barriers", 146, 31.5, 90),
             ("barriers", 72, 102.5, 90), ("fence", 1.5, 45, 0), ("cars", 160, 71, 0)]

SHELLS, HOUSES, PASSAGES = {}, {}, {}


def catalogue():
    seed = 100
    for style, floors, roofs, grounds in (("ottoman", (3, 4), ("tile", "tile", "flat"), ("shop", "door", "shop")), ("timber", (3, 3), ("tile",), ("door", "shop")),
                                          ("brick", (4, 5), ("flat", "tile"), ("shop", "door", "garage")), ("modern", (4, 6), ("flat",), ("shop", "shop", "door"))):
        for corner in ("", "L", "R"):
            for w in ((800, 900, 1000, 1100, 1200) if not corner else (1000, 1200)):
                seed += 7
                r = random.Random(seed)
                name = "SM_OQ_%s%d%s" % (style.capitalize(), w // 100, corner)
                g = r.choice(grounds)
                SHELLS[name] = dict(w=w, d=DEPTH, floors=r.randint(*floors), style=style, corner=corner, ground=g if w >= 900 or g != "garage" else "door", roof=r.choice(roofs), seed=seed,
                                    lit=0.10)
    for i, (w, F, corner, style) in enumerate(((900, 3, "", "ottoman"), (1000, 4, "", "modern"), (1100, 3, "", "brick"), (1200, 4, "", "ottoman"),
                                               (1000, 3, "L", "brick"), (1000, 4, "R", "ottoman"), (1200, 4, "L", "ottoman"), (1200, 3, "R", "brick"))):
        ops = {"f": [], "b": [], "l": [], "r": []}
        for f in range(F):
            for u in (w * 0.2, w * 0.5, w * 0.8):
                ops["f"].append(dict(floor=f, u=u, kind="door" if f == 0 and u == w * 0.5 else "window", glass=(f * 3 + int(u / 100)) % 3 == 0))
                if u != w * 0.2 or f:       # the stair side of the back wall stays closed on the ground floor
                    ops["b"].append(dict(floor=f, u=u, kind="door" if f == 0 and u == w * 0.5 else "window", glass=f % 2 == 1))
            if corner == "L":
                ops["l"] += [dict(floor=f, u=250, kind="window", glass=f == 1), dict(floor=f, u=850, kind="window", glass=f == 2)]
            if corner == "R":
                ops["r"] += [dict(floor=f, u=170, kind="window", glass=f == 2), dict(floor=f, u=920, kind="window", glass=False)]
        HOUSES["SM_OQ_House%d%s%d" % (w // 100, corner, F)] = dict(w=w, d=DEPTH, floors=F, style=style, corner=corner, openings=ops, seed=900 + i * 13, sign=(i * 5) % 14 if i % 2 else None)
    for i, (F, style) in enumerate(((3, "ottoman"), (4, "brick"))):
        PASSAGES["SM_OQ_Passage%d" % F] = (300, F, style, 60 + i)


catalogue()

SITE_BUILDERS = [("SM_OQ_ClockTower", sites.clock_tower), ("SM_OQ_Factory", sites.factory), ("SM_OQ_Hamam", sites.hamam), ("SM_OQ_Bazaar", sites.bazaar)]
PROPS = {
    "SM_OQ_LampPost": sites.lamp_post, "SM_OQ_LampWall": sites.lamp_wall, "SM_OQ_Dumpster": sites.dumpster, "SM_OQ_BagsA": lambda: sites.bags(1),
    "SM_OQ_BagsB": lambda: sites.bags(4), "SM_OQ_Barrier": sites.barrier, "SM_OQ_Container": sites.container, "SM_OQ_Fountain": sites.fountain,
    "SM_OQ_TreeA": lambda: sites.tree(2), "SM_OQ_TreeB": lambda: sites.tree(9), "SM_OQ_Crates": lambda: sites.crates(1), "SM_OQ_CafeSet": sites.cafe_set,
    "SM_OQ_FireBarrel": sites.fire_barrel, "SM_OQ_RubblePile": lambda: sites.rubble_pile(1), "SM_OQ_Car": sites.car, "SM_OQ_Tarp": lambda: sites.tarp(320, 260),
    "SM_OQ_YardWall3": lambda: sites.gate_wall(300), "SM_OQ_YardGate3": lambda: sites.gate_wall(300, 320, 170), "SM_OQ_YardGate12": lambda: sites.gate_wall(1200, 320, 200),
    "SM_OQ_YardWall12": lambda: sites.gate_wall(1200), "SM_OQ_BlastWall10": lambda: sites.compound_wall(1000), "SM_OQ_BlastWall7": lambda: sites.compound_wall(700),
    "SM_OQ_Scaffold3": lambda: sites.scaffold(3)[0], "SM_OQ_Scaffold4": lambda: sites.scaffold(4)[0],
    "SM_OQ_Cables5": lambda: sites.street_cables(500, 1), "SM_OQ_Cables6": lambda: sites.street_cables(600, 2), "SM_OQ_Cables4": lambda: sites.street_cables(400, 3),
    "SM_OQ_Laundry4": lambda: sites.laundry(400, 1), "SM_OQ_Laundry5": lambda: sites.laundry(500, 2), "SM_OQ_Plank4": lambda: sites.plank_bridge(400), "SM_OQ_Plank3": lambda: sites.plank_bridge(300),
}


def steel_gate():
    m = kit.Mesh()
    m.box(-205, -9, 0, 205, 9, 330, "Metal", True, False)
    for i in range(20):
        m.box(-203 + i * 20.5, -7 if i % 2 else -9, 4, -183 + i * 20.5, 7 if i % 2 else 9, 326, "Metal", False)
    for z in (0, 160, 318):
        m.box(-205, -11, z, 205, 11, z + 12, "Rust", False)
    return m


PROPS["SM_OQ_SteelGate"] = steel_gate


class Level:
    def __init__(self):
        self.items, self.ladders, self.glass, self.lamps, self.spawns, self.zones, self.stations, self.gates = [], [], [], [], [], [], [], []
        self.fires, self.bridges, self.yards = [], [], []
        self.buildings = []

    def put(self, mesh, x, y, z=0.0, yaw=0.0, tint=None, tags=(), folder="Props"):
        self.items.append(dict(mesh=mesh, x=x, y=y, z=z, yaw=yaw % 360, tint=tint, tags=list(tags), folder=folder))


def rot(x, y, k):
    for _ in range(k % 4):
        x, y = -y, x
    return x, y


class Quarter:
    """Local metres -> world centimetres, turned by k * 90 degrees."""

    def __init__(self, L, k):
        self.L, self.k = L, k

    def w(self, X, Y):
        return rot(-HALF + X * 100, 3400 + Y * 100, self.k)

    def put(self, mesh, X, Y, z=0.0, yaw=0.0, **kw):
        x, y = self.w(X, Y)
        self.L.put(mesh, x, y, z, yaw + 90 * self.k, **kw)


def fill(length, rnd, corners=True):
    """Widths (dm of 100) of the row: corner building, middles, corner building; sometimes a 3 m passage."""
    for _ in range(4000):
        row = [rnd.choice((10, 12)), rnd.choice((10, 12))] if corners else [rnd.randint(8, 12), rnd.randint(8, 12)]
        rest, mid = length - sum(row), []
        if corners and rest >= 13 and rnd.random() < 0.8:
            mid.append(3)
            rest -= 3
        while rest >= 8:
            c = [c for c in range(8, 13) if rest - c == 0 or rest - c >= 8]
            if not c:
                break
            mid.append(rnd.choice(c))
            rest -= mid[-1]
        if rest == 0:
            rnd.shuffle(mid)
            return [row[0]] + mid + [row[1]]
    raise RuntimeError("cannot fill %s" % length)


def local_to_world(b, lx, ly):
    a = math.radians(b["yaw"])
    return b["x"] + lx * math.cos(a) - ly * math.sin(a), b["y"] + lx * math.sin(a) + ly * math.cos(a)


def place_building(L, name, x, y, yaw, rnd, folder, z=PAVE):
    spec = SHELLS.get(name) or HOUSES.get(name)
    F = spec["floors"] if spec else PASSAGES[name][1]
    w = spec["w"] if spec else 300
    b = dict(mesh=name, x=x, y=y, yaw=yaw % 360, w=w, d=DEPTH, floors=F, z=z, kind="house" if name in HOUSES else "shell" if name in SHELLS else "passage",
             roof=(spec or {}).get("roof", "flat"))
    L.buildings.append(b)
    L.put(name, x, y, z, yaw, tint=rnd.randrange(8), tags=("Climbable",), folder="Buildings/" + folder)
    if b["kind"] == "house":
        hx0, hy0, hx1, hy1 = kit.roof_hatch(w)
        lx, ly = local_to_world(b, (hx0 + hx1) / 2, hy1)
        L.ladders.append((lx, ly, z + (F - 1) * FLOOR_H, yaw + 90, FLOOR_H))
        for s, ops in spec["openings"].items():
            for o in ops:
                if o.get("glass") and o["kind"] == "window" and rnd.random() < 0.22:   # the other panes are long gone
                    u, v = o["u"], -12
                    px, py = {"f": (u, -v), "b": (w - u, DEPTH + v), "l": (-v, DEPTH - u), "r": (w + v, u)}[s]
                    gx, gy = local_to_world(b, px, py)
                    L.glass.append((gx, gy, z + o["floor"] * FLOOR_H + 195, yaw + (0 if s in "fb" else 90), 112, 204))
        for f in range(F):
            cx, cy = local_to_world(b, w / 2, DEPTH / 2)
            L.zones.append(dict(area="Apartment", x=cx, y=cy, z=z + f * FLOOR_H + 120, yaw=yaw, ex=w / 2 - 120, ey=DEPTH / 2 - 120, pop=1 if (f + w // 100) % 2 else 2, max=3))
    return b


def row(Q, x0, x1, yfront, facing, rnd, folder, corners=True, houses=0.4, tall=False):
    """Buildings side by side; facing 'S': fronts look to -Y (local), 'N': to +Y."""
    widths = fill(int(x1 - x0), rnd, corners)
    out = []
    cur = x0
    n_house = 0
    for i, wd in enumerate(widths):
        first, last = i == 0, i == len(widths) - 1
        corner = ""
        if corners and (first or last):
            corner = ("L" if first else "R") if facing == "S" else ("R" if first else "L")
        if wd == 3:
            name = rnd.choice(sorted(PASSAGES))
        else:
            hs = [n for n, s in HOUSES.items() if s["w"] == wd * 100 and s["corner"] == corner]
            ss = [n for n, s in SHELLS.items() if s["w"] == wd * 100 and s["corner"] == corner and (not tall or s["floors"] >= 4)]
            want = hs and houses > 0 and (rnd.random() < houses or (last and n_house == 0))
            name = rnd.choice(hs) if want else rnd.choice([s for s in ss if not out or s != out[-1]["mesh"]] or ss)
            n_house += bool(want)
        if facing == "S":
            px, py = Q.w(cur, yfront)
            yaw = 90 * Q.k
        else:
            px, py = Q.w(cur + wd, yfront)
            yaw = 180 + 90 * Q.k
        b = place_building(Q.L, name, px, py, yaw, rnd, folder)
        b.update(X0=cur, X1=cur + wd, Y=yfront, facing=facing, q=Q.k)
        out.append(b)
        cur += wd
    return out


def quarter(L, k):
    Q = Quarter(L, k)
    rnd = random.Random(500 + k * 17)
    same = random.Random(42)        # decisions that must be equal for all teams
    F = "Q%d" % k
    rows = {}
    for i, (x0, y0, x1, y1, kind) in enumerate(BLOCKS):
        s = row(Q, x0, x1, y0, "S", rnd, F)
        n = row(Q, x0, x1, y1, "N", rnd, F)
        rows[i] = (s, n)
        g0, g1 = y0 + 11, y1 - 11
        gm = (g0 + g1) / 2
        if kind == "double":
            ends = same.choice((("Gate", "Wall"), ("Wall", "Gate"), ("Gate", "Gate")))
            for X, e in ((x0 + 0.3, ends[0]), (x1 - 0.3, ends[1])):
                Q.put("SM_OQ_Yard%s3" % e, X, gm, PAVE, 90, tint=rnd.randrange(8), folder="Yards")
            Q.L.zones.append(zone(Q, "Alley", (x0 + x1) / 2, gm, (x1 - x0) / 2 - 2, 1.0, 1 + same.randrange(2), 3))
            for _ in range(3):
                Q.put(rnd.choice(("SM_OQ_BagsA", "SM_OQ_BagsB")), rnd.uniform(x0 + 4, x1 - 4), gm + rnd.choice((-0.95, 0.95)), PAVE, 0, folder="Yards")
        else:
            a, b = same.choice((("Gate", "Wall"), ("Wall", "Gate")))
            for X, e in ((x0 + 0.3, a), (x1 - 0.3, b)):
                Q.put("SM_OQ_Yard%s12" % e, X, gm, PAVE, 90, tint=rnd.randrange(8), folder="Yards")
            cx = (x0 + x1) / 2
            Q.put(rnd.choice(("SM_OQ_TreeA", "SM_OQ_TreeB")), cx + rnd.uniform(-5, 5), gm + rnd.uniform(-1.5, 1.5), PAVE, rnd.uniform(0, 360), folder="Yards")
            Q.put("SM_OQ_Tarp", x0 + 8 + rnd.uniform(0, 4), gm + rnd.uniform(-2.5, 2.5), PAVE, rnd.choice((0, 90)), tint=rnd.randrange(8), folder="Yards")
            Q.put("SM_OQ_Crates", x0 + 8, gm, PAVE, rnd.uniform(0, 360), folder="Yards")
            Q.put("SM_OQ_Dumpster", x1 - 7, gm + 4.6, PAVE, 0, tint=rnd.randrange(8), folder="Yards")
            Q.put("SM_OQ_BagsA", x1 - 9.4, gm + 5, PAVE, 0, folder="Yards")
            Q.put("SM_OQ_CafeSet", cx + 4, gm - 3.5, PAVE, rnd.uniform(0, 360), folder="Yards")
            Q.put("SM_OQ_Laundry5", cx - 5, gm - 3.4, 560, 0, folder="Overhead")
            fx, fy = Q.w(cx - 2, gm - 3)
            L.put("SM_OQ_FireBarrel", fx, fy, PAVE, 0, folder="Yards")
            L.fires.append((fx, fy, PAVE + 95))
            Q.L.zones.append(zone(Q, "Yard", cx, gm, (x1 - x0) / 2 - 3, 4.5, 3, 5))
    # landmark with the generator
    x0, y0, x1, y1 = SITE
    name, fn = SITE_BUILDERS[k]
    dims = {"SM_OQ_ClockTower": (7, 7), "SM_OQ_Factory": (30, 20), "SM_OQ_Hamam": (26, 13), "SM_OQ_Bazaar": (36, 13)}[name]
    ox, oy = (x0 + x1) / 2 - dims[0] / 2, (y0 + y1) / 2 - dims[1] / 2
    if name == "SM_OQ_Factory":
        ox, oy = x0 + 0.5, y0 + 7
    b = dict(x=Q.w(ox, oy)[0], y=Q.w(ox, oy)[1], yaw=90 * k % 360)
    L.put(name, b["x"], b["y"], PAVE, b["yaw"], tint=k, tags=("Climbable",), folder="Landmarks")
    m, a = fn()
    for (lx, ly, lz, lyaw, h) in a["ladders"]:
        gx, gy = local_to_world(b, lx, ly)
        L.ladders.append((gx, gy, PAVE + lz, b["yaw"] + lyaw, h))
    gx, gy, gz, gyaw = a["generator"]
    wx, wy = local_to_world(b, gx, gy)
    L.stations.append(dict(x=wx, y=wy, z=PAVE + gz, yaw=b["yaw"] + gyaw, name=name[6:]))
    L.zones.append(zone(Q, "Guard", ox + dims[0] / 2, oy + dims[1] / 2, max(2.5, dims[0] / 2 - 2), max(2.5, dims[1] / 2 - 2), 5, 7))
    L.zones.append(zone(Q, "Plaza", (x0 + x1) / 2, (y0 + y1) / 2, 17, 16, 4, 7))
    if name != "SM_OQ_Factory":
        for (X, Y) in ((x0 + 5, y0 + 5), (x1 - 5, y1 - 5)):
            Q.put("SM_OQ_TreeB", X, Y, PAVE, rnd.uniform(0, 360), folder="Landmarks")
        Q.put("SM_OQ_Fountain", x0 + 8, y1 - 2.5, PAVE, 0, folder="Landmarks")
    for (X, Y) in ((x0 + 2.5, y0 + 2), (x1 - 2.5, y0 + 2), (x0 + 2.5, y1 - 2), (x1 - 2.5, y1 - 2)):
        lamp(Q, "SM_OQ_LampPost", X, Y, PAVE, 0 if Y < (y0 + y1) / 2 else 180, rnd)
    for (X, Y, m_) in ((x0 + 14, y0 + 3, "SM_OQ_Car"), (x1 - 9, y0 + 3.2, "SM_OQ_Barrier"), (x0 + 24, y1 - 3, "SM_OQ_Crates")):
        Q.put(m_, X, Y, PAVE, rnd.uniform(-25, 25), tint=rnd.randrange(8), folder="Landmarks")

    street_dressing(Q, rows, rnd, same)
    # map edge: closed house fronts on the outer sides
    row(Q, -9, 174, 106, "S", rnd, "Edge", corners=False, houses=0, tall=True)
    edge_west(Q, rnd)
    for (X, Y) in SPAWNS:
        px, py = Q.w(X, Y)
        L.spawns.append(dict(team=k, x=px, y=py, z=105.0, yaw=(-45 + 90 * k) % 360))


def edge_west(Q, rnd):
    """Row along X = 0, looking to +X (local)."""
    cur = 0.0
    widths = fill(106, rnd, False)
    for wd in widths:
        name = rnd.choice([n for n, s in SHELLS.items() if s["w"] == wd * 100 and not s["corner"] and s["floors"] >= 4])
        px, py = Q.w(0, cur)
        place_building(Q.L, name, px, py, 90 + 90 * Q.k, rnd, "Edge")
        cur += wd


def zone(Q, area, X, Y, ex, ey, pop, mx):
    x, y = Q.w(X, Y)
    return dict(area=area, x=x, y=y, z=130.0, yaw=90 * Q.k, ex=ex * 100, ey=ey * 100, pop=pop, max=mx)


def lamp(Q, mesh, X, Y, z, yaw, rnd, dead=0.16):
    Q.put(mesh, X, Y, z, yaw, folder="Lamps")
    if rnd.random() < dead:
        return
    a = math.radians(yaw)
    r, h = (0.98, 415) if mesh == "SM_OQ_LampPost" else (0.72, -30)
    x, y = Q.w(X + r * math.sin(a), Y - r * math.cos(a))
    Q.L.lamps.append(dict(x=x, y=y, z=z + h, kind="post" if mesh == "SM_OQ_LampPost" else "wall", flicker=rnd.random() < 0.14, warm=rnd.random() < 0.82))


def street_dressing(Q, rows, rnd, same):
    L = Q.L
    taken = []

    def free(X, Y, r):
        return all(math.hypot(X - a, Y - b) > r + c for a, b, c in taken) and all(math.hypot(X - s[0], Y - s[1]) > r + 2.2 for s in SPAWNS)
    for (kind, X, Y, yaw) in BLOCKAGES:
        taken.append((X, Y, 4.5))
        if kind == "container":
            Q.put("SM_OQ_Container", X, Y, 0, yaw, tint=rnd.randrange(8), folder="Blockages", tags=("Climbable",))
            Q.put("SM_OQ_Crates", X + (3.9 if yaw == 0 else 0.6), Y + (0.5 if yaw == 0 else 3.9), 0, 0, folder="Blockages")
        elif kind == "rubble":
            Q.put("SM_OQ_RubblePile", X, Y, 0, yaw, folder="Blockages")
        elif kind == "cars":
            Q.put("SM_OQ_Car", X, Y, 0, yaw + rnd.uniform(62, 80), tint=rnd.randrange(8), folder="Blockages")
            c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
            Q.put("SM_OQ_Barrier", X + 3 * c, Y + 3 * s, 0, yaw + 90, folder="Blockages")
        elif kind == "barriers":
            c, s = math.cos(math.radians(yaw - 90)), math.sin(math.radians(yaw - 90))
            for t in (-1.05, 1.05):
                Q.put("SM_OQ_Barrier", X - s * t, Y + c * t, 0, yaw, folder="Blockages")
            fx, fy = Q.w(X + 1.6 * c, Y + 1.6 * s)
            L.put("SM_OQ_FireBarrel", fx, fy, 0, 0, folder="Blockages")
            L.fires.append((fx, fy, 95.0))
        elif kind == "fence":
            Q.put("SM_OQ_YardGate3", X, Y, 0, yaw, folder="Blockages")
    # lanterns on the fronts, alternating sides; cables and laundry above
    for i, (s, n) in rows.items():
        for r, facing in ((s, "S"), (n, "N")):
            for j, b in enumerate(r):
                if b["kind"] == "passage" or (j + i + (facing == "N")) % 2:
                    continue
                X = b["X1"] - 0.6 if facing == "S" else b["X0"] + 0.6
                lamp(Q, "SM_OQ_LampWall", X, b["Y"], 372, 0 if facing == "S" else 180, rnd)
    for (x0, y0, x1, y1, along) in STREETS:
        w = (y1 - y0) if along == "x" else (x1 - x0)
        ln = (x1 - x0) if along == "x" else (y1 - y0)
        t = 6.0
        while t < ln - 5:
            X, Y = (x0 + t, (y0 + y1) / 2) if along == "x" else ((x0 + x1) / 2, y0 + t)
            yaw = 0 if along == "x" else 90
            if 4 <= w <= 6 and not (84 < X < 120 and 30 < Y < 72):
                Q.put("SM_OQ_Cables%d" % w, X, Y, rnd.uniform(520, 760), yaw, folder="Overhead")
            if w <= 5 and w >= 4 and rnd.random() < 0.45 and not (84 < X < 120 and 30 < Y < 72):
                Q.put("SM_OQ_Laundry%d" % w, X + (2 if along == "x" else 0), Y + (0 if along == "x" else 2), rnd.uniform(600, 820), yaw, folder="Overhead")
            t += rnd.uniform(9, 16)
        # clutter against one wall, never narrowing the way below 1.6 m
        t = 4.0
        while t < ln - 4:
            side = rnd.choice((-1, 1))
            off = w / 2 - (0.75 if w > 3.5 else 0.45)
            X, Y = (x0 + t, (y0 + y1) / 2 + side * off) if along == "x" else ((x0 + x1) / 2 + side * off, y0 + t)
            base = 0 if along == "x" else 90
            pick = rnd.random()
            z = PAVE if w >= 5 else 0
            if free(X, Y, 1.4):
                if pick < 0.26:
                    Q.put(rnd.choice(("SM_OQ_BagsA", "SM_OQ_BagsB")), X, Y, z, base + rnd.uniform(-10, 10), folder="Street")
                elif pick < 0.40 and w >= 4:
                    Q.put("SM_OQ_Dumpster", X, Y, z, base + rnd.uniform(-6, 6), tint=rnd.randrange(8), folder="Street")
                elif pick < 0.52 and w >= 4:
                    Q.put("SM_OQ_Crates", X, Y, z, base, folder="Street")
                elif pick < 0.62 and w >= 5:
                    Q.put("SM_OQ_CafeSet", X, Y, z, rnd.uniform(0, 360), folder="Street")
                elif pick < 0.72 and w >= 6:
                    Yc = Y - side * 0.7 if along == "x" else Y
                    Xc = X if along == "x" else X - side * 0.7
                    Q.put("SM_OQ_Car", Xc, Yc, 0, base + rnd.choice((0, 180)) + rnd.uniform(-4, 4), tint=rnd.randrange(8), folder="Street")
                taken.append((X, Y, 1.0))
            t += rnd.uniform(4.0, 8.0)
        n = max(1, round(ln / 24))
        for q in range(n):
            tt = ln * (q + 0.5) / n
            X, Y = (x0 + tt, (y0 + y1) / 2) if along == "x" else ((x0 + x1) / 2, y0 + tt)
            ex, ey = (ln / n / 2 - 1, w / 2 - 0.6) if along == "x" else (w / 2 - 0.6, ln / n / 2 - 1)
            if min(math.hypot(X - s[0], Y - s[1]) for s in SPAWNS) < 16:
                continue
            L.zones.append(zone(Q, "Street", X, Y, ex, ey, 1 + same.randrange(3), 5))
    # scaffolds with ladders: a way onto the roofs from the wider streets
    done = 0
    for i in (0, 2, 4, 6, 7, 9):
        s, n = rows[i]
        for r, facing in ((n, "N"), (s, "S")):
            c = [b for b in r if b["kind"] == "shell" and b["roof"] == "flat" and b["floors"] in (3, 4) and b["w"] >= 800]
            if not c or done > 5:
                continue
            b = c[0]
            X = (b["X0"] + b["X1"]) / 2
            yaw = 0 if facing == "S" else 180
            Q.put("SM_OQ_Scaffold%d" % b["floors"], X, b["Y"] + (-0.95 if facing == "S" else 0.95), 0, yaw, folder="Scaffolds")
            _, lads = sites.scaffold(b["floors"])
            sc = dict(zip("xy", Q.w(X, b["Y"] + (-0.95 if facing == "S" else 0.95))), yaw=yaw + 90 * Q.k)
            for (lx, ly, lz, lyaw, h) in lads:
                gx, gy = local_to_world(sc, lx, ly)
                L.ladders.append((gx, gy, lz, sc["yaw"] + lyaw, h))
            done += 1
            break
    # planks between roofs over the narrow alleys
    pairs = [(0, 1, 4), (1, 2, 4), (2, 3, 3), (4, 5, 4), (8, 9, 3)]
    for (i, j, gap) in pairs:
        for r in (0, 1):
            a, b = rows[i][r][-1], rows[j][r][0]
            if a["roof"] == "tile" or b["roof"] == "tile":
                continue
            ha, hb = a["floors"] * FLOOR_H, b["floors"] * FLOOR_H
            if abs(ha - hb) > 1:
                continue
            Y = a["Y"] + (5.5 if a["facing"] == "S" else -5.5)
            Q.put("SM_OQ_Plank%d" % gap, (a["X1"] + b["X0"]) / 2, Y, PAVE + ha + 101, 90, folder="RoofRoutes")
            L.bridges.append(Q.w((a["X1"] + b["X0"]) / 2, Y))


def exit_compound(L):
    rnd = random.Random(3)
    m, a = sites.exit_building()
    b = dict(x=-1200.0, y=-1200.0, yaw=0)
    L.put("SM_OQ_Hospital", b["x"], b["y"], 0, 0, tint=7, tags=("Climbable",), folder="Exit")
    for (lx, ly, lz, lyaw, h) in a["ladders"]:
        gx, gy = local_to_world(b, lx, ly)
        L.ladders.append((gx, gy, lz, lyaw, h))
    R = 3000.0
    for k in range(4):                  # wall with a powered gate in the middle of the north and south side
        gate = k % 2 == 0
        spots = [(-2500, "SM_OQ_BlastWall10"), (-1500, "SM_OQ_BlastWall10"), (1500, "SM_OQ_BlastWall10"), (2500, "SM_OQ_BlastWall10")]
        spots += [(-600, "SM_OQ_BlastWall7"), (600, "SM_OQ_BlastWall7")] if gate else [(-500, "SM_OQ_BlastWall10"), (500, "SM_OQ_BlastWall10")]
        for (t, mesh) in spots:
            dx = {(-600): -50, 600: 50}.get(t, 0) if gate else 0
            t2 = t + dx if gate and abs(t) == 600 else t
            x, y = rot(t2, R, k)
            L.put(mesh, x, y, 0, 90 * k, tags=("NoParkour",), folder="Exit")
        if gate:
            x, y = rot(0, R, k)
            L.gates.append(dict(x=x, y=y, z=0.0, yaw=90 * k, mesh="SM_OQ_SteelGate", up=345.0))
            for t in (-330, 330):
                x, y = rot(t, R + 60, k)
                L.put("SM_OQ_LampPost", x, y, 0, 90 * k + 180, folder="Lamps")
                lx, ly = rot(t, R + 158, k)
                L.lamps.append(dict(x=lx, y=ly, z=415, kind="post", flicker=False, warm=False))
        for (t, r, mesh, yaw) in ((-1900, 2450, "SM_OQ_Container", 0), (1650, 2300, "SM_OQ_Car", 35), (900, 2500, "SM_OQ_Barrier", 10), (-800, 2300, "SM_OQ_Barrier", -20), (2400, 1700, "SM_OQ_Crates", 0), (300, 2050, "SM_OQ_Dumpster", 0),
                                  (-2300, 1500, "SM_OQ_RubblePile", 30)):
            x, y = rot(t, r, k)
            L.put(mesh, x, y, 0, yaw + 90 * k, tint=rnd.randrange(8), folder="Exit", tags=("Climbable",) if "Container" in mesh else ())
        x, y = rot(-1100, 2150, k)
        L.put("SM_OQ_FireBarrel", x, y, 0, 0, folder="Exit")
        L.fires.append((x, y, 95.0))
        x, y = rot(0, 2150, k)
        L.zones.append(dict(area="Plaza", x=x, y=y, z=130.0, yaw=90 * k, ex=2300, ey=600, pop=5, max=9))
    for f, pop in enumerate((5, 4, 4, 3, 5, 4, 3, 4, 3)):
        L.zones.append(dict(area="Guard" if f in (0, 4, 7) else "Apartment", x=0.0, y=0.0, z=f * FLOOR_H + 120, yaw=0, ex=1050, ey=1050, pop=pop, max=pop + 2))
    L.extraction = dict(x=0.0, y=0.0, z=9 * FLOOR_H + 14 + 395)


def ground():
    """Streets, block plinths, yards and the exit yard as one mesh (world coordinates)."""
    m = kit.Mesh()
    E = 15500
    n = 10
    for i in range(n):
        for j in range(n):
            x0, y0, x1, y1 = (-E + 2 * E * i / n, -E + 2 * E * j / n, -E + 2 * E * (i + 1) / n, -E + 2 * E * (j + 1) / n)
            m.poly([(x0, y0, 0), (x1, y0, 0), (x1, y1, 0), (x0, y1, 0)], "Cobble", None, True)
    m.box(-2985, -2985, -10, 2985, 2985, 1.5, "Asphalt", True)
    L = Level()
    for k in range(4):
        Q = Quarter(L, k)

        def slab(X0, Y0, X1, Y1, z0, z1, slot):
            a, b = Q.w(X0, Y0), Q.w(X1, Y1)
            m.box(min(a[0], b[0]), min(a[1], b[1]), z0, max(a[0], b[0]), max(a[1], b[1]), z1, slot)
        for (x0, y0, x1, y1, kind) in BLOCKS:
            rs, rn = (0.9 if y0 in (34, 74) else 0.6), (0.9 if y1 in (68, 99) else 0.7)
            slab(x0, y0 - rs, x1, y1 + rn, -10, PAVE, "Pavement")
            g0, g1 = y0 + 11, y1 - 11
            slab(x0, g0, x1, g1, 0, PAVE + 1, "Concrete" if kind == "double" else "Cobble")
        x0, y0, x1, y1 = SITE
        slab(x0, y0, x1, y1, -10, PAVE, "Pavement")
        slab(-10, 105.2, 174.0, 106, -10, PAVE, "Pavement")
    return m


def build_level():
    L = Level()
    for k in range(4):
        quarter(L, k)
    exit_compound(L)
    L.put("SM_OQ_Ground", 0, 0, 0, 0, folder="Ground")
    return L


def all_meshes():
    """name -> function returning the kit mesh."""
    out = {n: (lambda s=s: kit.shell(s)) for n, s in SHELLS.items()}
    out.update({n: (lambda s=s: kit.house(s)) for n, s in HOUSES.items()})
    out.update({n: (lambda a=a: sites.passage(*a)) for n, a in PASSAGES.items()})
    out.update({n: (lambda f=f: f()[0]) for n, f in SITE_BUILDERS})
    out["SM_OQ_Hospital"] = lambda: sites.exit_building()[0]
    out.update(PROPS)
    out["SM_OQ_Ground"] = ground
    return out


def main(out):
    import cv2
    import numpy as np
    os.makedirs(out, exist_ok=True)
    L = build_level()
    fns = all_meshes()
    used = sorted({i["mesh"] for i in L.items} | {g["mesh"] for g in L.gates})
    cache = {n: fns[n]() for n in used}
    # ---- height map: highest surface seen from above (visual roofs, awnings, tarps, balconies)
    N, E = 2048, 15500.0
    S = 4
    hm = np.zeros((N, N), np.float32)
    skip = ("Cables", "Laundry", "Lamp", "Tree")
    for it in L.items:
        if any(s in it["mesh"] for s in skip) or it["mesh"] == "SM_OQ_Ground":
            continue
        a = math.radians(it["yaw"])
        c, s = math.cos(a), math.sin(a)
        polys = []
        for vs in cache[it["mesh"]].col + [p[0] for p in cache[it["mesh"]].polys if p[1] == "Fabric"]:
            n = kit.cross(kit.sub(vs[1], vs[0]), kit.sub(vs[2], vs[0]))
            if n[2] > 1e-3 * (abs(n[0]) + abs(n[1])) and n[2] > 0:
                polys.append((sum(v[2] for v in vs) / len(vs) + it["z"], [(it["x"] + v[0] * c - v[1] * s, it["y"] + v[0] * s + v[1] * c) for v in vs]))
        if not polys:
            continue
        P = np.array([q for _, vs in polys for q in vs])
        lo = np.floor((P.min(0) + E) / (2 * E) * N).astype(int) - 1
        hi = np.ceil((P.max(0) + E) / (2 * E) * N).astype(int) + 1
        lo, hi = np.clip(lo, 0, N - 1), np.clip(hi, 1, N)
        tile = np.zeros((hi[1] - lo[1], hi[0] - lo[0]), np.float32)
        for z, vs in sorted(polys, key=lambda p: p[0]):
            q = ((np.array(vs) + E) / (2 * E) * N - lo) * 16
            cv2.fillConvexPoly(tile, np.round(q).astype(np.int32), float(z), cv2.LINE_8, 4)
        t = hm[lo[1]:hi[1], lo[0]:hi[0]]
        np.maximum(t, tile, out=t)
    v = np.clip(hm / 4000 * 65535, 0, 65535).astype(np.uint16)
    cv2.imwrite(os.path.join(out, "oq_height.png"), np.dstack([np.zeros_like(v), v & 255, v >> 8]).astype(np.uint8))  # R = high byte, G = low byte
    # ---- plan picture
    im = np.dstack([np.clip(60 + hm / 14, 0, 255)] * 3).astype(np.uint8)
    im[hm < 5] = (70, 60, 50)
    px = lambda x, y: (int((x + E) / (2 * E) * N), int((y + E) / (2 * E) * N))
    for b in L.buildings:
        if b["kind"] != "shell":
            p = np.array([px(*local_to_world(b, *q)) for q in ((60, 60), (b["w"] - 60, 60), (b["w"] - 60, DEPTH - 60), (60, DEPTH - 60))])
            cv2.polylines(im, [p], True, (90, 200, 90) if b["kind"] == "house" else (200, 160, 40), 3)
    for l in L.lamps:
        cv2.circle(im, px(l["x"], l["y"]), 4, (60, 200, 255), -1)
    for l in L.ladders:
        cv2.circle(im, px(l[0], l[1]), 5, (255, 80, 255), -1)
    for z in L.zones:
        cv2.circle(im, px(z["x"], z["y"]), 3, (40, 40, 220), 1)
    for s in L.spawns:
        cv2.circle(im, px(s["x"], s["y"]), 11, [(255, 90, 60), (60, 220, 60), (60, 60, 255), (0, 220, 255)][s["team"]], -1)
    for s in L.stations:
        cv2.drawMarker(im, px(s["x"], s["y"]), (0, 255, 255), cv2.MARKER_STAR, 34, 4)
    for g in L.gates:
        cv2.circle(im, px(g["x"], g["y"]), 9, (0, 140, 255), -1)
    cv2.imwrite(os.path.join(out, "oq_plan.png"), im)
    data = dict(items=L.items, ladders=L.ladders, glass=L.glass, lamps=L.lamps, spawns=L.spawns, zones=L.zones, stations=L.stations, gates=L.gates, fires=L.fires,
                extraction=L.extraction, half=E, height_max=4000.0)
    with open(os.path.join(out, "oq_level.json"), "w") as f:
        json.dump(data, f)
    print("items %d, meshes %d, houses %d, shells %d, ladders %d, glass %d, lamps %d, zones %d (population %d), bridges %d" % (
        len(L.items), len(used), sum(b["kind"] == "house" for b in L.buildings), sum(b["kind"] == "shell" for b in L.buildings), len(L.ladders), len(L.glass), len(L.lamps),
        len(L.zones), sum(z["pop"] for z in L.zones), len(L.bridges)))
    print("polygons placed: %.1f M" % (sum(len(cache[i["mesh"]].polys) for i in L.items) / 1e6))


if __name__ == "__main__":
    main(sys.argv[1])
