"""
LAST EXIT - Grayhollow, a mill town the forest has taken back: the plan (pure Python). `python3 layout.py <out_dir>` writes
fc_level.json (what the Unreal builder places), fc_height.png (16-bit height of ground and roofs: rain stops there),
terrain.npz (ground mesh with paint) and fc_plan.png.

Four teams start in the woods at the corners. Each has the same distances: 60 m of forest, a cabin row on the old logging
road, two or three blocks of the town with a landmark that hides a generator, the ring road, and the walled hospital in the
middle. The quarters differ in everything else. Units: metres in the plan, centimetres in the output. A quarter's local
frame has X from the outer corner to the ring road and Y from the ring road to the edge of the map (174 x 106 m).
"""
import json
import math
import os
import random
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402
import town  # noqa: E402
town.install()                 # before anything else takes parts out of kit
import machines  # noqa: E402
import porch  # noqa: E402
import landmarks  # noqa: E402
import sites  # noqa: E402

FLOOR_H, DEPTH, PAVE, HALF = kit.FLOOR_H, 1100, 12.0, 14000.0
E, OUTER = 15500.0, 21500.0

# (x0, y0, x1, y1) of the built blocks; "double": two rows back to back, "south": one row looking to -Y
BLOCKS = [(92, 4, 126, 29, "double"), (130, 4, 171, 29, "double"), (126, 36, 171, 62, "double"), (52, 4, 84, 29, "double"), (50, 38, 80, 49, "south")]
SITE = (86, 37, 121, 71)
ROADS = [((0, 32.5), (174, 32.5), 6.4), ((88, 0), (88, 106), 5.4), ((123.5, 32), (123.5, 106), 4.6), ((-35, 76), (174, 76), 5.2), ((128, 0), (128, 32), 3.2)]
TRAILS = [((3, 99), (20, 88), (34, 77)), ((9, 101), (26, 60), (50, 34)), ((20, 88), (24, 50), (30, 20), (50, 14)), ((60, 104), (70, 90), (76, 77)), ((104, 104), (100, 88), (96, 77)), ((148, 104), (150, 90), (146, 77)),
          ((26, 60), (46, 56), (82, 57)), ((30, 20), (34, 4), (50, 1))]
CABINS = [(40, 81, 0), (58, 82, 0), (108, 81, 0), (140, 82, 0), (158, 81, 0), (18, 40, 90), (36, 52, 180), (13, 66, 170), (112, 97, 10), (74, 96, 0)]
SPAWNS = [(4, 95), (11, 100), (3, 86)]
BLOCKAGES = [("tree", 60, 32.5, 70), ("cars", 104, 32, 0), ("barriers", 140, 32.5, 90), ("tree", 88, 52, 20), ("cars", 88, 16, 90), ("tree", 123.5, 84, 15), ("barriers", 123.5, 50, 0), ("tree", 24, 76, 80), ("cars", 52, 76, 0), ("tree", 96, 76, 105),
             ("fence", 128, 16, 0), ("tree", 160, 76, 85), ("cars", 158, 32.5, 0), ("tree", 20, 32.5, 95)]

SHELLS, HOUSES, PASSAGES = {}, {}, {}


