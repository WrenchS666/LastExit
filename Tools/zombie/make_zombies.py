"""
LAST EXIT - builds the zombies: geometry (body.py), clothes, eyes, teeth, hair and their textures.

    MPFB_DATA=<mpfb2>/src/mpfb/data CNOISE=cnoise.so python Tools/zombie/make_zombies.py <skel.json> <out_dir> [names...]

Writes per zombie <Name>.npz (mesh, corner UVs, material per triangle, weights) and T_Z<Name>_{Skin,Cloth}_{BC,N,ORM}.png, plus
the shared T_Z_Bits_BC.png. to_fbx.py puts them on the game's zombie skeleton. Units cm; x left, y up, z forward.
"""
import json
import os
import sys

import cv2
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import body as Z
from body import bump, cell, fbm, ss

SIZE = 2048
SKIN, CLOTH, BITS = 0, 1, 2
C = lambda r, g, b: np.array([r, g, b], np.float32) / 255.0


def mix(a, b, t):
    return a + (b - a) * np.clip(t, 0, 1)[:, None]


def stretched(p, sx, sy, sz, f, **kw):
    return fbm(p * np.array([sx, sy, sz], np.float32), f, **kw)


# ------------------------------------------------------------------------------------------------ rasterising

def raster(uv, at, w, h):
    import ctypes
    uv = np.ascontiguousarray(uv, np.float32).copy()
    uv[..., 0] *= w
    uv[..., 1] = (1 - uv[..., 1]) * h
    at = np.ascontiguousarray(at, np.float32)
    c = at.shape[2]
    out = np.zeros((h, w, c), np.float32)
    mask = np.zeros((h, w), np.uint8)
    Z.LIB.raster(Z._f(uv), Z._f(at), len(uv), c, Z._f(out), mask.ctypes.data_as(ctypes.POINTER(ctypes.c_uint8)), w, h)
    return out, mask > 0


def pad(img, mask, n=12):
    """Bleeds the islands outwards so that mip maps do not pick up the background."""
    img, m = img.copy(), mask.astype(np.uint8)
    k = np.ones((3, 3), np.uint8)
    for _ in range(n):
        g = cv2.dilate(m, k)
        ring = (g > 0) & (m == 0)
        s = cv2.blur(img * m[..., None].astype(np.float32), (3, 3))
        c = cv2.blur(m.astype(np.float32), (3, 3))
        img[ring] = (s if s.ndim == 3 else s[..., None])[ring] / np.maximum(c[ring], 1e-4)[:, None]
        m = g
    mean = img[mask].mean(0)
    img[m == 0] = mean
    return img


def normal_from_height(H, P, mask):
    """Tangent-space normals (DirectX green) of a height field (cm) painted over a surface with positions P (cm)."""
    def d(a, ax):
        r = np.zeros_like(a)
        if ax == 1:
            r[:, 1:-1] = (a[:, 2:] - a[:, :-2]) / 2
        else:
            r[1:-1] = (a[2:] - a[:-2]) / 2
        return r
    inner = cv2.erode(mask.astype(np.uint8), np.ones((3, 3), np.uint8)) > 0
    lu = np.maximum(np.linalg.norm(d(P, 1), axis=2), 1e-3)
    lv = np.maximum(np.linalg.norm(d(P, 0), axis=2), 1e-3)
    gu, gv = d(H, 1) / lu, d(H, 0) / lv
    gu[~inner] = 0; gv[~inner] = 0
    n = np.dstack([-np.clip(gu, -2.5, 2.5), -np.clip(gv, -2.5, 2.5), np.ones_like(H)])  # rows go down = green down
    return n / np.linalg.norm(n, axis=2, keepdims=True)


def save(path, img):
    img = np.clip(img * 255 + 0.5, 0, 255).astype(np.uint8)
    cv2.imwrite(path, img[..., ::-1] if img.shape[2] == 3 else img[..., [2, 1, 0, 3]], [cv2.IMWRITE_PNG_COMPRESSION, 6])


# ------------------------------------------------------------------------------------------------ skin

class Face:
    pass


def skin_height(p, n, r, F, spec, detail=True):
    """Height (cm) of the sculpt: bones under the skin, sinews, wrinkles, veins, wounds. r: region weights (dict)."""
    x, y, z = p[:, 0], p[:, 1], p[:, 2]
    ax = np.abs(x)
    thin = spec.get("thin", 1.0)
    front, back = ss(-0.1, 0.5, n[:, 2]), ss(-0.1, 0.5, -n[:, 2])
    tr = r["trunk"]
    h = np.zeros(len(p), np.float32)
    # Ribs run down towards the front.
    ribs = np.sin((y + 0.34 * ax * np.where(z > -4, 1, -0.4) - 0.25 * z) * (2 * np.pi / 3.7))
    m = tr * ss(116, 124, y) * (1 - ss(146, 152, y)) * ss(1.8, 5.5, ax)
    h += 0.34 * thin * m * ribs * (0.7 + 0.3 * back) * (0.55 + 0.9 * fbm(p.astype(np.float32), 0.12, 3, seed=2))
    h -= 0.5 * thin * tr * bump(x, 0, 1.6) * front * ss(118, 126, y) * (1 - ss(152, 158, y))       # breastbone
    line = 156.5 + 0.18 * ax                                                                     # collar bones
    h += thin * tr * front * ss(2, 5, ax) * (1 - ss(17, 21, ax)) * (0.8 * bump(y, line, 1.1) - 0.7 * bump(y, line + 3.2, 1.6))
    h += 0.65 * thin * (tr + r["neck"]) * back * bump(x, 0, 1.5) * ss(-0.3, 0.6, np.sin(y * 2 * np.pi / 4.2)) * ss(100, 106, y)  # spine
    h -= 0.35 * thin * tr * back * bump(ax, 2.8, 1.2)
    blade = tr * back * bump(ax, 11, 3.0) * bump(y, 146, 6)                                       # shoulder blades
    h += 0.6 * thin * blade
    h += 0.45 * thin * tr * front * bump(ax, 10.5, 2) * bump(y, 101 + 0.35 * ax, 2.2)              # hip bones
    # Sinews of the neck, forearms and hands; knees.
    h += 0.35 * thin * r["neck"] * front * bump(ax, 2.6 + 0.12 * (y - 160), 0.8)
    h += 0.16 * thin * r["arm"] * np.sin(z * 2.6 + 0.9 * np.sin(x * 0.12)) * ss(44, 52, ax)
    h += 0.22 * r["hand"] * bump(np.sin(z * np.pi / 2.1), 1, 0.35) * ss(76, 79, ax)
    h += 0.4 * thin * r["leg"] * front * bump(y, 55, 3.4) * bump(np.abs(ax - 11.5), 0, 3.4)
    if detail:
        e = p.astype(np.float32)
        h += 0.055 * (fbm(e, 0.9, 5, seed=3) - 0.5) + 0.05 * (fbm(e, 0.35, 4, True, 5) - 0.5)
        f1, f2 = cell(e + 5.0 * np.stack([fbm(e, 0.17, 4, seed=s) for s in (11, 12, 13)], 1), 0.13, 9)
        vein = 1 - ss(0.0, 0.055, f2 - f1)
        h += 0.06 * vein * ss(0.42, 0.62, fbm(e, 0.12, 3, seed=28)) * (0.4 * tr + r["arm"] + 0.7 * r["leg"] + 0.5 * r["head"] + r["hand"])
        c1, _ = cell(e, 5.5, 21)
        h -= 0.012 * (1 - ss(0.05, 0.32, c1))                                                    # pores
        # Face: folds from the nose, under the eyes, on the forehead.
        hd = r["head"]
        h -= 0.07 * hd * ss(0.35, 0.6, fbm(p.astype(np.float32), 0.35, 3, seed=6)) * bump(np.sin((y - F.eye_y) * 2.1 + 0.9 * np.sin(x * 0.55 + 0.6)), 1, 0.35) * ss(F.eye_y + 3.5, F.eye_y + 5, y) * (1 - ss(F.eye_y + 9, F.eye_y + 11, y)) * front
        fold = np.abs(ax - (1.5 + (F.eye_y - 3.0 - y) * 0.42))
        h -= 0.22 * hd * np.exp(-(fold / 0.35) ** 2) * front * ss(F.mouth_y - 2.5, F.mouth_y, y) * (1 - ss(F.eye_y - 4, F.eye_y - 3, y))
    return h


