"""LAST EXIT - last pass over the plan: nothing stands in anything else, nothing stands in a way. Moves what is loose by up to 2.4 m, else takes it out."""
import math
from collections import Counter

import numpy as np

import check_overlap as O

FIXED = ("Build", "Ground", "Land", "RoofRoutes", "Fire", "Barricades", "Neon", "Overhead", "RoofCamps")
STAND = ("Subway", "Bus", "Tent", "YardGate", "BlastWall", "Container", "Hotel", "Steel", "RubblePile")          # big things of the loose folders
PAVE = 12.0


def fixed(it):
    n = it["mesh"].split("_", 2)[-1]
    return n.startswith(STAND) or (it["folder"].startswith(FIXED) and n not in ("FireBarrel", "Car", "RubblePile")) or (it["folder"] == "Exit" and not it["mesh"].startswith("SM_FC_"))


def lanes(L):
    """Boxes nobody may stand in: (frame, lo, hi)."""
    out = []; fr = lambda x, y, z, yaw: dict(x=x, y=y, z=z, yaw=yaw)
    for x, y, z, yaw, h in L.ladders: f = fr(x, y, z, yaw); out += [(f, (-115, -42, 8), (-5, 42, 185)), (f, (-78, -36, 60), (-5, 36, h + 180)), (f, (10, -36, h + 12), (104, 36, h + 180))]
    for l in L.net.links:
        if l["kind"] == "open": continue
        f = fr(l["x"], l["y"], l["z"], math.degrees(math.atan2(l["d"][1], l["d"][0]))); up = l["z2"] - l["z"]
        if l["kind"] in ("bridge", "beam", "plank"): out += [(f, (-240, -45, 14), (-140 if l["kind"] == "bridge" else -40, 45, 185)), (f, (l["gap"] + (145 if l["kind"] == "bridge" else 40), -45, up + 14), (l["gap"] + 240, 45, up + 185)), (f, (-60, -45, max(up, 0) + 112), (l["gap"] + 60, 45, max(up, 0) + 280))]
        if l["kind"] == "stair": out += [(f, (-122, -130, 14), (-32, -5, 185)), (f, (175, 630, up + 14), (270, 720, up + 185))]
    for it in L.items:
        n = it["mesh"][6:]
        if n.startswith("Barricade"): h = 400 if n[-1] == "A" else 300; out.append((it, (-h + 8, -190, 16), (-h + 118, 190, 185)))
        if n == "Subway": out += [(it, (-100, -260, 14), (100, 0, 185)), (it, (-100, 5000, 14), (100, 5260, 185)), (it, (-48, 0, -330), (48, 5000, -165)), (it, (75, 2740, -330), (290, 2860, -165)), (it, (-60, 2735, 14), (210, 2870, 185))]
        if n.startswith("Ruin"): out.append((it, (720, -260, 14), (960, -30, 185)))
        if n.startswith("Bus"): out += [(it, (345, -330, 14), (475, -128, 185)), (it, (-65, -330, 14), (75, -128, 185))]
        if n.startswith("Scaffold"): out.append((it, (-300, -300, 14), (300, -155, 185)))
    for s in L.spawns: out.append((fr(s["x"], s["y"], 0, 0), (-70, -70, 16), (70, 70, 185)))
    for s in L.stations: out.append((fr(s["x"], s["y"], s["z"], s["yaw"]), (15, -55, 14), (150, 55, 185)))
    for b in L.up["breakers"]: out.append((fr(b["x"], b["y"], b["z"], b["yaw"]), (15, -50, 14), (150, 50, 185)))
    return out