def catalogue():
    seed = 100
    for style, floors, roofs, grounds in (("plaster", (3, 4), ("tile", "flat"), ("shop", "door", "shop")), ("siding", (2, 3), ("tile",), ("door", "door", "shop")),
                                          ("brick", (3, 5), ("flat", "tile"), ("shop", "door", "garage")), ("modern", (4, 6), ("flat",), ("door", "shop", "door"))):
        for corner in ("", "L", "R"):
            for w in ((800, 900, 1000, 1100, 1200) if not corner else (1000, 1200)):
                seed += 7
                r = random.Random(seed)
                g = r.choice(grounds)
                SHELLS["SM_FC_%s%d%s" % (style.capitalize(), w // 100, corner)] = dict(w=w, d=DEPTH, floors=r.randint(*floors), style=style, corner=corner, roof=r.choice(roofs), seed=seed, lit=0.0,
                                                                                      ground=g if w >= 900 or g != "garage" else "door")
    for i, (w, F, corner, style) in enumerate(((900, 3, "", "plaster"), (1000, 4, "", "modern"), (1100, 3, "", "brick"), (1200, 4, "", "brick"), (1000, 3, "L", "brick"), (1000, 4, "R", "plaster"),
                                               (1200, 4, "L", "modern"), (1200, 3, "R", "brick"))):
        ops = {"f": [], "b": [], "l": [], "r": []}
        for f in range(F):
            for u in (w * 0.2, w * 0.5, w * 0.8):
                ops["f"].append(dict(floor=f, u=u, kind="door" if f == 0 and u == w * 0.5 else "window", glass=(f * 3 + int(u / 100)) % 3 == 0))
                if u != w * 0.2 or f:       # the stair side of the back wall stays closed on the ground floor
                    ops["b"].append(dict(floor=f, u=u, kind="door" if f == 0 and u == w * 0.5 else "window", glass=f % 2 == 1))
            if corner in ("L", "C"):
                ops["l"] += [dict(floor=f, u=250, kind="window", glass=f == 1), dict(floor=f, u=850, kind="window", glass=f == 2)]
            if corner in ("R", "C"):
                ops["r"] += [dict(floor=f, u=170, kind="window", glass=f == 2), dict(floor=f, u=920, kind="window", glass=False)]
        HOUSES["SM_FC_House%d%s%d%s" % (w // 100, corner, F, "s" if style == "siding" else "")] = dict(w=w, d=DEPTH, floors=F, style=style, corner=corner, openings=ops, flat=True, seed=900 + i * 13, sign=(i * 5) % 14 if i % 2 and corner != "C" else None)
    # white weatherboard houses with a veranda in the woods (porch.py); W: with a closed gabled wing
    for i, (name, w, wing, works) in enumerate((("Farm9", 900, False, False), ("Farm11", 1100, False, False), ("Farm9W", 900, True, False), ("Farm11W", 1100, True, True))):
        ops = {"f": [], "b": [], "l": [], "r": []}
        for f in range(2):
            for u in (w * .2, w * .5, w * .8):
                ops["f"].append(dict(floor=f, u=u, kind="door" if f == 0 and u == w * .5 else "window", glass=False))
                if u != w * .2 or f: ops["b"].append(dict(floor=f, u=u, kind="door" if f == 0 and u == w * .5 else "window", glass=False))
            ops["l"] += [dict(floor=f, u=250, kind="window", glass=False), dict(floor=f, u=850, kind="window", glass=False)]
            if not wing: ops["r"] += [dict(floor=f, u=170, kind="window", glass=False), dict(floor=f, u=920, kind="window", glass=False)]
        HOUSES["SM_FC_" + name] = dict(w=w, d=DEPTH, floors=2, style="farm", corner="C", openings=ops, flat=True, seed=4242 + i * 17, wing=wing, works=works, roof="gable")
    for i, (F, style) in enumerate(((3, "plaster"), (4, "brick"))):
        PASSAGES["SM_FC_Passage%d" % F] = (300, F, style, 60 + i)


catalogue()
SITE_BUILDERS = [("SM_FC_ClockTower", landmarks.clock_tower, (7, 7)), ("SM_FC_Factory", sites.factory, (30, 20)), ("SM_FC_Church", sites.church, (26, 13)), ("SM_FC_MarketHall", sites.bazaar, (36, 13))]
KIT_PROPS = {
    "SM_FC_LampWall": sites.lamp_wall, "SM_FC_Dumpster": sites.dumpster, "SM_FC_Container": sites.container, "SM_FC_FireBarrel": sites.fire_barrel, "SM_FC_RubblePile": lambda: sites.rubble_pile(1),
    "SM_FC_YardWall3": lambda: sites.gate_wall(300), "SM_FC_YardGate3": lambda: sites.gate_wall(300, 320, 170), "SM_FC_BlastWall10": lambda: sites.compound_wall(1000), "SM_FC_BlastWall7": lambda: sites.compound_wall(700),
    "SM_FC_FireEscape3": lambda: landmarks.fire_escape(3), "SM_FC_FireEscape4": lambda: landmarks.fire_escape(4), "SM_FC_Genset": landmarks.genset, "SM_FC_GensetTrailer": lambda: landmarks.genset(True),
    "SM_FC_ClockMovement": landmarks.clock_movement, "SM_FC_Repeater": landmarks.repeater, "SM_FC_SawLine": landmarks.sawmill_line, "SM_FC_Cables5": lambda: sites.street_cables(500, 1), "SM_FC_Cables6": lambda: sites.street_cables(600, 2),
    "SM_FC_Plank4": lambda: sites.plank_bridge(400), "SM_FC_Plank3": lambda: sites.plank_bridge(300)}


def steel_gate():
    m = kit.Mesh()
    m.box(-205, -9, 0, 205, 9, 330, "Metal", True, False)
    for i in range(20):
        m.box(-203 + i * 20.5, -7 if i % 2 else -9, 4, -183 + i * 20.5, 7 if i % 2 else 9, 326, "Metal", False)
    for z in (0, 160, 318):
        m.box(-205, -11, z, 205, 11, z + 12, "Rust", False)
    return m


KIT_PROPS["SM_FC_SteelGate"] = steel_gate
MACHINES = {"SM_FC_PowerBox": machines.cabinet, "SM_FC_PowerLever": machines.lever, "SM_FC_RoofRack": machines.roof_rack, "SM_FC_Helicopter": machines.helicopter, "SM_FC_HeliRotor": machines.rotor, "SM_FC_HeliTailRotor": lambda: machines.rotor(False)}      # used by the game code
KIT_PROPS.update(MACHINES)
KIT_PROPS.update({"SM_FC_TarpFenceA": lambda: porch.tarp_fence(1), "SM_FC_TarpFenceB": lambda: porch.tarp_fence(2), "SM_FC_TarpFenceC": lambda: porch.tarp_fence(3), "SM_FC_Lumber": porch.lumber, "SM_FC_SlabsA": lambda: porch.slabs(1), "SM_FC_SlabsB": lambda: porch.slabs(2)})


class Level:
    def __init__(self):
        for k in ("items", "ladders", "glass", "lamps", "spawns", "zones", "stations", "gates", "fires", "bridges", "buildings", "slabs", "clear", "room_lights", "yards", "taken"):
            setattr(self, k, [])

    def put(self, mesh, x, y, z=0.0, yaw=0.0, tint=None, tags=(), folder="Props", pitch=0.0, roll=0.0, scale=1.0, ground=False):
        """ground: z is above the terrain (which is known only once everything stands)."""
        self.items.append(dict(mesh=mesh if mesh.startswith("SM_") else "SM_FC_" + mesh, x=x, y=y, z=z, yaw=yaw % 360, tint=tint, tags=list(tags), folder=folder, pitch=pitch, roll=roll, scale=scale, ground=ground))


def rot(x, y, k):
    for _ in range(k % 4):
        x, y = -y, x
    return x, y


class Quarter:
    def __init__(self, L, k):
        self.L, self.k = L, k

    def w(self, X, Y):
        return rot(-HALF + X * 100, 3400 + Y * 100, self.k)

    def put(self, mesh, X, Y, z=0.0, yaw=0.0, **kw):
        self.L.put(mesh, *self.w(X, Y), z, yaw + 90 * self.k, **kw)


def fill(length, rnd):
    """Widths (m) of a row: corner building, middles, corner building; sometimes a 3 m passage."""
    for _ in range(4000):
        out = [rnd.choice((10, 12)), rnd.choice((10, 12))]
        rest, mid = length - sum(out), []
        if rest >= 13 and rnd.random() < 0.8:
            mid.append(3); rest -= 3
        while rest >= 8:
            c = [c for c in range(8, 13) if rest - c == 0 or rest - c >= 8]
            if not c:
                break
            mid.append(rnd.choice(c)); rest -= mid[-1]
        if rest == 0:
            rnd.shuffle(mid)
            return [out[0]] + mid + [out[1]]
    raise RuntimeError("cannot fill %s" % length)


def seg(p, a, b):
    """Distance of p to the line from a to b."""
    dx, dy = b[0] - a[0], b[1] - a[1]; t = max(0, min(1, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / ((dx * dx + dy * dy) or 1))); return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)


def taken_ground(L, x, y):
    """Is there a road, a block, a landmark, a spawn or another house at this world position (cm)?"""
    m = max(abs(x), abs(y))
    if m > E - 500 or m < 3700: return True
    for k in range(4):
        px, py = rot(x, y, 4 - k); px, py = (px + HALF) / 100, (py - 3400) / 100
        if any(x0 - 2 < px < x1 + 2 and y0 - 2 < py < y1 + 2 for (x0, y0, x1, y1, *_r) in BLOCKS + [SITE]): return True
        if any(seg((px, py), r, s) < wd / 2 + 1 for (r, s, wd) in ROADS): return True
        if any(math.dist((px, py), s) < 4 for s in SPAWNS): return True
    return any((x - a) ** 2 + (y - b) ** 2 < 260 ** 2 for a, b in L.taken)


def local_to_world(b, lx, ly):
    a = math.radians(b["yaw"])
    return b["x"] + lx * math.cos(a) - ly * math.sin(a), b["y"] + lx * math.sin(a) + ly * math.cos(a)


def place_building(L, name, x, y, yaw, rnd, folder, z=PAVE):
    spec = SHELLS.get(name) or HOUSES.get(name)
    F, w = (spec["floors"], spec["w"]) if spec else (PASSAGES[name][1], 300)
    b = dict(mesh=name, x=x, y=y, yaw=yaw % 360, w=w, d=DEPTH, floors=F, z=z, kind="house" if name in HOUSES else "shell" if name in SHELLS else "passage", roof=(spec or {}).get("roof", "flat"))
    L.buildings.append(b)
    L.put(name, x, y, z, yaw, tint=rnd.randrange(8), tags=("Climbable",), folder="Buildings/" + folder)
    if b["kind"] == "house":
        for s, ops in spec["openings"].items():
            for o in ops:
                if o.get("glass") and o["kind"] == "window" and rnd.random() < 0.16:   # the other panes are long gone
                    u, v = o["u"], -12
                    gx, gy = local_to_world(b, *{"f": (u, -v), "b": (w - u, DEPTH + v), "l": (-v, DEPTH - u), "r": (w + v, u)}[s])
                    L.glass.append((gx, gy, z + o["floor"] * FLOOR_H + 195, yaw + (0 if s in "fb" else 90), 112, 204))
        for f in range(F):
            cx, cy = local_to_world(b, w / 2, DEPTH / 2)
            L.zones.append(dict(area="Apartment", x=cx, y=cy, z=z + f * FLOOR_H + 120, yaw=yaw, ex=w / 2 - 120, ey=DEPTH / 2 - 120, pop=1 if (f + w // 100) % 2 else 2, max=3))
            if spec.get("flat"):                  # the furnished flat (interior.py, build_interiors.py), drawn only from near
                full = "%s_I%d" % (name, f); L.put(full, x, y, z, yaw, folder="Interiors"); L.items[-1]["cull"] = 4200
                import interior as IN
                for lx, ly, lz in IN.interior(spec, f)[2]: gx, gy = local_to_world(b, lx, ly); L.room_lights.append((gx, gy, z + lz))
                continue
            # what people left behind, scanned: along the party walls, out of the way
            for _ in range(2):
                m = rnd.choice(("Carton", "Chair", "PlasticCrate", "TrashBag", "Carton", "CrateC"))
                px, py = local_to_world(b, rnd.uniform(70, 130) if rnd.random() < .5 else rnd.uniform(w * .36, w * .42), rnd.choice((rnd.uniform(60, 110), rnd.uniform(DEPTH - 110, DEPTH - 60))))
                L.put(m, px, py, z + f * FLOOR_H + 1, rnd.uniform(0, 360), folder="Interiors")
    return b


def row(Q, x0, x1, yfront, facing, rnd, folder, houses=0.42):
    """Buildings side by side; facing 'S': fronts look to -Y (local), 'N': to +Y."""
    widths, out, cur, n_house = fill(int(x1 - x0), rnd), [], x0, 0
    for i, wd in enumerate(widths):
        first, last = i == 0, i == len(widths) - 1
        corner = ("L" if first else "R") if (first or last) and facing == "S" else ("R" if first else "L") if first or last else ""
        if wd == 3:
            name = rnd.choice(sorted(PASSAGES))
        else:
            hs = [n for n, s in HOUSES.items() if s["w"] == wd * 100 and s["corner"] == corner]
            ss = [n for n, s in SHELLS.items() if s["w"] == wd * 100 and s["corner"] == corner]
            want = hs and (rnd.random() < houses or (last and n_house == 0))
            name = rnd.choice(hs) if want else rnd.choice([s for s in ss if not out or s != out[-1]["mesh"]] or ss)
            n_house += bool(want)
        px, py = Q.w(cur, yfront) if facing == "S" else Q.w(cur + wd, yfront)
        b = place_building(Q.L, name, px, py, (0 if facing == "S" else 180) + 90 * Q.k, rnd, folder)
        b.update(X0=cur, X1=cur + wd, Y=yfront, facing=facing)
        out.append(b); cur += wd
    return out


def zone(Q, area, X, Y, ex, ey, pop, mx):
    x, y = Q.w(X, Y)
    return dict(area=area, x=x, y=y, z=130.0, yaw=90 * Q.k, ex=ex * 100, ey=ey * 100, pop=pop, max=mx)


def quarter(L, k):
    Q, rnd, same, F = Quarter(L, k), random.Random(700 + k * 19), random.Random(42), "Q%d" % k
    rows = {}
    for i, (x0, y0, x1, y1, kind) in enumerate(BLOCKS):
        rows[i] = [row(Q, x0, x1, y0, "S", rnd, F)] + ([row(Q, x0, x1, y1, "N", rnd, F)] if kind == "double" else [])
        L.slabs.append((*Q.w(x0 - 1.4, y0 - 1.6), *Q.w(x1 + 1.4, y1 + 1.6)))
        g0, g1 = y0 + 11, y1 - 11
        if kind == "double":
            gm = (g0 + g1) / 2
            for X, e in ((x0 + .3, "Gate"), (x1 - .3, same.choice(("Gate", "Wall")))):
                if g1 - g0 < 3.2:
                    Q.put("YardGate3" if e == "Gate" else "YardWall3", X, gm, PAVE, 90, tint=rnd.randrange(8), folder="Yards")
            L.zones.append(zone(Q, "Alley", (x0 + x1) / 2, gm, (x1 - x0) / 2 - 2, 1.0, 1 + same.randrange(2), 3))
            for _ in range(7):
                Q.put(rnd.choice(("TrashBag", "TrashBag", "TrashCan", "Tyre", "Carton", "PlasticCrate", "FernC", "BarrelB")), rnd.uniform(x0 + 3, x1 - 3), gm + rnd.choice((-1, 1)) * ((g1 - g0) / 2 - .4), PAVE, rnd.uniform(0, 360), folder="Yards")
    # white houses among the trees: a closed wing and a building site where there is room for it
    for i, (X, Y, yaw) in enumerate(CABINS):
        best = None; order = (("SM_FC_Farm11W", "SM_FC_Farm9W") if (i + k) % 2 else ("SM_FC_Farm9W", "SM_FC_Farm11W")) + ("SM_FC_Farm9", "SM_FC_Farm11")
        for t in range(900):                                    # the nearest free spot; the first tries want a wing
            far = 1.5 + t % 300 * .06; ang = rnd.uniform(0, 6.283); X1, Y1, yaw1 = X + far * math.cos(ang), Y + far * math.sin(ang), yaw + rnd.uniform(-12, 12)
            name = order[t // 300 if t < 600 else 2 + t % 2]; spec = HOUSES[name]; w = spec["w"] / 100; W = w + 6.8 if spec["wing"] else w; a = math.radians(yaw1)
            at = lambda lx, ly, w=w, a=a, X1=X1, Y1=Y1: (X1 + (lx - w / 2) * math.cos(a) - (ly - 5.5) * math.sin(a), Y1 + (lx - w / 2) * math.sin(a) + (ly - 5.5) * math.cos(a))
            pts = [Q.w(*at(x, y)) for x in (-.6, W * .25, W * .5, W * .75, W + .6) for y in (-4.4, -2, 1, 4, 8, 12.4)]
            if not any(taken_ground(L, *p) for p in pts): best = (name, a, yaw1, at, pts); break
        if not best: print("no room for cabin", k, i); continue
        name, a, yaw, at, pts = best; spec = HOUSES[name]; w = spec["w"] / 100; W = w + 6.8 if spec["wing"] else w
        L.taken += pts; px, py = Q.w(*at(0, 0)); b = place_building(L, name, px, py, yaw + 90 * k, rnd, "Cabins", porch.LIFT); w *= 100; W *= 100
        cx, cy = local_to_world(b, w / 2, DEPTH / 2); L.clear.append((cx, cy, 950)); L.yards.append([(*local_to_world(b, lx, ly), r) for lx, ly, r in ((w / 2, -330, 620), (W * .8, -420, 520), (w * .1, -420, 470), (w / 2, 1320, 330))])
        if spec["wing"]: L.clear.append((*local_to_world(b, w + 320, 200), 800))
        yard = [("TarpFenceA", -190, -560, 14), ("TarpFenceB", 190, -640, -4), ("Lumber", W + 260, -260, 80), ("SlabsA", w * .5 + 420, -760, 20), ("SlabsB", -330, 130, 70), ("CrateA", w - 80, -400, 24), ("BarrelB", -110, 60, 0), ("HandTruck", -120, 560, 20), ("PicnicTable", w * .5 - 420, 1500, 10)]
        if spec["works"]: yard += [("TarpFenceC", w + 330, -640, 3), ("TarpFenceA", w + 700, -600, -8), ("RubblePile", W + 330, 420, 0)]
        elif spec["wing"]: yard += [("TarpFenceC", W + 90, -480, 60)]
        for (m, lx, ly, q) in rnd.sample(yard[:9], 6) + yard[9:]:
            x, y = local_to_world(b, lx, ly); L.put(m, x, y, 0, b["yaw"] + q + rnd.uniform(-6, 6), folder="Cabins", ground=True)
        L.zones.append(dict(area="Shanty", x=cx, y=cy, z=130, yaw=b["yaw"], ex=w / 2 + 450, ey=1000, pop=2, max=4))
    # landmark with the generator
    x0, y0, x1, y1 = SITE
    name, fn, dims = SITE_BUILDERS[k]
    ox, oy = (x0 + x1) / 2 - dims[0] / 2, (y0 + y1) / 2 - dims[1] / 2
    if "Factory" in name:
        ox, oy = x0 + 2.5, y0 + 7
    if "Church" in name:
        ox += 2
    b = dict(zip("xy", Q.w(ox, oy)), yaw=90 * k % 360)
    L.put(name, b["x"], b["y"], PAVE, b["yaw"], tint=k, tags=("Climbable",), folder="Landmarks")
    L.slabs.append((*Q.w(ox - 2, oy - 2), *Q.w(ox + dims[0] + 2, oy + dims[1] + 2)))
    a = fn()[1]
    for (lx, ly, lz, lyaw, h) in a["ladders"]:
        L.ladders.append((*local_to_world(b, lx, ly), PAVE + lz, b["yaw"] + lyaw, h))
    for (mesh, lx, ly, lz, lyaw) in a["props"]:             # machines and clutter inside: seen only from nearby
        L.put(mesh, *local_to_world(b, lx, ly), PAVE + lz, b["yaw"] + lyaw, folder="Landmarks", tint=k)
        L.items[-1]["cull"] = 7500
    gx, gy, gz, gyaw, gh = a["generator"]
    wx, wy = local_to_world(b, gx, gy)
    L.stations.append(dict(x=wx, y=wy, z=PAVE + gz, yaw=(b["yaw"] + gyaw) % 360, h=gh, name=name[6:]))
    L.zones.append(zone(Q, "Guard", ox + dims[0] / 2, oy + dims[1] / 2, max(2.5, dims[0] / 2 - 2), max(2.5, dims[1] / 2 - 2), 5, 7))
    L.zones.append(zone(Q, "Plaza", (x0 + x1) / 2, (y0 + y1) / 2, 17, 16, 4, 7))
    for (m, X, Y, yaw) in (("StreetLamp", x0 + 3, y0 + 3, 0), ("StreetLamp", x1 - 3, y1 - 3, 90), ("Bench", x0 + 6, y0 + 2.4, 180), ("Bench", x1 - 7, y0 + 2.4, 180), ("Payphone", x0 + 1.2, y0 + 9, 90), ("Hydrant", x1 - 2, y0 + 1, 0),
                           ("CrateB", x1 - 3, y1 - 8, 30), ("Car", x0 + 5, y1 - 4, 74)):
        Q.put(m, X, Y, 130 if m == "Payphone" else 0, yaw, folder="Landmarks", ground=True)

    dressing(Q, rows, rnd, same)
    for (X, Y) in SPAWNS:
        x, y = Q.w(X, Y)
        L.spawns.append(dict(team=k, x=x, y=y, z=105.0, yaw=(-35 + 90 * k) % 360))
        L.clear.append((x, y, 330))
    for (X, Y, ex, ey, pop) in ((30, 88, 12, 9, 2), (40, 64, 11, 8, 2), (14, 50, 9, 14, 2), (66, 98, 14, 7, 2), (116, 97, 14, 7, 2), (156, 97, 13, 7, 2), (38, 16, 9, 12, 2), (10, 14, 8, 12, 2), (62, 62, 14, 8, 2), (148, 69, 14, 4, 1)):
        L.zones.append(zone(Q, "Yard", X, Y, ex, ey, pop, pop + 2))


_plain = {}


def plain(name):
    """Nothing (balcony, bay) sticks out where the fire escape hangs."""
    if name not in _plain:
        s = SHELLS[name]
        _plain[name] = not any(v[1] < -55 and v[2] > FLOOR_H and abs(v[0] - s["w"] / 2) < 330 for p in kit.shell(s).polys for v in p[0])
    return _plain[name]


def dressing(Q, rows, rnd, same):
    L = Q.L
    for (kind, X, Y, yaw) in BLOCKAGES:
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        if kind == "tree":                       # came down over the road years ago
            t = rnd.choice(("Snag", "FirD", "Snag"))
            H, r = {"Snag": (13.5, 30), "FirD": (18.5, 34)}[t]
            Q.put(t, X - c * H * .42, Y - s * H * .42, r + 18, yaw, pitch=-88.5 + rnd.uniform(0, 1.2), folder="Blockages", ground=True)
            Q.put("Roots", X - c * (H * .42 + .7), Y - s * (H * .42 + .7), 40, yaw + 90, roll=62, scale=.8, folder="Blockages", ground=True)
            Q.put("LogA", X + s * 2.6, Y - c * 2.6, 6, yaw + rnd.uniform(-30, 30), folder="Blockages", ground=True)
        elif kind == "cars":
            Q.put("Car", X, Y, 0, yaw + rnd.uniform(-25, 25) + 60, folder="Blockages", ground=True)
            Q.put("Car", X + 4.6 * c - .8 * s, Y + 4.6 * s + .8 * c, 0, yaw + 90 + rnd.uniform(-14, 14), folder="Blockages", ground=True)
        elif kind == "barriers":
            for i, t in enumerate((-2.1, 0, 2.1)):
                Q.put(("Barrier", "BarrierB", "Barrier")[i], X - s * t + rnd.uniform(-.3, .3), Y + c * t, 0, yaw + 90 + rnd.uniform(-12, 12), folder="Blockages", ground=True)
            fx, fy = Q.w(X + 2.2 * c, Y + 2.2 * s)
            L.put("FireBarrel", fx, fy, 0, 0, folder="Blockages", ground=True)
            L.fires.append((fx, fy, 95.0))
        elif kind == "fence":
            Q.put("YardGate3", X, Y, 0, yaw, folder="Blockages", ground=True)
    # power line along the main street, wires sagging between the poles
    for i, X in enumerate(range(8, 174, 24)):
        Q.put("Pole" if i % 2 else "PoleB", X, 28.6 if not (50 < X < 86 or X > 90) else 36.6 if X < 84 else 35.9, 0, 0, folder="Street", ground=True)
    n = 0
    for (x, y, yaw) in [(X, Y, yw) for X, yw in ((95, 0), (118, 0), (135, 0), (165, 0), (56, 0), (78, 0)) for Y in (30.4,)] + [(X, 34.9, 180) for X in (92, 112, 130, 150)] + [(X, 73.6, 180) for X in (90, 118)]:
        n += 1
        Q.put("StreetLamp", x, y, 0, yaw, folder="Lamps", ground=True)
        if n % 5 == 2:                           # a few still draw power from somewhere, badly
            wx, wy = Q.w(x, y)
            L.lamps.append(dict(x=wx, y=wy, z=420, kind="post", flicker=True, warm=True))
    for i, rs in rows.items():
        for r in rs:
            for j, b in enumerate(r):
                if b["kind"] == "passage":
                    continue
                N = b["facing"] == "N"
                for _ in range(rnd.randint(1, 3)):
                    m = rnd.choice(("TrashBag", "TrashBag", "TrashCan", "UtilityBox", "UtilityBoxB", "Bench", "FernB", "Carton", "CrateA", "Barrel", "FernC", "Tyre", "ShrubB"))
                    X = rnd.uniform(b["X0"] + 1, b["X1"] - 1)
                    if abs(X - (b["X0"] + b["X1"]) / 2) < 1.3:
                        continue
                    Q.put(m, X, b["Y"] + (.55 if N else -.55), PAVE, (0 if N else 180) + rnd.uniform(-8, 8), folder="Street")
                if j % 3 == 1:
                    Q.put("LampWall", b["X0"] + .6 if N else b["X1"] - .6, b["Y"], 372, 180 if N else 0, folder="Lamps")
    for (x, y, m, yaw) in ((112, 30.6, "Dumpster", 0), (146, 30.8, "Dumpster", 0), (70, 30.7, "Dumpster", 0), (103, 35.6, "Car", 4), (150, 34.4, "Car", 88), (72, 34.6, "Car", 92), (134, 30.4, "Car", 91), (12, 33.8, "Car", 80), (90.4, 84, "Car", 172), (68, 77.5, "Car", 86),
                           (120, 60, "Dumpster", 90), (126.4, 66, "Container", 90), (84.4, 34.2, "Hydrant", 0), (91, 30, "Payphone", 0), (45, 36, "Container", 24), (166, 72, "Container", 8), (100, 99, "Container", -30)):
        Q.put(m, x, y, 130 if m == "Payphone" else 0, yaw + rnd.uniform(-4, 4), tint=rnd.randrange(8), folder="Street", ground=True, tags=("Climbable",) if m == "Container" else ())
    for (X, Y, ex, ey, p) in ((30, 32.5, 18, 2.6, 2), (68, 32.5, 14, 2.6, 3), (106, 32.5, 13, 2.6, 3), (150, 32.5, 18, 2.6, 3), (88, 15, 2, 12, 2), (88, 88, 2, 12, 1), (123.5, 54, 1.8, 14, 2), (30, 76, 14, 2.4, 1), (70, 76, 14, 2.4, 2), (110, 76, 14, 2.4, 2), (150, 76, 16, 2.4, 2)):
        L.zones.append(zone(Q, "Street", X, Y, ex, ey, p, p + 2))
    # ways up: steel fire escapes to flat roofs where the facade is plain, planks over the narrow gap between two blocks
    done = 0
    for i, rs in rows.items():
        for r in reversed(rs):
            c = [b for b in r if b["kind"] == "shell" and b["roof"] == "flat" and b["floors"] in (3, 4) and plain(b["mesh"])]
            if not c or done > 3:
                continue
            b = c[0]
            Q.put("FireEscape%d" % b["floors"], (b["X0"] + b["X1"]) / 2, b["Y"], PAVE, 0 if b["facing"] == "S" else 180, folder="FireEscapes", tags=("Climbable",))
            done += 1
            break
    for r in (0, 1):
        a, b = rows[0][r][-1], rows[1][r][0]
        if "flat" == a["roof"] == b["roof"] and a["floors"] == b["floors"]:
            Y = a["Y"] + (5.5 if a["facing"] == "S" else -5.5)
            Q.put("Plank4", (a["X1"] + b["X0"]) / 2, Y, PAVE + a["floors"] * FLOOR_H + 101, 90, folder="RoofRoutes")
            L.bridges.append(Q.w((a["X1"] + b["X0"]) / 2, Y))


def exit_compound(L):
    rnd = random.Random(3)
    a = sites.exit_building()[1]
    b = dict(x=-1200.0, y=-1200.0, yaw=0)
    L.put("Hospital", b["x"], b["y"], 0, 0, tint=7, tags=("Climbable",), folder="Exit")
    for (lx, ly, lz, lyaw, h) in a["ladders"]:
        L.ladders.append((*local_to_world(b, lx, ly), lz, lyaw, h))
    R = 3000.0
    for k in range(4):                  # wall with a powered gate in the middle of the north and south side
        gate = k % 2 == 0
        spots = [(t, "BlastWall10") for t in (-2500, -1500, 1500, 2500)] + ([(-650, "BlastWall7"), (650, "BlastWall7")] if gate else [(-500, "BlastWall10"), (500, "BlastWall10")])
        for (t, mesh) in spots:
            L.put(mesh, *rot(t, R, k), 0, 90 * k, tags=("NoParkour",), folder="Exit")
        if gate:
            x, y = rot(0, R, k)
            L.gates.append(dict(x=x, y=y, z=0.0, yaw=90 * k, mesh="SM_FC_SteelGate", up=345.0))
            for t in (-330, 330):
                L.put("StreetLamp", *rot(t, R + 90, k), 0, 90 * k + 180, folder="Lamps")
                x, y = rot(t, R + 96, k)
                L.lamps.append(dict(x=x, y=y, z=420, kind="post", flicker=False, warm=False))
        for (t, r, mesh, yaw) in ((-1900, 2450, "Container", 0), (1650, 2300, "Car", 35), (900, 2500, "Barrier", 10), (-800, 2300, "BarrierB", -20), (2400, 1700, "CrateB", 0), (2330, 1760, "CrateA", 40), (300, 2050, "Dumpster", 0), (-2300, 1500, "RubblePile", 30),
                                  (-1500, 1700, "Bed", 20), (1300, 1650, "Desk", 70), (500, 2700, "TrashBag", 0), (-300, 2350, "Tyre", 0)):
            L.put(mesh, *rot(t, r, k), 0, yaw + 90 * k, tint=rnd.randrange(8), folder="Exit", tags=("Climbable",) if "Container" in mesh else ())
        x, y = rot(-1100, 2150, k)
        L.put("FireBarrel", x, y, 0, 0, folder="Exit")
        L.fires.append((x, y, 95.0))
        x, y = rot(0, 2150, k)
        L.zones.append(dict(area="Plaza", x=x, y=y, z=130.0, yaw=90 * k, ex=2300, ey=600, pop=5, max=9))
    for f, pop in enumerate((5, 4, 4, 3, 5, 4, 3, 4, 3)):
        L.zones.append(dict(area="Guard" if f in (0, 4, 7) else "Apartment", x=0.0, y=0.0, z=f * FLOOR_H + 120, yaw=0, ex=1050, ey=1050, pop=pop, max=pop + 2))
    L.extraction = dict(x=0.0, y=0.0, z=9 * FLOOR_H + 14 + 395)


def pavements(L):
    """Raised slabs under the blocks and landmarks."""
    m = kit.Mesh()
    for (a, b, c, d) in L.slabs:
        m.box(min(a, c), min(b, d), -40, max(a, c), max(b, d), PAVE, "Pavement")
    return m


def build_level():
    L = Level()
    for k in range(4):
        quarter(L, k)
    exit_compound(L)
    L.put("Pavements", 0, 0, 0, 0, folder="Ground")
    return L


def all_meshes(L=None):
    out = {n: (lambda s=s: kit.shell(s)) for n, s in SHELLS.items()}
    out.update({n: (lambda s=s: porch.farmhouse(s) if s["style"] == "farm" else kit.house(s)) for n, s in HOUSES.items()})
    out.update({n: (lambda a=a: sites.passage(*a)) for n, a in PASSAGES.items()})
    out.update({n: (lambda f=f: f()[0]) for n, f, _ in SITE_BUILDERS})
    out["SM_FC_Hospital"] = lambda: sites.exit_building()[0]
    out.update(KIT_PROPS)
    out["SM_FC_Pavements"] = lambda: pavements(L or build_level())
    return out


def roofs(L, shell):
    """Reasons to go up: every generator hangs on a breaker on the roof of the nearest house with a fire escape. Every fire
    escape is a way up (lamp at its foot, HUD marker while the street is full of gas). shell(mesh) -> that house's kit mesh."""
    out, ways, extra = [], [], []
    escapes = [it for it in L.items if "FireEscape" in it["mesh"]]
    for s in L.stations:                         # a generator without one near by gets its own
        if min(math.dist((it["x"], it["y"]), (s["x"], s["y"])) for it in escapes) < 5500: continue
        c = [b for b in L.buildings if b["kind"] == "shell" and b["roof"] == "flat" and b["floors"] in (3, 4) and plain(b["mesh"]) and all(math.dist(local_to_world(b, b["w"] / 2, 0), (it["x"], it["y"])) > 300 for it in escapes)]
        if not c: continue
        b = min(c, key=lambda b: math.dist(local_to_world(b, b["w"] / 2, 0), (s["x"], s["y"]))); x, y = local_to_world(b, b["w"] / 2, 0)
        if math.dist((x, y), (s["x"], s["y"])) < min(math.dist((it["x"], it["y"]), (s["x"], s["y"])) for it in escapes) - 1500:
            extra.append(dict(mesh="SM_FC_FireEscape%d" % b["floors"], x=x, y=y, z=PAVE, yaw=b["yaw"] % 360)); escapes.append(extra[-1])
    for it in escapes:
        b = min((b for b in L.buildings if b["kind"] != "passage"), key=lambda b: math.dist(local_to_world(b, b["w"] / 2, 0), (it["x"], it["y"])))
        x, y = local_to_world(it, -292, -130); tx, ty = local_to_world(it, 66, 170)
        ways.append(dict(x=x, y=y, z=it["z"], yaw=it["yaw"], top=PAVE + b["floors"] * FLOOR_H, tx=tx, ty=ty, b=b))
    for s in L.stations:
        best = None
        for i, w in sorted(enumerate(ways), key=lambda q: math.dist((q[1]["x"], q[1]["y"]), (s["x"], s["y"]))):
            b, H = w["b"], w["b"]["floors"] * FLOOR_H; m = shell(b["mesh"])
            boxes = [(min(v[0] for v in p[0]), min(v[1] for v in p[0]), max(v[0] for v in p[0]), max(v[1] for v in p[0])) for p in m.polys if max(v[2] for v in p[0]) > H + 14 and min(v[2] for v in p[0]) < H + 420]
            spots = [(u, v) for v in range(300, DEPTH - 150, 20) for u in range(140, int(b["w"]) - 130, 20)
                     if not any(x0 < u + 85 and x1 > u - 85 and y0 < v + 118 and y1 > v - 150 for x0, y0, x1, y1 in boxes)]
            if spots: best = (i, w, max(spots, key=lambda q: q[1] - abs(q[0] - b["w"] / 2) * .5)); break
        assert best, "no roof for " + s["name"]
        i, w, (u, v) = best; x, y = local_to_world(w["b"], u, v)
        out.append(dict(x=x, y=y, z=w["top"], yaw=(w["b"]["yaw"] - 90) % 360, station=s["name"], way=i, dist=round(math.dist((x, y), (s["x"], s["y"])) / 100)))
    for w in ways: del w["b"]
    return dict(breakers=out, ways=ways, extra=extra)


# ------------------------------------------------------------------------------------------------ ground and forest
def noise(shape, cell, seed, step):
    """Smooth value noise on a grid; cell in the same unit as step."""
    import cv2
    r = np.random.default_rng(seed); n = int(shape * step / cell) + 4
    return cv2.resize(r.random((n, n)).astype(np.float32), None, fx=cell / step, fy=cell / step, interpolation=cv2.INTER_CUBIC)[:shape, :shape]


def main(out):
    import cv2
    os.makedirs(out, exist_ok=True)
    L = build_level(); fns = all_meshes(L)
    models = json.load(open(os.path.join(out, "fbx", "models.json")))
    kitted = sorted({i["mesh"] for i in L.items if i["mesh"] in fns} | {g["mesh"] for g in L.gates})
    missing = {i["mesh"] for i in L.items if "_I" not in i["mesh"]} - set(kitted) - set(models)
    assert not missing, missing
    cache = {n: fns[n]() for n in kitted}
    # ---- roofs seen from above, 15 cm a pixel
    N = 2048
    px = lambda x, y: ((np.asarray(x) + E) / (2 * E) * N, (np.asarray(y) + E) / (2 * E) * N)
    roof = np.zeros((N, N), np.float32); foot = np.zeros((N, N), np.uint8)
    for it in L.items:
        if it["mesh"] not in cache or "Cables" in it["mesh"] or "Lamp" in it["mesh"]:
            continue
        a = math.radians(it["yaw"]); c, s = math.cos(a), math.sin(a); polys = []
        for vs in cache[it["mesh"]].col:
            n = kit.cross(kit.sub(vs[1], vs[0]), kit.sub(vs[2], vs[0]))
            if n[2] > 1e-3 * (abs(n[0]) + abs(n[1])) and n[2] > 0:
                polys.append((sum(v[2] for v in vs) / len(vs) + it["z"], [(it["x"] + v[0] * c - v[1] * s, it["y"] + v[0] * s + v[1] * c) for v in vs]))
        for z, vs in sorted(polys, key=lambda p: p[0]):
            q = np.round(((np.array(vs) + E) / (2 * E) * N) * 16).astype(np.int32)
            t = np.zeros_like(foot); x0, y0 = np.maximum(q.min(0) // 16 - 1, 0); x1, y1 = np.minimum(q.max(0) // 16 + 2, N)
            t = np.zeros((max(y1 - y0, 1), max(x1 - x0, 1)), np.uint8)
            cv2.fillConvexPoly(t, q - np.array([x0, y0]) * 16, 1, cv2.LINE_8, 4)
            r = roof[y0:y1, x0:x1]; r[t > 0] = np.maximum(r[t > 0], z); foot[y0:y1, x0:x1] |= t
    # ---- terrain on a 1 m grid out to the hills
    G = int(2 * OUTER / 100) + 1; ax = np.linspace(-OUTER, OUTER, G); GX, GY = np.meshgrid(ax, ax)
    big = int(2 * OUTER / 25); m = lambda x, y: (int((x + OUTER) / 25 * 16), int((y + OUTER) / 25 * 16))      # masks: 25 cm a pixel
    road, trail, flat = (np.zeros((big, big), np.uint8) for _ in range(3))
    for k in range(4):
        Q = Quarter(L, k)
        for (a, b, w) in ROADS: cv2.line(road, m(*Q.w(*a)), m(*Q.w(*b)), 255, int(w * 4), cv2.LINE_AA, 4)
        for t in TRAILS:
            for a, b in zip(t, t[1:]): cv2.line(trail, m(*Q.w(*a)), m(*Q.w(*b)), 255, 7, cv2.LINE_AA, 4)
        x0, y0, x1, y1 = SITE
        a, b = Q.w(x0, y0), Q.w(x1, y1); cv2.rectangle(flat, m(min(a[0], b[0]), min(a[1], b[1])), m(max(a[0], b[0]), max(a[1], b[1])), 255, -1, cv2.LINE_8, 4)
    for y in L.yards:                                                                     # gravel round the houses
        for (px_, py_, r_) in y: cv2.circle(trail, m(px_, py_), int(r_ / 25 * 16), 255, -1, cv2.LINE_AA, 4)
    cv2.rectangle(flat, m(-3300, -3300), m(3300, 3300), 255, -1, cv2.LINE_8, 4)
    cv2.rectangle(road, m(-2990, -2990), m(2990, 2990), 200, -1, cv2.LINE_8, 4)
    f2 = cv2.resize(foot, (int(2 * E / 25),) * 2, interpolation=cv2.INTER_AREA); o = int((OUTER - E) / 25); flat[o:o + f2.shape[0], o:o + f2.shape[1]] |= (f2 > 0).astype(np.uint8) * 255
    hard = np.maximum(flat, (road > 60).astype(np.uint8) * 255)
    dist = cv2.distanceTransform(255 - hard, cv2.DIST_L2, 5) * .25                    # metres to the next flat thing
    dt = cv2.distanceTransform(255 - (trail > 60).astype(np.uint8) * 255, cv2.DIST_L2, 5) * .25
    pick = lambda im: cv2.remap(im.astype(np.float32), ((GX + OUTER) / 25).astype(np.float32), ((GY + OUTER) / 25).astype(np.float32), cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)
    D = pick(dist); T = pick(dt)
    ss = lambda a, b, x: np.clip((x - a) / (b - a), 0, 1) ** 2 * (3 - 2 * np.clip((x - a) / (b - a), 0, 1))
    bumps = 150 * noise(G, 1400, 1, 100) + 75 * noise(G, 520, 2, 100) + 26 * noise(G, 210, 3, 100)
    Z = np.clip(bumps - 38, 0, None) * ss(1.0, 9.0, D) * (.35 + .65 * ss(.3, 3.0, T))
    edge = np.maximum(np.abs(GX), np.abs(GY)); Z += ss(14600, OUTER, edge) ** 1.25 * (900 + 700 * noise(G, 3800, 4, 100)) + 3 * noise(G, 160, 6, 100) * (D > .6)
    for s in L.spawns:
        q = np.hypot(GX - s["x"], GY - s["y"]); w = 1 - ss(150, 500, q); Z = Z * (1 - w) + w * Z[q < 200].mean()
    for b in L.buildings:                                                                # cabins stand on z = 0
        pass
    height = lambda x, y: float(cv2.remap(Z.astype(np.float32), np.array([[(x + OUTER) / 100]], np.float32), np.array([[(y + OUTER) / 100]], np.float32), cv2.INTER_LINEAR)[0, 0])
    R = np.clip(pick(road) / 255, 0, 1); TR = np.clip(1.15 - T / 1.1, 0, 1) * (1 - R); MOSS = ss(.45, .75, noise(G, 900, 7, 100) * .6 + noise(G, 260, 8, 100) * .4)
    WET = np.clip(ss(.6, .8, noise(G, 700, 9, 100)) + ss(6, 0, D) * .3, 0, 1)
    np.savez_compressed(os.path.join(out, "terrain.npz"), Z=Z.astype(np.float32), C=np.stack([R, TR, MOSS, WET], 2).astype(np.float32), half=OUTER)
    for it in L.items:
        if it.pop("ground"): it["z"] += height(it["x"], it["y"])
    L.fires = [(x, y, z + (height(x, y) if z == 95 else 0)) for x, y, z in L.fires]
    for s in L.spawns: s["z"] += height(s["x"], s["y"])
    for z in L.zones:
        if z["area"] in ("Yard", "Shanty"): z["z"] += height(z["x"], z["y"])
    # ---- forest: dart throwing with a grid; what stands close to roads and walls is thin
    rng = np.random.default_rng(77); f3 = np.zeros((big, big), np.uint8); f3[o:o + f2.shape[0], o:o + f2.shape[1]] = f2 > 0
    wall = cv2.distanceTransform((f3 == 0).astype(np.uint8), cv2.DIST_L2, 5) * .25
    rd = cv2.distanceTransform((road < 60).astype(np.uint8), cv2.DIST_L2, 5) * .25
    keep = np.zeros((big, big), np.uint8)
    for (x, y, r) in L.clear: cv2.circle(keep, m(x, y), int(r / 25 * 16), 1, -1, cv2.LINE_8, 4)
    for (x, y, *_r) in L.ladders: cv2.circle(keep, m(x, y), int(220 / 25 * 16), 1, -1, cv2.LINE_8, 4)
    for it in L.items:
        if it["mesh"] in models: cv2.circle(keep, m(it["x"], it["y"]), int(130 / 25 * 16), 1, -1, cv2.LINE_8, 4)
    at = lambda im, x, y: im[np.clip(((y + OUTER) / 25).astype(int), 0, big - 1), np.clip(((x + OUTER) / 25).astype(int), 0, big - 1)]
    inst = {}

    def scatter(names, n, gap, ok, scale, seed, sink=0.0, tilt=0.0, weights=None, region=OUTER - 250):
        r = np.random.default_rng(seed); x, y = r.uniform(-region, region, (2, n)); good = ok(x, y, r); x, y = x[good], y[good]
        cell = {}; kept = []
        for i in range(len(x)):
            c = (int(x[i] // gap), int(y[i] // gap))
            if any((x[i] - x[j]) ** 2 + (y[i] - y[j]) ** 2 < gap * gap for a in (-1, 0, 1) for b in (-1, 0, 1) for j in cell.get((c[0] + a, c[1] + b), ())): continue
            cell.setdefault(c, []).append(i); kept.append(i)
        x, y = x[kept], y[kept]; z = cv2.remap(Z.astype(np.float32), ((x + OUTER) / 100).astype(np.float32)[None], ((y + OUTER) / 100).astype(np.float32)[None], cv2.INTER_LINEAR)[0]
        which = r.choice(len(names), len(x), p=weights)
        for i in range(len(x)):
            s = r.uniform(*scale)
            inst.setdefault("SM_FC_" + names[which[i]], []).append([round(float(v), 1) for v in (x[i], y[i], z[i] - sink * s, r.uniform(0, 360), r.uniform(-tilt, tilt), r.uniform(-tilt, tilt))] + [round(s, 3)])
        return x, y

    inside = lambda x, y: np.maximum(np.abs(x), np.abs(y)) < E
    comp = lambda x, y: np.maximum(np.abs(x), np.abs(y)) < 3300
    def tree_ok(x, y, r):
        w, d, t = at(wall, x, y), at(rd, x, y), at(dt, x, y)
        return (w > 2.0) & (t > 1.7) & (at(keep, x, y) == 0) & (at(flat, x, y) == 0) & ((d > 2.2) | (r.random(len(x)) < .012)) & (r.random(len(x)) < np.clip(.22 + (np.minimum(w, d * 1.4) - 2) / 9, 0, 1)) & ~comp(x, y)
    tx, ty = scatter(["BareA", "BareB", "BareC", "FirA", "FirB", "FirD", "Snag"], 60000, 430, lambda x, y, r: tree_ok(x, y, r) & inside(x, y), (.8, 1.22), 1, 12, 2.2, [.27, .25, .23, .07, .07, .05, .06], E - 80)
    scatter(["FirA", "FirB", "FirC", "BareA", "BareC"], 60000, 560, lambda x, y, r: ~inside(x, y), (.9, 1.35), 2, 12, 2, [.2, .1, .1, .3, .3])
    young = lambda x, y, r: tree_ok(x, y, r) & inside(x, y) & (r.random(len(x)) < .22)
    scatter(["FirYoung"], 16000, 330, young, (.35, 1.1), 3, 5, 3)
    canopy = np.zeros((big, big), np.uint8)
    for x, y in zip(tx, ty): cv2.circle(canopy, m(x, y), int(420 / 25 * 16), 1, -1, cv2.LINE_8, 4)
    soft = lambda x, y, r: (at(f3, x, y) == 0) & (at(rd, x, y) > .4) & (at(dt, x, y) > .7) & inside(x, y) & ~comp(x, y)
    scatter(["FernA", "FernB", "FernC"], 90000, 95, lambda x, y, r: soft(x, y, r) & (at(canopy, x, y) > 0) & (r.random(len(x)) < .15), (.7, 1.25), 4, 2, 6, [.4, .35, .25])
    scatter(["Grass", "GrassDry", "Nettles", "Periwinkle"], 260000, 62, lambda x, y, r: soft(x, y, r) & (r.random(len(x)) < np.where(at(canopy, x, y) > 0, .22, .62)), (.8, 1.6), 5, 1, 4, [.14, .82, .03, .01])
    scatter(["Grass", "GrassDry", "FernC"], 90000, 70, lambda x, y, r: (at(f3, x, y) == 0) & (at(rd, x, y) <= .4) & (r.random(len(x)) < .30) & ~comp(x, y), (.45, 1.0), 6, 1, 3, [.5, .4, .1])      # through the asphalt
    scatter(["Grass", "Nettles", "FernB", "ShrubB"], 200000, 70, lambda x, y, r: (at(f3, x, y) == 0) & (at(wall, x, y) < 1.3) & (r.random(len(x)) < np.where(at(dt, x, y) < .7, .05, .4)) & inside(x, y), (.7, 1.3), 7, 1, 4, [.45, .25, .2, .1])
    scatter(["ShrubA", "ShrubB"], 9000, 210, lambda x, y, r: soft(x, y, r) & (at(wall, x, y) > 1) & (r.random(len(x)) < .5), (.9, 1.7), 8, 6, 5)
    scatter(["RockA", "RockB", "RockC", "RockD", "RockE", "RockF", "RockG", "Boulder"], 2600, 900, lambda x, y, r: soft(x, y, r) & tree_ok(x, y, r), (.55, 1.25), 9, 14, 10)
    scatter(["LogA", "LogB", "StumpA", "StumpB"], 2600, 800, lambda x, y, r: soft(x, y, r) & tree_ok(x, y, r), (.8, 1.25), 10, 4, 3)
    scatter(["Twigs", "BarkBits"], 14000, 230, lambda x, y, r: soft(x, y, r) & (at(canopy, x, y) > 0) & (r.random(len(x)) < .5), (.8, 1.5), 11, 0, 4)
    scatter(["CliffA", "CliffB"], 900, 1500, lambda x, y, r: ~inside(x, y) & (np.maximum(np.abs(x), np.abs(y)) < E + 3300), (.9, 1.6), 12, 90, 6)
    # ---- nothing may stand in a room or reach through a wall
    tall = cv2.resize((roof > 150).astype(np.uint8), f2.shape[::-1], interpolation=cv2.INTER_AREA); house = np.zeros((big, big), np.uint8); house[o:o + f2.shape[0], o:o + f2.shape[1]] = tall > 0
    free = cv2.distanceTransform((house == 0).astype(np.uint8), cv2.DIST_L2, 5) * 25                    # centimetres to the next building
    room = lambda x, y: float(at(free, np.array([x]), np.array([y]))[0])
    REACH = {"BareA": 330, "BareB": 300, "BareC": 340, "FirA": 340, "FirB": 270, "FirC": 350, "FirD": 260, "FirYoung": 160, "Snag": 120}          # longest branches
    cut = {}
    for n, reach in REACH.items():
        rows_ = inst.get("SM_FC_" + n, []); ok_ = [r for r in rows_ if room(r[0], r[1]) > reach * r[6]]
        cut[n] = len(rows_) - len(ok_); inst["SM_FC_" + n] = ok_
    gone = set()
    for i, it in enumerate(L.items):
        if it["mesh"] == "SM_FC_Roots":                                                                  # fallen tree, its roots, a log beside it
            t = L.items[i - 1]; a = math.radians(t["yaw"]); H = {"Snag": 1350, "FirD": 1850}[t["mesh"][6:]]
            if min([room(t["x"] + math.cos(a) * H * k / 12, t["y"] + math.sin(a) * H * k / 12) for k in range(13)]) < 60 or room(it["x"], it["y"]) < 190: gone |= {i - 1, i}
            q = L.items[i + 1]; b = math.radians(q["yaw"])
            if min(room(q["x"] + math.cos(b) * k, q["y"] + math.sin(b) * k) for k in (-250, -120, 0, 120, 250)) < 40: gone.add(i + 1)
    L.items = [it for i, it in enumerate(L.items) if i not in gone]
    print("taken out: trees that reached into buildings %s, parts of fallen trees %d" % (cut, len(gone)))
    # ---- height map for the rain: ground or roof, whatever is higher
    ZE = cv2.resize(Z[int((OUTER - E) / 100):int((OUTER + E) / 100) + 1, int((OUTER - E) / 100):int((OUTER + E) / 100) + 1], (N, N), interpolation=cv2.INTER_LINEAR)
    hm = np.maximum(roof, ZE); v = np.clip(hm / 4000 * 65535, 0, 65535).astype(np.uint16)
    cv2.imwrite(os.path.join(out, "fc_height.png"), np.dstack([np.zeros_like(v), v & 255, v >> 8]).astype(np.uint8))
    # ---- plan picture
    im = np.dstack([40 + ZE * .25, 62 + ZE * .25, 46 + ZE * .2]).clip(0, 255).astype(np.uint8)
    rr = cv2.resize(R[int((OUTER - E) / 100):int((OUTER + E) / 100) + 1, int((OUTER - E) / 100):int((OUTER + E) / 100) + 1], (N, N)); im[rr > .4] = (92, 92, 92)
    tt = cv2.resize(TR[int((OUTER - E) / 100):int((OUTER + E) / 100) + 1, int((OUTER - E) / 100):int((OUTER + E) / 100) + 1], (N, N)); im[tt > .5] = (60, 96, 128)
    for n, rows_ in inst.items():
        if models[n]["kind"] == "tree":
            for r in rows_:
                if abs(r[0]) < E and abs(r[1]) < E: cv2.circle(im, tuple(int(v) for v in px(r[0], r[1])), int(11 * r[6]) if "Young" not in n else 4, (40, 120, 40) if "Snag" not in n else (90, 110, 120), -1, cv2.LINE_AA)
    g = roof > 20; im[g] = np.dstack([np.clip(120 + roof / 18, 0, 255)] * 3)[g]
    P = lambda x, y: tuple(int(v) for v in px(x, y))
    for l in L.ladders: cv2.circle(im, P(l[0], l[1]), 5, (255, 80, 255), -1)
    for s in L.spawns: cv2.circle(im, P(s["x"], s["y"]), 11, [(255, 90, 60), (60, 220, 60), (60, 60, 255), (0, 220, 255)][s["team"]], -1)
    for s in L.stations: cv2.drawMarker(im, P(s["x"], s["y"]), (0, 255, 255), cv2.MARKER_STAR, 34, 4)
    for q in L.gates: cv2.circle(im, P(q["x"], q["y"]), 9, (0, 140, 255), -1)
    cv2.imwrite(os.path.join(out, "fc_plan.png"), im)
    up = roofs(L, lambda n: cache[n]); print("breakers", [(r["station"], r["dist"]) for r in up["breakers"]], "ways up", len(up["ways"]), "extra", up["extra"])
    json.dump(dict(roofs=up, items=L.items, ladders=L.ladders, glass=L.glass, lamps=L.lamps, spawns=L.spawns, zones=L.zones, stations=L.stations, gates=L.gates, fires=L.fires, room_lights=L.room_lights, extraction=L.extraction, forest=inst, half=E, height_max=4000.0),
              open(os.path.join(out, "fc_level.json"), "w"))
    print("items %d, buildings %d (houses %d), ladders %d, glass %d, zones %d (population %d), terrain up to %.1f m" % (len(L.items), len(L.buildings), sum(b["kind"] == "house" for b in L.buildings), len(L.ladders), len(L.glass), len(L.zones), sum(z["pop"] for z in L.zones), Z.max() / 100))
    print("forest", {n[6:]: len(r) for n, r in inst.items()}, sum(len(r) for r in inst.values()))


if __name__ == "__main__":
    main(sys.argv[1])