def wound_field(p, spec):
    """(depth 0..1, rim 0..1) of all wounds; ragged by noise."""
    d = np.zeros(len(p), np.float32)
    rim = np.zeros(len(p), np.float32)
    e = p.astype(np.float32)
    wob = (fbm(e, 0.45, 4, seed=31) - 0.5) * 1.5
    for (cx, cy, cz, rad, sy) in spec["wounds"]:
        q = (p - np.array([cx, cy, cz])) / rad
        q[:, 1] /= sy
        k = np.linalg.norm(q, axis=1) + wob * 0.55
        d = np.maximum(d, 1 - ss(0.45, 0.8, k))
        rim = np.maximum(rim, np.exp(-((k - 0.85) / 0.22) ** 2))
    return d, rim


def drips(p, spec, seed=41):
    """Blood: round the mouth, running down from it and from the wounds."""
    e = p.astype(np.float32)
    n = fbm(e, 0.5, 4, seed=seed)
    run = stretched(e, 1, 0.07, 1, 0.9, octaves=3, seed=seed + 1)
    b = np.zeros(len(p), np.float32)
    for (cx, cy, cz, rad, length, w) in spec["blood"]:
        dx = np.sqrt((p[:, 0] - cx) ** 2 + 0.5 * (p[:, 2] - cz) ** 2)
        near = 1 - ss(0.5, 1.1, np.linalg.norm(p - np.array([cx, cy, cz]), axis=1) / rad + (n - 0.5) * 1.3)
        fall = (1 - ss(0.7, 1.25, dx / rad + (n - 0.5) * 0.5)) * ss(-length, -length * 0.25, p[:, 1] - cy) * (p[:, 1] < cy)
        b = np.maximum(b, w * np.maximum(near, fall * ss(0.44, 0.6, run)))
    return b


def paint_skin(P, N, r, F, spec, mask):
    h_, w_ = mask.shape
    p, n = P[mask], N[mask]
    n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-6)
    r = {k: a[mask] for k, a in r.items()}
    e = p.astype(np.float32)
    s = spec["seed"]
    h = skin_height(p, n, r, F, spec)
    deep, rim = wound_field(p, spec)
    flesh = fbm(e, 1.1, 5, True, 33)
    h = h * (1 - deep) - deep * (0.55 + 0.5 * (flesh - 0.5)) + 0.18 * rim
    base, dark, livid, green = (np.array(c, np.float32) / 255 for c in spec["skin"])
    m1, m2, m3 = fbm(e, 0.11, 5, seed=s), fbm(e, 0.28, 5, seed=s + 1), fbm(e, 1.6, 4, seed=s + 2)
    col = mix(np.tile(base, (len(p), 1)), dark, ss(0.42, 0.75, m1) * 0.75)
    col = mix(col, livid, ss(0.52, 0.72, m2) * 0.65)
    col = mix(col, green, ss(0.55, 0.8, fbm(e, 0.07, 3, seed=s + 5)) * 0.6)
    # Blood has sunk: hands, feet, back of the legs darker.
    low = np.maximum(r["hand"] * ss(70, 88, np.abs(p[:, 0])), r["foot"] + r["leg"] * (1 - ss(10, 48, p[:, 1])) * 0.7)
    col = mix(col, livid * 0.72, low * (0.55 + 0.5 * m2))
    ax, y = np.abs(p[:, 0]), p[:, 1]
    hd = r["head"]
    ed = np.sqrt(((ax - F.eye_x) / 2.6) ** 2 + ((y - F.eye_y + 0.35) / 1.9) ** 2)
    col = mix(col, np.array(spec["socket"], np.float32) / 255, hd * (1 - ss(0.35, 1.45, ed + (m2 - 0.5) * 0.5)) * 0.9 * (p[:, 2] > F.eye_z - 4))
    lip = 1 - ss(0.5, 1.15, np.sqrt((p[:, 0] / 3.2) ** 2 + ((y - F.mouth_y) / 1.5) ** 2) + (m3 - 0.5) * 0.5)
    col = mix(col, C(58, 30, 30), hd * lip * 0.8 * (p[:, 2] > F.mouth_z - 3))
    f1, f2 = cell(e + 5.0 * np.stack([fbm(e, 0.17, 4, seed=q) for q in (11, 12, 13)], 1), 0.13, 9)
    vein = (1 - ss(0.0, 0.10, f2 - f1)) * ss(0.38, 0.6, fbm(e, 0.12, 3, seed=s + 8))
    col = mix(col, C(74, 78, 92), vein * 0.5 * (1 - 0.4 * hd))
    f1, f2 = cell(e, 0.62, s + 9)
    col = mix(col, C(96, 58, 62), (1 - ss(0, 0.07, f2 - f1)) * 0.28 * ss(0.5, 0.7, m2))
    col = col * (0.86 + 0.28 * m3)[:, None]
    col = col * (1 - 0.35 * np.clip(-(h - 0.0) * 1.6, 0, 1))[:, None]                             # hollows
    # Stubble / short hair on the skull.
    cap = hd * ss(F.eye_y + 4.6, F.eye_y + 10.5, y + 0.75 * np.clip(F.eye_z - 3 - p[:, 2], 0, 9) + (m2 - 0.5) * 7 + (m3 - 0.5) * 3) * ss(0.30, 0.46, fbm(e, 0.22, 4, seed=s + 21)) * spec.get("stubble", 0.0)
    cap *= 1 - bump(ax, F.ear_x, 1.0) * (y < F.eye_y + 3)
    hairs = ss(0.35, 0.65, stretched(e, 1, 0.25, 1, 7.0, octaves=2, seed=5))
    col = mix(col, np.array(spec.get("hair", (38, 33, 30)), np.float32) / 255 * (0.28 + 0.75 * hairs)[:, None], cap * (0.72 + 0.28 * hairs))
    h += 0.05 * cap * hairs
    raw = mix(np.tile(C(92, 14, 12), (len(p), 1)), C(34, 5, 6), flesh * 1.2)
    raw = mix(raw, C(168, 128, 92), deep * ss(0.62, 0.8, flesh) * 0.7)
    col = mix(col, C(52, 22, 24), rim * 0.75)
    col = mix(col, raw, deep)
    b = drips(p, spec) * (0.6 + 0.4 * r["any"])
    col = mix(col, mix(np.tile(C(64, 6, 6), (len(p), 1)), C(26, 5, 5), ss(0.4, 0.7, m3)), b * 0.93)
    dirt = ss(0.5, 0.75, fbm(e, 0.17, 5, seed=s + 12)) * 0.5 + 0.7 * r["foot"] * ss(0.3, 0.6, m2) + 0.45 * r["hand"] * ss(0.35, 0.65, m2)
    col = mix(col, C(44, 38, 30), dirt * 0.75)
    rough = 0.66 - 0.12 * m3 - 0.30 * np.maximum(deep, b * 0.9) + 0.12 * dirt + 0.2 * cap
    ao = 1 - 0.45 * np.clip(-h * 1.3, 0, 1)
    H = np.zeros((h_, w_), np.float32); H[mask] = h
    BC = np.zeros((h_, w_, 3), np.float32); BC[mask] = np.clip(col, 0.01, 0.95)
    O = np.zeros((h_, w_, 3), np.float32); O[mask] = np.stack([ao, np.clip(rough, 0.2, 0.95), np.zeros_like(ao)], 1)
    return BC, normal_from_height(H, P, mask), O


