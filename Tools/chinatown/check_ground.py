"""LAST EXIT - floods the street level with a body 80 cm wide from the first spawn: which rooms, zones, stairs and spawns cannot be walked to. Picture: argv[1]"""
import sys

import cv2
import numpy as np

import check_overlap as O
import layout as CT

L = CT.build_level(); f = CT.all_meshes(L); G = 10.0; H = CT.HALF; N = int(2 * H / G); occ = np.zeros((N, N), np.uint8); floor = np.full((N, N), -1e4, np.float32)
P = lambda p: np.round((p[:, :2] + H) / G * 16).astype(np.int32)
for it in L.items:
    if it["mesh"].endswith("StreetLamp"): pass
    for s in O.solids(it["mesh"], f):
        w = O.place(s, it)
        if w[:, 2].max() < 62 or w[:, 2].min() > 180: continue
        q = [tuple(v) for v in w]                               # the part between knee and head
        for s_, lim in ((1, 180.0), (-1, 62.0)):
            o = []
            for i, a in enumerate(q):
                b = q[i - 1]; da, db = s_ * (lim - a[2]), s_ * (lim - b[2])
                if (da >= 0) != (db >= 0): t = db / (db - da); o.append(tuple(b[k] + (a[k] - b[k]) * t for k in range(3)))
                if da >= 0: o.append(a)
            q = o
        if len(q) > 1: c = P(np.array(q)); cv2.fillConvexPoly(occ, cv2.convexHull(c), 255, shift=4); cv2.polylines(occ, [c], True, 255, 1, shift=4)
free = (cv2.distanceTransform(255 - occ, cv2.DIST_L2, 5) * G > 40).astype(np.uint8); n, lab = cv2.connectedComponents(free, connectivity=4)
cell = lambda x, y: (int((y + H) / G), int((x + H) / G)); s = L.spawns[0]; home = lab[cell(s["x"], s["y"])]


def near(x, y, r=60):
    a, b = cell(x, y); k = int(r / G); return (lab[max(0, a - k):a + k + 1, max(0, b - k):b + k + 1] == home).any()


bad = {"spawn": [(round(q["x"]), round(q["y"])) for q in L.spawns if not near(q["x"], q["y"])], "zone": [], "house": [], "ladder": [(round(q[0]), round(q[1])) for q in L.ladders if -5 < q[2] < 60 and not near(q[0], q[1], 120)]}
for z in L.zones:
    if 0 < z["z"] < 200 and not near(z["x"], z["y"], 150): bad["zone"].append((z["area"], round(z["x"]), round(z["y"])))
import math  # noqa: E402
bad["generator"] = [q["name"] for q in L.stations if q["z"] < 100 and not near(q["x"] + 90 * math.cos(math.radians(q["yaw"])), q["y"] + 90 * math.sin(math.radians(q["yaw"])))]
R = [CT.RT.Roof(b, 0, CT.FC) for b in L.buildings]; bad["houses in each other"] = [(a.b["mesh"], b.b["mesh"]) for i, a in enumerate(R) for b in R[:i] if min(a.r[2], b.r[2]) - max(a.r[0], b.r[0]) > 3 and min(a.r[3], b.r[3]) - max(a.r[1], b.r[1]) > 3]
for b in L.buildings:
    if b["kind"] in ("house", "passage"):
        if not near(*CT.FC.local_to_world(b, b["w"] * .3 if b["kind"] == "house" else b["w"] / 2, b["d"] / 2), 200): bad["house"].append((b["mesh"], b["folder"], round(b["x"]), round(b["y"])))
print("walkable %.0f%% of the open ground hangs together; pieces over 4 m2 cut off: %d" % (100 * (lab == home).sum() / free.sum(), sum(((lab == i).sum() > 400) for i in range(1, n) if i != home))); [print(k, len(v), v[:14]) for k, v in bad.items()]
if len(sys.argv) > 1: im = np.dstack([occ, (lab == home).astype(np.uint8) * 150, ((lab != home) & (free > 0)).astype(np.uint8) * 200]); cv2.imwrite(sys.argv[1], cv2.resize(im, (1100, 1100), interpolation=cv2.INTER_AREA))