def run(L, fns):
    W = O.World(L.items, fns); W.dead = set(); log = Counter(); done = set(); lane = lanes(L); G = {}
    for k, (f, lo, hi) in enumerate(lane):
        c = O.place(np.array([(x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])], float), f); a, b = c.min(0), c.max(0)
        for x in range(int(a[0] // 500), int(b[0] // 500) + 1):
            for y in range(int(a[1] // 500), int(b[1] // 500) + 1): G.setdefault((x, y), []).append((k, a, b))
    ground = {i for i, it in enumerate(L.items) if it["mesh"].endswith(("Pavements", "Ground"))}

    pave = {i for i in ground if L.items[i]["mesh"].endswith("Pavements")}

    def in_lane(it):
        lo, hi = O.box(it["mesh"], fns)
        if (hi - lo).max() < 1: return False
        w = O.place(np.array([(x, y, z) for x in (lo[0], hi[0]) for y in (lo[1], hi[1]) for z in (lo[2], hi[2])]), it); a, b = w.min(0), w.max(0)
        for x in range(int(a[0] // 500), int(b[0] // 500) + 1):
            for y in range(int(a[1] // 500), int(b[1] // 500) + 1):
                for k, p, q in G.get((x, y), ()):
                    if (p < b).all() and (q > a).all():
                        f, l, h = lane[k]
                        if f is it: continue
                        for s in O.solids(it["mesh"], fns):
                            if O.clip_depth(O.local(O.place(s, it), f), l, h): return True
        return False

    def onpave(it):
        lo, hi = O.box(it["mesh"], fns); c = [(lo[0] * u + hi[0] * (1 - u), lo[1] * v + hi[1] * (1 - v)) for u in (.05, .35, .65, .95) for v in (.05, .35, .65, .95)]; w = O.place(np.array([(x, y, 0) for x, y in c]), it)
        return sum(any(min(a, p) < x < max(a, p) and min(b, q) < y < max(b, q) for a, b, p, q in L.slabs) for x, y, _ in w) / 16

    for i, it in enumerate(L.items):                            # signs, wires and sheets in the way of a climber go
        if it["folder"] in ("Neon", "Overhead") and in_lane(it): W.dead.add(i); log["sign or wire in a way: out"] += 1; L.neon = [n for n in L.neon if math.dist((n["x"], n["y"], n["z"]), (it["x"], it["y"], it["z"])) > 200]
    vol = lambda it: float(np.prod(np.maximum(O.box(it["mesh"], fns)[1] - O.box(it["mesh"], fns)[0], 1)))
    for i in sorted((i for i, it in enumerate(L.items) if not fixed(it)), key=lambda i: (-(L.items[i]["mesh"] == "SM_FC_StreetLamp"), -vol(L.items[i]), i)):
        it = L.items[i]; lo, hi = O.box(it["mesh"], fns)
        if (hi - lo).max() < 1: continue
        street = abs(it["z"]) < 13 and it["folder"] != "Interiors" and it["folder"] != "Underground"
        def lift(q):                                            # on the pavement, or on the road, not halfway
            if street and it["z"] < 1:
                s = onpave(q); q["z"] = PAVE if s > .5 else 0.0
                return s < .02 or s > .98 or (hi - lo)[:2].max() > 350
            return True
        kerb = street and (hi - lo)[:2].max() <= 350
        others = lambda q: {j for j in O.touching(W, i, q) if j not in W.dead and (j in pave and kerb and q["z"] < 1 or j not in ground and (fixed(W.items[j]) or j in done))}
        q = dict(it)
        if lift(q) and not others(q) and not in_lane(q):
            if q["z"] != it["z"]: log["set on the pavement"] += 1; it["z"] = q["z"]
            done.add(i); W.put(i, it); continue
        got = None
        for r in range(15, 121 if it["folder"] in ("Interiors", "RoofCamps") else 241, 15):
            for a in range(12):
                q = dict(it, x=it["x"] + r * math.cos(a * math.pi / 6), y=it["y"] + r * math.sin(a * math.pi / 6))
                if lift(q) and not in_lane(q) and not others(q): got = q; break
            if got: break
        if got:
            if it["mesh"] == "SM_FC_StreetLamp" or it["mesh"].endswith("FireBarrel"):
                for l in L.lamps:
                    if math.dist((l["x"], l["y"]), (it["x"], it["y"])) < 40: l["x"], l["y"] = got["x"], got["y"]
                L.fires = [(got["x"], got["y"], *f[2:]) if math.dist(f[:2], (it["x"], it["y"])) < 20 else f for f in L.fires]
            it.update(x=got["x"], y=got["y"], z=got["z"]); log["moved " + it["folder"].split("/")[0]] += 1; done.add(i); W.put(i, it)
        else:
            W.dead.add(i); log["taken out " + it["folder"].split("/")[0]] += 1
            if it["mesh"] == "SM_FC_StreetLamp": L.lamps = [l for l in L.lamps if math.dist((l["x"], l["y"]), (it["x"], it["y"])) >= 40]
            L.fires = [f for f in L.fires if not (it["mesh"].endswith("FireBarrel") and math.dist(f[:2], (it["x"], it["y"])) < 20)]
    L.items = [it for i, it in enumerate(L.items) if i not in W.dead]
    small = lambda it: it["mesh"].startswith("SM_FC_") and it["mesh"] != "SM_FC_StreetLamp" or it["mesh"].endswith(("Cart", "FireBarrel")); out = set()
    for a, b in O.find(L.items, fns, lambda i: not i["folder"].startswith(("Build", "Ground", "Land", "Overhead", "Neon"))):                   # the few that still graze something
        A, B = L.items[a], L.items[b]
        if not (small(A) or small(B)) or a in out or b in out or {A["folder"], B["folder"]} & {"Ground"}: continue
        c = min((i for i in (a, b) if small(L.items[i])), key=lambda i: vol(L.items[i])); out.add(c); log["grazed, taken out"] += 1
        L.fires = [f for f in L.fires if not (L.items[c]["mesh"].endswith("FireBarrel") and math.dist(f[:2], (L.items[c]["x"], L.items[c]["y"])) < 20)]
    L.items = [it for i, it in enumerate(L.items) if i not in out]
    return dict(log)