# ------------------------------------------------------------------------------------------------ clothes

def cloth_shell(o, W, names, B, keep, offset, smooth=6, loose=0.0, seed=1, normals=None, group="body"):
    part = Z.body_part(o, W, group, "Cloth", keep)
    n = part.normals()
    e = Z.Part("n", part.faces, part.uvs, n, part.W)
    e.smooth(4)
    n = e.v / (np.linalg.norm(e.v, axis=1, keepdims=True) + 1e-9)
    q = part.v.astype(np.float32)
    part.v = part.v + n * (offset + loose * (fbm(q, 0.12, 3, seed=seed) - 0.25))[:, None]
    # Edges stay where they are; creases (armpits, seat, between toes) fill up.
    part.smooth(smooth, 0.5)
    part.v += n * 0.12 * smooth ** 0.5
    return part


def hidden_faces(part, cloths, alphas):
    return None


def planar(part):
    """Front and back views side by side, in cm."""
    t = [part.v[f] for f in part.faces]
    isl, uv = [], []
    for q in t:
        c = q.mean(0)
        f = c[2] >= -3.0 - 9.0 * ss(15, 27, abs(c[0]))   # one clean seam down the sides
        isl.append(0 if f else 1)
        uv.append(q[:, [0, 1]] * (np.array([-1, 1]) if not f else np.array([1, 1])))
    return isl, uv


def pack(items):
    """items: [w, h] in cm. Shelf packing into a unit square; returns scale and origins."""
    order = sorted(range(len(items)), key=lambda i: -items[i][1])
    lo, hi = 1e-4, 0.1
    best = None
    for _ in range(40):
        s = (lo + hi) / 2
        g = 0.006
        x = y = g; row = 0; pos = {}; ok = True
        for i in order:
            w, h = items[i][0] * s, items[i][1] * s
            if x + w + g > 1:
                x = g; y += row + g; row = 0
            if x + w + g > 1 or y + h + g > 1:
                ok = False
                break
            pos[i] = (x, y); x += w + g; row = max(row, h)
        if ok:
            best = (s, pos); lo = s
        else:
            hi = s
    return best


def paint_cloth(P, N, ids, mask, items, spec):
    h_, w_ = mask.shape
    p, n = P[mask], N[mask]
    e = p.astype(np.float32)
    k = np.rint(ids[mask]).astype(int)
    col, h, a = np.zeros((len(p), 3), np.float32), np.zeros(len(p), np.float32), np.ones(len(p), np.float32)
    rough, metal = np.full(len(p), 0.85, np.float32), np.zeros(len(p), np.float32)
    weave = np.sin(e[:, 0] * 26) * np.sin(e[:, 1] * 26) * 0.5 + np.sin(e[:, 2] * 26) * 0.3
    big, mid, fine = fbm(e, 0.09, 4, seed=71), fbm(e, 0.3, 5, seed=72), fbm(e, 2.2, 4, seed=73)
    blood = drips(p, spec, 81)
    for i, it in enumerate(items):
        m = k == i
        if not m.any():
            continue
        q = e[m]
        c, hh, aa, ro = it["paint"](q, n[m], big[m], mid[m], fine[m])
        hh = hh + 0.006 * weave[m] * it.get("weave", 1)
        dirt = ss(0.45, 0.75, mid[m]) * 0.55 + 0.5 * ss(0.5, 0.8, big[m])
        c = mix(c, C(52, 45, 35), dirt * it.get("dirt", 0.8))
        c = c * (0.82 + 0.36 * fine[m])[:, None] * (1 - 0.35 * np.clip(-hh * 0.9, 0, 1))[:, None]
        b = blood[m] * it.get("bloody", 1.0)
        c = mix(c, mix(np.tile(C(62, 8, 7), (m.sum(), 1)), C(30, 8, 7), ss(0.4, 0.65, fine[m])), b * 0.92)
        col[m], h[m], a[m], rough[m] = c, hh, aa, ro - 0.35 * b
    H = np.zeros((h_, w_), np.float32); H[mask] = h
    BC = np.zeros((h_, w_, 4), np.float32); BC[mask] = np.concatenate([np.clip(col, 0.01, 0.95), a[:, None]], 1)
    O = np.zeros((h_, w_, 3), np.float32); O[mask] = np.stack([1 - 0.5 * np.clip(-h * 0.8, 0, 1), np.clip(rough, 0.2, 1), metal], 1)
    return BC, normal_from_height(H, P, mask), O


def folds(q, seed, scale=1.0, dirs=(1.0, 0.35, 1.0)):
    """Soft long folds with sharp backs."""
    r = stretched(q, *dirs, 0.16 / scale, octaves=3, ridged=True, seed=seed)
    s = stretched(q, dirs[1], dirs[0], dirs[2], 0.10 / scale, octaves=3, ridged=True, seed=seed + 1)
    return 0.9 * (r - 0.5) + 0.5 * (s - 0.5)


def tears(q, amount, seed, ly=0.35):
    """1 where cloth is left. Long rips and moth holes."""
    a = stretched(q, 1, ly, 1, 0.16, octaves=5, seed=seed)
    b = fbm(q, 0.75, 4, seed=seed + 1)
    t = 0.72 - 0.16 * amount
    return np.minimum(ss(t + 0.012, t - 0.012, a), ss(0.80 - 0.05 * amount + 0.01, 0.80 - 0.05 * amount - 0.01, b))


def hem(v, at, q, seed, rag=4.0):
    """1 above the ragged edge v = at."""
    n = (fbm(q * np.array([1, 0.2, 1], np.float32), 0.5, 5, seed=seed) - 0.5) * 2
    return ss(-0.12, 0.12, v - at + n * rag)


def seam(d, w=0.35):
    return bump(d, 0, w)


def paint_shirt(spec):
    c0, c1 = np.array(spec["shirt"][0], np.float32) / 255, np.array(spec["shirt"][1], np.float32) / 255
    def f(q, n, big, mid, fine):
        x, y, z = q.T
        ax = np.abs(x)
        c = mix(np.tile(c0, (len(q), 1)), c1, ss(0.35, 0.7, big))
        h = folds(q, 101) * (0.55 + 0.5 * ss(140, 120, y))
        front = n[:, 2] > 0
        placket = front * (ax < 1.6) * (y < 163)
        h += 0.12 * placket * ss(1.6, 1.4, ax) - 0.25 * front * bump(ax, 1.65, 0.12)
        by = (y - 104) % 9.0 - 4.5
        btn = front * (np.hypot(x, by) < 0.55) * (y < 160)
        h += 0.18 * btn
        c = np.where(btn[:, None] > 0, C(120, 116, 104), c)
        pocket = front * (np.maximum(np.abs(x - 9.0) / 4.8, np.abs(y - 143) / 5.2))
        h -= 0.2 * front * bump(pocket, 1.0, 0.03) * (x > 2)
        h -= 0.2 * seam(ax - 20.5, 0.18)
        a = tears(q, spec["rags"], 111) * hem(y, spec.get("shirt_hem", 95), q, 113, 3.5) * hem(-ax, -spec["sleeve"], q[:, [1, 0, 2]], 114, 4)
        return c, h, a, 0.88 - 0.05 * mid
    return f


