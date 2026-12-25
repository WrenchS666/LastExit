"""LAST EXIT - moves the player's capsule along every way of routes.py against the collision meshes: python3 check_routes.py <work_dir>. Prints what is in the way."""
import json
import math
import os
import sys
from collections import Counter

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import layout as CT  # noqa: E402
import routes as RT  # noqa: E402

R = 34.0
L = CT.build_level(); fns = CT.all_meshes(L); shapes, tris, owner, names = {}, [], [], []
for it in L.items:
    n = it["mesh"]
    if n not in fns: continue
    if n not in shapes:
        t = [(p[0], p[i], p[i + 1]) for p in (fns[n]().col) for i in range(1, len(p) - 1)]; shapes[n] = np.array(t, float).reshape(-1, 3, 3)
    t = shapes[n]
    if not len(t): continue
    a = math.radians(it["yaw"]); c, s = math.cos(a), math.sin(a); w = np.stack([t[..., 0] * c - t[..., 1] * s + it["x"], t[..., 0] * s + t[..., 1] * c + it["y"], t[..., 2] + it["z"]], -1)
    tris.append(w); owner.append(np.full(len(w), len(names))); names.append(n[6:] + "/" + it["folder"][:12])
T, O = np.concatenate(tris), np.concatenate(owner); lo, hi = T.min(1), T.max(1); C = 400.0; grid = {}
for i, (a, b) in enumerate(zip((lo[:, :2] // C).astype(int), (hi[:, :2] // C).astype(int))):
    for x in range(a[0], b[0] + 1):
        for y in range(a[1], b[1] + 1): grid.setdefault((x, y), []).append(i)
grid = {k: np.array(v) for k, v in grid.items()}


def dist(p, t):
    """Distance of a point to triangles (n, 3, 3)."""
    a, b, c = t[:, 0], t[:, 1], t[:, 2]; n = np.cross(b - a, c - a); l = np.linalg.norm(n, axis=1); ok = l > 1e-6; n = n / np.maximum(l, 1e-6)[:, None]; h = ((p - a) * n).sum(1); inside = ok.copy(); best = np.full(len(t), 1e9)
    for u, v in ((a, b), (b, c), (c, a)):
        e = v - u; q = np.clip(((p - u) * e).sum(1) / np.maximum((e * e).sum(1), 1e-9), 0, 1)[:, None]; best = np.minimum(best, np.linalg.norm(p - u - e * q, axis=1)); inside &= (np.cross(e, p - u) * n).sum(1) >= 0
    return np.where(inside, np.abs(h), best)


def blocked(x, y, z, r=R - 4, foot=52.0, top=184.0):
    """Name of what touches the capsule whose feet are at z (the lowest 45 cm are steps)."""
    c = {(int((x + dx) // C), int((y + dy) // C)) for dx in (-r, r) for dy in (-r, r)}; i = [grid[k] for k in c if k in grid]
    if not i: return None
    i = np.unique(np.concatenate(i)); i = i[(lo[i, 0] < x + r) & (hi[i, 0] > x - r) & (lo[i, 1] < y + r) & (hi[i, 1] > y - r) & (lo[i, 2] < z + top) & (hi[i, 2] > z + foot - r)]
    if not len(i): return None
    for h in np.arange(foot + r - 8, top - r + 1, 22):
        d = dist(np.array([x, y, z + h]), T[i]); k = d.argmin()
        if d[k] < r - 6: return names[O[i[k]]]
    return None


def ground(x, y, z, down=90.0):
    """Height of the highest surface within reach under the feet."""
    k = (int(x // C), int(y // C))
    if k not in grid: return None
    t = T[grid[k]]; a, b, c = t[:, 0], t[:, 1], t[:, 2]; d = (b[:, 1] - c[:, 1]) * (a[:, 0] - c[:, 0]) + (c[:, 0] - b[:, 0]) * (a[:, 1] - c[:, 1]); ok = np.abs(d) > 1e-6; d = np.where(ok, d, 1)
    u = ((b[:, 1] - c[:, 1]) * (x - c[:, 0]) + (c[:, 0] - b[:, 0]) * (y - c[:, 1])) / d; v = ((c[:, 1] - a[:, 1]) * (x - c[:, 0]) + (a[:, 0] - c[:, 0]) * (y - c[:, 1])) / d; w = 1 - u - v; h = u * a[:, 2] + v * b[:, 2] + w * c[:, 2]
    h = h[ok & (u > -1e-6) & (v > -1e-6) & (w > -1e-6) & (h < z + 46) & (h > z - down)]
    return h.max() if len(h) else None


bad = Counter(); total = Counter()


def walk(kind, pts, start):
    """Follows points over the ground from a height; every step at most 46 cm up."""
    total[kind] += 1; z = start; n = 0
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        k = max(1, int(math.dist((x0, y0), (x1, y1)) // 12))
        for i in range(k + 1):
            x, y = x0 + (x1 - x0) * i / k, y0 + (y1 - y0) * i / k; g = ground(x, y, z)
            if g is None: bad[(kind, "no floor", round(z))] += 1; print("  %s: no floor at %.0f %.0f %.0f" % (kind, x, y, z)); return None
            z = g; q = blocked(x, y, z)
            if q: bad[(kind, q)] += 1; print("  %s: %s at %.0f %.0f %.0f" % (kind, q, x, y, z)); return None
    return z


def climb(kind, x, y, z, yaw, h):
    total[kind] += 1; a = math.radians(yaw); dx, dy = math.cos(a), math.sin(a)
    for f in np.arange(8 if kind != "shaft" else 4, h - 20, 20):
        q = blocked(x - 40 * dx, y - 40 * dy, z + f, foot=34.0)
        if q: bad[(kind, q)] += 1; print("  %s: %s at %.0f %.0f %.0f (+%.0f of %.0f)" % (kind, q, x, y, z, f, h)); return
    for a in (R + 30, R + 70):
        if not blocked(x + a * dx, y + a * dy, z + h + 3, foot=34.0):
            if ground(x + a * dx, y + a * dy, z + h + 3, 130) is None: bad[(kind, "no floor at the top")] += 1; print("  %s: nothing to stand on at the top %.0f %.0f %.0f" % (kind, x, y, z + h))
            return
    bad[(kind, "top")] += 1; print("  %s: no room at the top %.0f %.0f %.0f: %s" % (kind, x, y, z + h, blocked(x + 64 * dx, y + 64 * dy, z + h + 3, foot=34.0)))


for l in L.net.links:
    if l["kind"] == "open": continue
    p, d = (l["x"], l["y"]), l["d"]; s = (-d[1], d[0]); at = lambda a, b=0: (p[0] + d[0] * a + s[0] * b, p[1] + d[1] * a + s[1] * b)
    if l["kind"] == "bridge": walk("bridge", [at(-225), at(l["gap"] + 225)], l["z"])
    if l["kind"] == "landing": walk("landing", [at(-225), at(l["gap"] - 45)], l["z"])
    if l["kind"] == "stair": walk("stair", [at(-77, -40), at(-77, 670), at(100, 670), at(190, 670)], l["z"])
    if l["kind"] == "beam": walk("beam", [at(-60), at(l["gap"] + 60)], l["z"] + 100)
    if l["kind"] == "plank": walk("plank", [at(-40), at(l["gap"] + 40)], l["z"] + 95)
known = {(round(a[0]), round(a[1])) for a in L.ladders}
for i, (x, y, z, yaw, h) in enumerate(L.ladders): climb("shaft" if z < -100 else "ladder", x, y, z, yaw, h)
for k in range(4):
    Q = CT.Quarter(L, k); walk("subway", [Q.w(99, 4.4), Q.w(99, 56.2)], 0.0); walk("subway hall", [Q.w(99, 20), Q.w(99, 27), Q.w(94, 27), Q.w(94, 34), Q.w(104, 34), Q.w(104, 27), Q.w(99, 27)], RT.TUBE)
for it in L.items:
    n = it["mesh"][6:]; w = lambda u, v: CT.FC.local_to_world(it, u, v); g = lambda *q: [w(*p) for p in q]
    if n.startswith("Ruin"):
        z = walk("ruin", g((840, -120), (840, 700), (930, 740), (930, 850), (300, 850), (345, 600), (345, 215), (115, 215)), 12.0)
        if z: z = walk("ruin top", g((115, 215), (115, 850)), z); print("  ruin roof at", z and round(z))
    if n.startswith("Frame"):
        x, y = CT.kit.stair_origin(float(n[5:])); z = 12.0
        for f in range(5):
            z = walk("frame", g((x + 60, y - 60), (x + 60, y + 340), (x + 180, y + 340), (x + 180, y - 60)), z)
            if z is None: break
        print("  frame roof at", z and round(z))
    if n == "Bus": walk("bus", g((410, -200), (410, 0), (0, 0), (0, -190)), 30.0)
    if n == "Pipe": walk("pipe", g((-300, 0), (300, 0)), 0.0)
    if n == "Tent": walk("tent", g((-330, -60), (330, -60)), 0.0)
    if n.startswith("Barricade"): h = 400 if n[-1] == "A" else 300; walk("slit", g((-h + 62, -160), (-h + 62, 160)), 0.0)
print("checked", dict(total)); print("problems", len(bad), sum(bad.values())); [print(" ", v, k) for k, v in bad.most_common(30)]