def paint_trousers(spec):
    c0, c1 = np.array(spec["trousers"][0], np.float32) / 255, np.array(spec["trousers"][1], np.float32) / 255
    def f(q, n, big, mid, fine):
        x, y, z = q.T
        ax = np.abs(x)
        c = mix(np.tile(c0, (len(q), 1)), c1, ss(0.35, 0.65, mid) * 0.7 + 0.4 * bump(y, 55, 8) * (n[:, 2] > 0))
        knee = bump(y, 52, 9) + bump(y, 16, 9) + 0.6 * bump(y, 88, 6)
        h = folds(q, 121, 0.9, (0.6, 1.0, 0.6)) * (0.35 + 0.9 * knee)
        h += 0.3 * bump(y, 101.5, 1.6) - 0.3 * bump(y, 99.4, 0.16)                          # waistband
        belt = spec.get("belt") and True
        if belt:
            b = np.abs(y - 101.6) < 1.7
            c = np.where(b[:, None], C(34, 24, 18), c)
            buckle = (np.maximum(np.abs(x) / 2.2, np.abs(y - 101.6) / 1.9) < 1) & (n[:, 2] > 0)
            c = np.where(buckle[:, None], C(120, 116, 108), c)
            h += 0.25 * b + 0.2 * buckle
        h -= 0.22 * seam(n[:, 2], 0.05) * (y < 96)
        h -= 0.2 * (n[:, 2] > 0) * bump(x, 0.4, 0.14) * (y < 100) * (y > 86)                  # fly
        h -= 0.22 * (n[:, 2] > 0) * bump(ax + 0.55 * (y - 93), 9.0, 0.16) * (y > 88) * (y < 99.5)
        a = tears(q, spec["rags"] * 0.8, 131, 0.5) * hem(y, spec["leg_hem"], q, 133, spec.get("leg_rag", 3)) * ss(103.9, 103.7, y)
        # The knees are worn through.
        kn = np.hypot((ax - 11.5) / 4.6, (y - 54) / 4.2) + (fbm(q, 0.35, 5, seed=135) - 0.5) * 1.6
        a = np.minimum(a, np.where((n[:, 2] > 0) & (x * spec.get("knee", 1) > 0), ss(0.52, 0.56, kn), 1))
        return c, h, a, 0.86 - 0.06 * mid
    return f


def paint_gown(spec):
    def f(q, n, big, mid, fine):
        x, y, z = q.T
        c = mix(np.tile(C(142, 156, 158), (len(q), 1)), C(112, 120, 112), ss(0.35, 0.7, big))
        # Printed pattern: small diamonds in rows.
        u, v = (x * 0.42) % 1.0 - 0.5, (y * 0.42 + 0.5 * (np.floor(x * 0.42) % 2)) % 1.0 - 0.5
        dot = (np.abs(u) + np.abs(v)) < 0.16
        c = np.where(dot[:, None], C(66, 92, 116), c)
        h = folds(q, 141, 1.25, (1.0, 0.16, 1.0)) * (0.7 + 0.8 * ss(120, 80, y))
        neck = np.hypot(x / 1.15, (y - 166) / 0.9)
        h += 0.2 * bump(neck, 10.4, 0.5)
        a = tears(q, spec["rags"], 151, 0.25) * hem(y, spec["gown_hem"], q, 153, 7) * hem(-np.abs(x), -spec["sleeve"], q[:, [1, 0, 2]], 154, 3)
        return c, h, a, 0.9 - 0.05 * mid
    return f


def paint_vest(spec):
    def f(q, n, big, mid, fine):
        x, y, z = q.T
        ax = np.abs(x)
        c = mix(np.tile(C(188, 84, 26), (len(q), 1)), C(128, 62, 28), ss(0.3, 0.7, big))
        tape = (np.abs(y - 118) < 2.4) | (np.abs(y - 131) < 2.4) | ((np.abs(ax - 11.5) < 2.4) & (y > 131))
        edge = np.minimum.reduce([np.abs(np.abs(y - 118) - 2.4), np.abs(np.abs(y - 131) - 2.4)])
        c = np.where(tape[:, None], C(150, 152, 146), c)
        h = folds(q, 161, 1.2) * 0.7 + 0.12 * tape - 0.1 * bump(edge, 0, 0.12)
        front = n[:, 2] > 0
        h -= 0.45 * front * bump(ax, 0.3, 0.3)
        a = tears(q, spec["rags"] * 0.7, 171) * hem(y, 101, q, 173, 1.2)
        a = np.minimum(a, ss(19.4, 19.0, ax))
        a = np.minimum(a, np.where(front, ss(-0.2, 0.2, ax * 1.35 - (y - 147) * 0.62), 1))     # V neck
        ro = np.where(tape, 0.45, 0.8)
        return c, h, a, ro
    return f


def paint_sweater(spec):
    c0 = np.array(spec["shirt"][0], np.float32) / 255
    def f(q, n, big, mid, fine):
        x, y, z = q.T
        ax = np.abs(x)
        c = mix(np.tile(c0, (len(q), 1)), np.array(spec["shirt"][1], np.float32) / 255, ss(0.35, 0.7, mid))
        rib = np.where((ax > 66) | (y < 103), np.sin((np.where(ax > 40, y * 1.2 + z, x)) * 6), 0)
        h = folds(q, 181) * 0.8 + 0.05 * rib
        a = tears(q, spec["rags"], 191, 0.6) * hem(y, 97, q, 193, 1.0) * hem(-ax, -spec["sleeve"], q[:, [1, 0, 2]], 194, 2)
        return c, h, a, np.full(len(q), 0.93, np.float32)
    return f


def paint_boot(spec):
    def f(q, n, big, mid, fine):
        x, y, z = q.T
        c = mix(np.tile(np.array(spec.get("boot", (46, 34, 26)), np.float32) / 255, (len(q), 1)), C(88, 70, 52), ss(0.5, 0.75, fine) * 0.5)
        sole = y < 2.4
        c = np.where(sole[:, None], C(20, 19, 18), c)
        h = 0.35 * (fbm(q, 0.35, 4, True, 201) - 0.5) - 0.3 * bump(y, 2.5, 0.2)
        h -= 0.25 * bump(z, 9.0, 0.2) * (y < 8)
        lace = (n[:, 1] + n[:, 2] > 0.6) & (z > -1) & (y > 6)
        loc = np.abs(((np.abs(x) - 11.7) * np.where(np.floor((y + z * 0.4) / 1.7) % 2, 1, -1) * 0.35 + (y + z * 0.4)) % 1.7 - 0.85)
        ln = lace & (np.abs(np.abs(x) - 11.7) < 2.0)
        h += 0.22 * ln * ss(0.35, 0.2, loc)
        c = np.where((ln & (loc < 0.3))[:, None], C(70, 64, 52), c)
        return c, h, np.ones(len(q), np.float32), 0.62 + 0.2 * mid
    return f


def paint_hair(spec):
    col = np.array(spec.get("hair", (38, 33, 30)), np.float32) / 255
    def f(q, n, big, mid, fine):
        # q is the strip's own space here: x across (0..1), y along (0..1 root to tip), z strip number.
        x, y, z = q.T
        y = np.clip(y, 0, 1)
        k = np.stack([x * 60 + z * 17, y * 1.4 + z * 3, z * 9], 1).astype(np.float32)
        s = fbm(k, 0.5, 3, seed=211)
        c = np.tile(col, (len(q), 1)) * (0.55 + 1.0 * s)[:, None]
        edge = ss(0, 0.2, x) * ss(1, 0.8, x)
        a = ss(0.30 + 0.30 * y ** 1.5 + 0.35 * (1 - edge), 0.36 + 0.30 * y ** 1.5 + 0.35 * (1 - edge), s) * (y < 0.985)
        return c, (s - 0.5) * 0.4, a, np.full(len(q), 0.55, np.float32)
    return f


# ------------------------------------------------------------------------------------------------ the zombies

def both(n, w):
    return Z.both(n, w)


MOUTH = [("expression/units/caucasian/mouth-open", 0.55), ("expression/units/caucasian/mouth-retraction", 0.35), ("expression/units/caucasian/mouth-depression-retraction", 0.35)]
GAUNT = both("cheek/#-cheek-volume-decr", 1.0) + both("cheek/#-cheek-inner-decr", 0.7) + both("cheek/#-cheek-bones-incr", 0.8) \
    + both("eyes/#-eye-push1-in", 0.6) + both("eyes/#-eye-push2-in", 0.4) + both("eyes/#-eye-bag-in", 0.6) \
    + [("head/head-age-incr", 0.6), ("head/head-fat-decr", 0.8), ("torso/measure-waist-circ-incr", 0.55)]
OPEN = [("expression/units/caucasian/eye-left-opened-up", 0.45), ("expression/units/caucasian/eye-right-opened-up", 0.45),
        ("expression/units/caucasian/eyebrows-left-down", 0.7), ("expression/units/caucasian/eyebrows-right-down", 0.7)]
PALE = ((158, 151, 133), (120, 110, 94), (112, 84, 92), (116, 122, 94))
GREY = ((138, 138, 126), (98, 94, 84), (90, 72, 84), (98, 108, 84))
DARK = ((112, 98, 82), (76, 64, 54), (72, 52, 58), (86, 88, 66))

SPECS = {
    "Civil": dict(sex="male", old=0.6, build=[("minmuscle-minweight", 0.65), ("averagemuscle-minweight", 0.35)], morphs=GAUNT + MOUTH + OPEN + [("nose/nose-scale-depth-incr", 0.4)],
                  thin=0.9, seed=201, skin=PALE, socket=(62, 40, 42), stubble=0.9, hair=(52, 44, 36), shirt=((150, 152, 146), (108, 112, 104)), rags=0.75, sleeve=60, trousers=((52, 54, 60), (84, 84, 82)), leg_hem=13, belt=1, knee=1,
                  wounds=[(-5.5, 178.5, 4, 3.4, 1.3), (17, 150, 0, 5.0, 1.0), (-62, 157, -9, 4.2, 0.8), (8, 118, 9, 6.0, 0.8)],
                  blood=[(0, 177, 6, 5.5, 46, 1.0), (17, 150, 0, 7, 30, 0.9), (8, 118, 9, 8, 26, 0.95)], cloth=("trousers", "shirt", "boots")),
    "Bare": dict(sex="male", old=0.45, race="african", build=[("minmuscle-minweight", 1.0)], morphs=GAUNT + [(a, b * 1.35) for a, b in MOUTH] + OPEN + [("torso/torso-vshape-incr", 0.3)],
                 thin=1.35, seed=301, skin=DARK, socket=(38, 24, 26), stubble=0.0, rags=1.0, sleeve=0, trousers=((86, 78, 62), (58, 52, 42)), leg_hem=30, leg_rag=9, knee=-1,
                 wounds=[(-11, 139, 6, 6.5, 0.8), (6, 112, 7, 7.5, 0.6), (4.5, 180, 4, 3.0, 1.2), (52, 157, -8, 5.0, 0.7), (-12, 34, 4, 4.5, 1.6), (10, 146, -20, 7, 0.9)],
                 blood=[(0, 177, 6, 6.5, 52, 1.0), (-11, 139, 6, 7, 34, 0.95), (6, 112, 7, 8, 40, 1.0), (10, 146, -20, 7, 30, 0.8)], cloth=("trousers",)),
    "Patient": dict(sex="female", old=0.7, build=[("minmuscle-minweight", 1.0)], morphs=GAUNT + MOUTH + OPEN + [("torso/measure-bust-circ-decr", 0.6)],
                    thin=1.1, seed=401, skin=GREY, socket=(54, 38, 46), stubble=0.75, hair=(40, 34, 30), rags=0.6, sleeve=42, gown_hem=48, hairs=46,
                    wounds=[(3, 163, 1, 4.0, 1.0), (-55, 158, -9, 4.5, 0.7), (11, 60, 5, 4.0, 1.5)],
                    blood=[(0, 177, 6, 5, 40, 1.0), (3, 163, 1, 6, 60, 0.95), (-4, 104, 8, 11, 34, 0.7)], cloth=("gown",)),
    "Worker": dict(sex="male", old=0.35, build=[("averagemuscle-averageweight", 0.75), ("averagemuscle-minweight", 0.25)], morphs=[(a, b * 0.7) for a, b in GAUNT] + MOUTH + OPEN + [("neck/neck-scale-horiz-incr", 0.4)],
                   thin=0.45, seed=501, skin=GREY, socket=(58, 36, 38), stubble=1.0, hair=(30, 27, 25), shirt=((44, 48, 56), (62, 64, 66)), rags=0.45, sleeve=71, trousers=((62, 66, 74), (46, 48, 50)), leg_hem=12, belt=1, knee=1,
                   wounds=[(5.5, 183, 4, 4.0, 1.0), (-9, 128, 9, 5.5, 0.8), (-6, 192, -2, 3.6, 1.0)],
                   blood=[(0, 177, 6, 6, 40, 1.0), (5.5, 183, 4, 5, 26, 0.9), (-9, 128, 9, 8, 30, 0.95)], cloth=("trousers", "sweater", "vest", "boots")),
}


def region_weights(W, names):
    g = {"trunk": ("Hips", "Spine", "Spine1", "Spine2", "LeftShoulder", "RightShoulder"), "neck": ("Neck",), "head": ("Head",), "arm": ("LeftArm", "RightArm", "LeftForeArm", "RightForeArm"),
         "leg": ("LeftUpLeg", "RightUpLeg", "LeftLeg", "RightLeg"), "foot": ("LeftFoot", "RightFoot", "LeftToeBase", "RightToeBase")}
    r = {k: sum(W[:, names.index(n)] for n in v if n in names) for k, v in g.items()}
    r["hand"] = sum(W[:, i] for i, n in enumerate(names) if "Hand" in n)
    r["any"] = W.sum(1)
    return r


def boots(o, W, rr):
    """A pair of work boots: rings from the shaft round the heel to the toe cap, round whatever foot is inside."""
    vs, fs = [], []
    seg = 28
    for side in (1, -1):
        f = o[(rr["foot"] > 0.5) & (o[:, 0] * side > 0)]
        cx, z0, z1 = f[:, 0].mean(), f[:, 2].min() - 1.0, f[:, 2].max() + 1.0
        Zs = lambda t: z0 + t * (z1 - z0)
        # top y, top z, bottom y, bottom z (share of the foot's length), half width
        rings = [(25.0, .46, 25.4, .02, 6.3), (24.6, .47, 25.0, .0, 6.6), (21, .46, 21, .01, 6.2), (16.5, .46, 16, .02, 5.7), (13.2, .48, 11.0, .015, 5.3), (11.8, .53, 6.0, .0, 5.0),
                 (10.8, .58, 2.4, .0, 4.9), (9.9, .62, .0, .02, 4.8), (9.2, .67, .0, .16, 4.7), (8.3, .74, .0, .34, 4.9), (7.4, .81, .0, .52, 5.4), (6.9, .88, .0, .68, 5.7),
                 (6.0, .95, .0, .82, 5.4), (4.4, .995, .2, .93, 4.3), (2.6, 1.0, .9, .985, 2.4)]
        base = len(vs)
        for (ty, tz, by, bz, w) in rings:
            T, Bt = np.array([ty, Zs(tz)]), np.array([by, Zs(bz)])
            for i in range(seg):
                a = 2 * np.pi * i / seg
                c, s_ = np.cos(a), np.sin(a)          # c: top 1, bottom -1
                flat = 0.62 if (by < 1 and c < 0) else 0.9
                k = np.sign(c) * abs(c) ** flat
                m = (T + Bt) / 2 + (T - Bt) / 2 * k
                x = w * np.sign(s_) * abs(s_) ** (0.7 if by < 1 and c < 0 else 0.92)
                vs.append((cx + x * side + 0.6 * side * (tz > .6), m[0], m[1]))
        n = len(rings)
        for j in range(n - 1):
            for i in range(seg):
                q = [base + j * seg + i, base + j * seg + (i + 1) % seg, base + (j + 1) * seg + (i + 1) % seg, base + (j + 1) * seg + i]
                fs.append(q if side < 0 else q[::-1])
        cap = [base + (n - 1) * seg + i for i in range(seg)]
        fs.append(cap if side < 0 else cap[::-1])
    vs = np.array(vs)
    low = np.where(o[:, 1] < 40)[0]
    near = low[np.argmin(((vs[:, None] - o[low][None]) ** 2).sum(2) + 1e3 * (vs[:, None, 0] * o[low][None, :, 0] < 0), axis=1)]
    wt = rr["foot"] + rr["leg"]
    return Z.Part("Cloth", fs, [np.zeros((len(f), 2)) for f in fs], vs, W[near])


def hair_strips(head, hn, spec, F, names, rng):
    """Thin lank strips combed down from the crown; returns quads, own-space coordinates and verts."""
    top = np.where((head[:, 1] > F.eye_y + 4.5) & (head[:, 2] < F.eye_z - 1.0))[0]
    vs, fs, own = [], [], []
    centre = np.array([0, F.eye_y + 2, F.eye_z - 9.5])
    for s in range(spec["hairs"]):
        a = head[rng.choice(top)].copy()
        d = a - centre
        out = np.array([d[0], 0, d[2]]); out /= np.linalg.norm(out) + 1e-6
        if out[2] > 0.55:      # keep most of the face free
            out = np.array([np.sign(out[0] + 1e-3) * 0.8, 0, 0.5]); out /= np.linalg.norm(out)
        width, length = rng.uniform(1.6, 3.2), rng.uniform(16, 34)
        side = np.cross([0, 1, 0], out)
        seg = 8
        p = a.copy()
        dirn = out * 0.9 + np.array([0, 0.25, 0])
        base = len(vs)
        for i in range(seg + 1):
            t = i / seg
            r = np.hypot((p[0] - centre[0]) / 8.3, (p[2] - centre[2]) / 10.3)
            if r < 1.06 and p[1] > F.eye_y - 9:   # stay outside the skull
                k = 1.06 / max(r, 1e-3)
                p[0] = centre[0] + (p[0] - centre[0]) * (1 + (k - 1) * min(1, t * 3)); p[2] = centre[2] + (p[2] - centre[2]) * (1 + (k - 1) * min(1, t * 3))
            w = width * (1 - 0.55 * t) / 2
            for e in (-1, 1):
                vs.append(p + side * w * e + out * 0.15); own.append(((e + 1) / 2, t, s))
            dirn = dirn * 0.45 + np.array([0, -1.0, 0]) * 0.55 + out * 0.04 + rng.normal(0, 0.05, 3)
            p = p + dirn / np.linalg.norm(dirn) * length / seg
        fs += [[base + 2 * i, base + 2 * i + 1, base + 2 * i + 3, base + 2 * i + 2] for i in range(seg)]
    W = np.zeros((len(vs), len(names)), np.float32)
    W[:, names.index("Head")] = 1
    return np.array(vs), fs, np.array(own, np.float32), W


def build(name, skel, out, size=SIZE):
    spec = SPECS[name]
    B = Z.base()
    o, W, names, bad = Z.fit(Z.shape(spec), skel)
    ihead, ineck = names.index("Head"), names.index("Neck")
    lift = 2.4
    o[:, 1] += lift * (W[:, ihead] + 0.45 * W[:, ineck])
    body = B.groups_body()
    skin = Z.body_part(o, W, "body", "Skin")
    r = region_weights(skin.W, names)
    # The seams of the pose (neck, shoulders, groin) are smoothed out.
    y, ax = skin.v[:, 1], np.abs(skin.v[:, 0])
    blendy = 1 - (skin.W ** 2).sum(1)
    neck = np.clip(r["neck"] * 1.6, 0, 1) * (1 - ss(0.75, 0.98, r["head"])) + bump(y, 160, 7) * (ax < 22) * r["trunk"]
    soft = np.clip(np.maximum(np.clip(neck, 0, 1), np.clip(blendy * 1.4, 0, 0.8) * (1 - r["head"]) * (1 - r["hand"]) * (1 - r["foot"])), 0, 1)
    skin.smooth(14, 0.5, keep=1 - soft)
    # Landmarks of the face.
    F = Face()
    mean = lambda g: o[sorted({i for q in B.groups[g] for i in q[0]})].mean(0)
    le, re = mean("helper-l-eye"), mean("helper-r-eye")
    F.eye_x, F.eye_y, F.eye_z = (abs(le[0]) + abs(re[0])) / 2, (le[1] + re[1]) / 2, (le[2] + re[2]) / 2
    ut, lt = mean("helper-upper-teeth"), mean("helper-lower-teeth")
    F.mouth_y, F.mouth_z = (ut[1] + lt[1]) / 2, max(ut[2], lt[2])
    F.ear_x = np.abs(skin.v[(r["head"] > 0.9)][:, 0]).max()
    spec = dict(spec)
    dy, dz = F.mouth_y - 177, F.mouth_z - 3.5
    move = lambda t: (t[0], t[1] + (dy if t[1] > 170 else 0), t[2] + (dz if t[1] > 170 else 0)) + tuple(t[3:])
    spec["wounds"], spec["blood"] = [move(t) for t in spec["wounds"]], [move(t) for t in spec["blood"]]
    n = skin.normals()
    # Macro sculpt on the mesh itself: hollow belly, sunken temples, the big bones.
    front = ss(0, 0.5, n[:, 2])
    belly = r["trunk"] * front * bump(y, 111, 8) * (1 - ss(8, 14, ax))
    skin.v -= n * (belly * 2.0 * spec["thin"])[:, None]
    skin.v += n * (0.4 * skin_height(skin.v, n, r, F, spec, False))[:, None]
    n = skin.normals()
    o = o.copy(); o[skin.src] = skin.v
    print(name, "eye", round(F.eye_x, 1), round(F.eye_y, 1), round(F.eye_z, 1), "mouth", round(F.mouth_y, 1), round(F.mouth_z, 1), "top", round(y.max(), 1), flush=True)

    # ---- clothes
    rr = region_weights(W, names)
    ctr = lambda f: o[f].mean(0)
    parts, items = [], []
    def add(part, paint, **kw):
        parts.append(part); items.append(dict(paint=paint, **kw))
    for c in spec["cloth"]:
        if c == "trousers":
            keep = lambda f: 8 < ctr(f)[1] < 106 and rr["arm"][f].max() < 0.05 and rr["hand"][f].max() < 0.05
            p = cloth_shell(o, W, names, B, keep, 1.0, 8, 1.4, 7)
            low = ss(60, 14, p.v[:, 1])
            cx = np.sign(p.v[:, 0]) * 11.6
            for k_, c_ in ((0, cx), (2, -2.5)):
                p.v[:, k_] = p.v[:, k_] + (p.v[:, k_] - c_) * 0.22 * low
            add(p, paint_trousers(spec), dirt=0.9)
        elif c in ("shirt", "sweater"):
            sl = spec["sleeve"] + 5
            keep = lambda f: 90 < ctr(f)[1] < 168 and abs(ctr(f)[0]) < sl and rr["leg"][f].max() < 0.75 and rr["neck"][f].max() < 0.55 and rr["head"][f].max() < 0.02
            p = cloth_shell(o, W, names, B, keep, 1.7 if c == "shirt" else 1.9, 9, 1.6, 17)
            loose = ss(24, 58, np.abs(p.v[:, 0])) * (c == "shirt")
            p.v[:, 1] += (p.v[:, 1] - 157.6) * 0.12 * loose; p.v[:, 2] += (p.v[:, 2] + 12) * 0.12 * loose
            low = ss(118, 98, p.v[:, 1]) * (np.abs(p.v[:, 0]) < 24)
            p.v[:, 0] *= 1 + 0.06 * low; p.v[:, 2] *= 1 + 0.10 * low
            add(p, (paint_shirt if c == "shirt" else paint_sweater)(spec))
        elif c == "vest":
            keep = lambda f: 98 < ctr(f)[1] < 166 and abs(ctr(f)[0]) < 21 and rr["leg"][f].max() < 0.6 and rr["neck"][f].max() < 0.3
            p = cloth_shell(o, W, names, B, keep, 3.3, 12, 1.2, 27)
            add(p, paint_vest(spec), dirt=0.7)
        elif c == "gown":
            keep = lambda f: 96 < ctr(f)[1] < 167 and abs(ctr(f)[0]) < spec["sleeve"] + 5 and rr["neck"][f].max() < 0.45 and rr["head"][f].max() < 0.02
            p = cloth_shell(o, W, names, B, keep, 2.0, 12, 1.8, 37)
            wide = ss(125, 98, p.v[:, 1]) * (np.abs(p.v[:, 0]) < 26)
            p.v[:, 0] *= 1 + 0.10 * wide; p.v[:, 2] = p.v[:, 2] * (1 + 0.12 * wide)
            loose = ss(22, 42, np.abs(p.v[:, 0]))
            p.v[:, 1] += (p.v[:, 1] - 157.6) * 0.5 * loose; p.v[:, 2] += (p.v[:, 2] + 12) * 0.5 * loose
            add(p, paint_gown(spec))
            # The skirt: rings from the hips down, weighted to both legs.
            ring_y = np.linspace(107, spec["gown_hem"] - 9, 15)
            seg = 40
            sv, sW = [], []
            up, lo_, hp = [names.index(s + "UpLeg") for s in ("Left", "Right")], [names.index(s + "Leg") for s in ("Left", "Right")], names.index("Hips")
            for j, yy in enumerate(ring_y):
                t = j / (len(ring_y) - 1)
                for i in range(seg):
                    a = 2 * np.pi * i / seg
                    fold = 1 + 0.06 * t * np.sin(a * 9 + 1.3 * np.sin(t * 3)) + 0.03 * t * np.sin(a * 5 + 2)
                    sv.append(((18.4 + 6.5 * t ** 0.7) * np.cos(a) * fold, yy, -1.6 + (13.4 + 5.6 * t ** 0.7) * np.sin(a) * fold))
                    w = np.zeros(len(names), np.float32)
                    left = ss(-0.75, 0.75, np.cos(a))
                    leg = ss(0.0, 0.45, t) * 0.92
                    kn = ss(60, 42, yy) * 0.6
                    w[hp] = 1 - leg
                    for q_, s_ in ((up, 1 - kn), (lo_, kn)):
                        w[q_[0]] += leg * left * s_; w[q_[1]] += leg * (1 - left) * s_
                    sW.append(w)
            sf = [[j * seg + i, (j + 1) * seg + i, (j + 1) * seg + (i + 1) % seg, j * seg + (i + 1) % seg] for j in range(len(ring_y) - 1) for i in range(seg)]
            q = Z.Part("Cloth", sf, [np.zeros((4, 2))] * len(sf), np.array(sv), np.array(sW))
            if (q.normals()[:, 2] * np.sign(q.v[:, 2] + 1.6)).mean() < 0:
                q.faces = [f[::-1] for f in q.faces]
            add(q, paint_gown(spec))
        elif c == "boots":
            p = boots(o, W, rr)
            add(p, paint_boot(spec), weave=0, dirt=0.9, bloody=0.5)
    # ---- atlas of the clothes
    islands, uvs = [], []
    for k, p in enumerate(parts):
        isl, uv = planar(p)
        for s_ in (0, 1):
            idx = [i for i, a in enumerate(isl) if a == s_]
            if idx:
                islands.append((k, idx)); uvs.append([uv[i] for i in idx])
    hair = None
    if spec.get("hairs"):
        rng = np.random.default_rng(spec["seed"])
        head_v = skin.v[r["head"] > 0.9]
        hv, hf, own, hW = hair_strips(head_v, None, spec, F, names, rng)
        hair = Z.Part("Cloth", hf, [np.zeros((4, 2))] * len(hf), hv, hW)
        parts.append(hair); items.append(dict(paint=paint_hair(spec), weave=0, dirt=0.3, bloody=0.0))
        cols = spec["hairs"]
        islands.append((len(parts) - 1, list(range(len(hf)))))
        uvs.append([np.stack([own[f][:, 2] * 3.0 + own[f][:, 0] * 2.7, own[f][:, 1] * -34], 1) for f in hf])
    dims, lows = [], []
    for u in uvs:
        a = np.concatenate(u); lows.append(a.min(0)); dims.append(a.max(0) - a.min(0))
    s, pos = pack(dims)
    final = [[None] * len(p.faces) for p in parts]
    for i, (k, idx) in enumerate(islands):
        for j, u in zip(idx, uvs[i]):
            final[k][j] = ((u - lows[i]) * s + np.array(pos[i])).astype(np.float32)
    for k, p in enumerate(parts):
        p.uvs = final[k]
    print("  cloth texels per cm %.1f" % (s * size), [len(p.faces) for p in parts], flush=True)
    uvT, atT = [], []
    for k, p in enumerate(parts):
        t, u = p.tris()
        nn = p.normals()
        q = p.v
        at = np.concatenate([q[t], nn[t], np.full((len(t), 3, 1), k, np.float32)], 2)
        if p is hair:
            at[..., 0:3] = own[t]
        uvT.append(u); atT.append(at)
    img, m = raster(np.concatenate(uvT), np.concatenate(atT), size, size)
    Pc = img[..., :3]
    BC, NM, ORM = paint_cloth(Pc, img[..., 3:6], img[..., 6], m, items, spec)
    alpha = BC[..., 3].copy()
    save(os.path.join(out, "T_Z%s_Cloth_BC.png" % name), np.dstack([pad(BC[..., :3], m), np.where(m, alpha, 0)]))
    save(os.path.join(out, "T_Z%s_Cloth_N.png" % name), np.dstack([pad(NM, m) * 0.5 + 0.5]))
    save(os.path.join(out, "T_Z%s_Cloth_ORM.png" % name), pad(ORM, m))

    # ---- skin that no hole shows goes away
    def sample(u):
        q = np.clip((np.array([u[..., 0], 1 - u[..., 1]]) * size).astype(int), 0, size - 1)
        return alpha[q[1], q[0]]
    small = cv2.erode(np.where(m, alpha, 1).astype(np.float32), np.ones((9, 9), np.uint8))
    cover = np.zeros(len(o), np.float32)
    seen = np.full(len(o), 9.0, np.float32)
    made = [p for p, it in zip(parts, items) if p is hair or it["paint"].__qualname__.startswith("paint_boot") or len(p.v) == 600]
    for k, p in enumerate(parts):
        if any(p is q for q in made):
            continue
        if False and p.src.max() >= len(o) or len(p.src) > len(o) or items[k]["paint"].__qualname__.startswith("paint_gown") and len(p.v) == 600:
            continue
        a = np.full(len(p.v), 1.0, np.float32)
        for f, u in zip(p.faces, p.uvs):
            c = u.mean(0)
            for i, q_ in zip(f, u):
                for t in (0.05, 0.35, 0.65):
                    z = q_ + (c - q_) * t
                    X, Y = min(size - 1, int(z[0] * size)), min(size - 1, int((1 - z[1]) * size))
                    a[i] = min(a[i], small[Y, X])
        edge = set()
        cnt = {}
        for f in p.faces:
            for a_, b_ in zip(f, f[1:] + f[:1]):
                kk = (min(a_, b_), max(a_, b_)); cnt[kk] = cnt.get(kk, 0) + 1
        for kk, c in cnt.items():
            if c == 1:
                edge.update(kk)
        a[list(edge)] = 0
        cover[p.src] = np.maximum(cover[p.src], a)
    cv_ = cover[skin.src]
    inner = Z.Part("x", skin.faces, skin.uvs, np.repeat(cv_[:, None], 3, 1), skin.W)
    for _ in range(1):
        e = inner.neighbours()
        lowest = inner.v[:, 0].copy(); np.minimum.at(lowest, e[:, 0], inner.v[e[:, 1], 0]); inner.v = np.repeat(lowest[:, None], 3, 1)
    gone = [min(inner.v[f, 0]) > 0.5 for f in skin.faces]
    if "boots" in spec["cloth"]:
        gone = [g or skin.v[f][:, 1].max() < 19 for g, f in zip(gone, skin.faces)]
    # What stays under cloth sits a little deeper.
    under = np.zeros(len(o), np.float32)
    for p in parts:
        if not any(p is q for q in made):
            under[p.src] = 1
    U = Z.Part("u", skin.faces, skin.uvs, np.repeat(under[skin.src][:, None], 3, 1), skin.W); U.smooth(3)

    # ---- skin texture (before anything is taken away)
    t, u = skin.tris()
    keys = ["trunk", "neck", "head", "arm", "leg", "foot", "hand", "any"]
    R = np.stack([r[k] for k in keys], 1)
    at = np.concatenate([skin.v[t], n[t], R[t]], 2)
    img, m = raster(u, at, size, size)
    BC, NM, ORM = paint_skin(img[..., :3], img[..., 3:6], {k: img[..., 6 + i] for i, k in enumerate(keys)}, F, spec, m)
    save(os.path.join(out, "T_Z%s_Skin_BC.png" % name), pad(BC, m))
    save(os.path.join(out, "T_Z%s_Skin_N.png" % name), pad(NM, m) * 0.5 + 0.5)
    save(os.path.join(out, "T_Z%s_Skin_ORM.png" % name), pad(ORM, m))
    skin.v -= n * (0.55 * U.v[:, 0])[:, None]
    keepf = [i for i, g in enumerate(gone) if not g]
    skin.faces, skin.uvs = [skin.faces[i] for i in keepf], [skin.uvs[i] for i in keepf]

    # ---- eyes, teeth, tongue
    bits = []
    for g, cell_ in (("helper-l-eye", 0), ("helper-r-eye", 1), ("helper-upper-teeth", 2), ("helper-lower-teeth", 3), ("helper-tongue", 4)):
        p = Z.body_part(o, W, g, "Bits")
        p.W[:] = 0; p.W[:, ihead] = 1
        c = (p.v.max(0) + p.v.min(0)) / 2
        d = max((p.v.max(0) - p.v.min(0))[:2]) * 0.5
        q = p.v[:, :2] - c[:2]
        if cell_ in (2, 3, 4):
            d = max((p.v.max(0) - p.v.min(0))) * 0.5
        uvv = q / (2.1 * d) + 0.5
        org = np.array([(cell_ % 3) / 3, (cell_ // 3) / 3])
        p.uvs = [np.clip(uvv[f], 0.01, 0.99) / 3 + org for f in p.faces]
        if cell_ < 2:
            p.v[:, 2] -= 0.05
        bits.append(p)

    # ---- one mesh
    V, WW, T, UV, M = [], [], [], [], []
    off = 0
    NN = []
    for p, mat in [(skin, SKIN)] + [(p, CLOTH) for p in parts] + [(p, BITS) for p in bits]:
        t, u = p.tris()
        T.append(t + off); UV.append(u); M.append(np.full(len(t), mat)); V.append(p.v); WW.append(p.W); NN.append(p.normals()); off += len(p.v)
    T, UV, M, V, WW, NN = np.concatenate(T), np.concatenate(UV), np.concatenate(M), np.concatenate(V), np.concatenate(WW), np.concatenate(NN)
    used = np.unique(T); re_ = np.full(len(V), -1); re_[used] = np.arange(len(used))
    np.savez_compressed(os.path.join(out, name + ".npz"), v=V[used], n=NN[used], t=re_[T], uv=UV, m=M, w=WW[used], names=np.array(names))
    print("  triangles skin %d cloth %d bits %d, verts %d" % ((M == 0).sum(), (M == 1).sum(), (M == 2).sum(), len(used)), flush=True)


def bits_texture(out, n=768):
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    u, v = (x + 0.5) / n, 1 - (y + 0.5) / n
    cx, cy = np.minimum((u * 3).astype(int), 2), np.minimum((v * 3).astype(int), 2)
    a, b = (u * 3) % 1 - 0.5, (v * 3) % 1 - 0.5
    p = np.stack([u.ravel() * 90, v.ravel() * 90, np.zeros(n * n, np.float32)], 1).astype(np.float32)
    f, g = fbm(p, 0.35, 5, seed=3).reshape(n, n), fbm(p * np.array([1, 0.2, 1], np.float32), 1.2, 4, seed=5).reshape(n, n)
    r = np.hypot(a, b) * 2.1
    th = np.arctan2(b, a)
    rays = fbm(np.stack([np.cos(th) * 9, np.sin(th) * 9, r * 2], 2).reshape(-1, 3).astype(np.float32), 1.0, 3, seed=9).reshape(n, n)
    eye = np.tile(np.array([.72, .69, .58], np.float32), (n, n, 1))
    red = ss(0.58, 0.72, fbm(np.stack([np.cos(th) * 14, np.sin(th) * 14, r * 3], 2).reshape(-1, 3).astype(np.float32), 0.8, 4, True, 10).reshape(n, n)) * ss(0.25, 0.7, r)
    eye = eye + (np.array([.42, .06, .05]) - eye) * (red * 0.75)[..., None]
    iris = np.array([.66, .70, .66]) * (0.7 + 0.5 * rays)[..., None]
    eye = eye + (iris - eye) * ss(0.40, 0.36, r)[..., None]
    eye = eye * (1 - 0.6 * bump(r, 0.39, 0.03))[..., None]
    eye = eye + (np.array([.34, .36, .35]) - eye) * (ss(0.15, 0.12, r) * 0.8)[..., None]
    gap = np.abs(((a * 11) % 1) - 0.5)
    teeth = np.array([.56, .47, .30]) * (0.55 + 0.8 * f)[..., None] * ss(0.0, 0.09, 0.5 - gap)[..., None]
    teeth = teeth + (np.array([.20, .03, .03]) - teeth) * (ss(0.5, 0.7, g) * 0.9)[..., None]
    tongue = np.array([.24, .09, .09]) * (0.6 + 0.8 * f)[..., None]
    k = cx + 3 * cy
    img = np.where((k < 2)[..., None], eye, np.where(((k == 2) | (k == 3))[..., None], teeth, tongue)).astype(np.float32)
    save(os.path.join(out, "T_Z_Bits_BC.png"), img)


if __name__ == "__main__":
    skel = {k: np.array(v) for k, v in json.load(open(sys.argv[1])).items()}
    out = sys.argv[2]
    os.makedirs(out, exist_ok=True)
    bits_texture(out)
    for nm in sys.argv[3:] or SPECS:
        build(nm, skel, out, int(os.environ.get("ZSIZE", SIZE)))
