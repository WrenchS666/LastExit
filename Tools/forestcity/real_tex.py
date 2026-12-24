"""
LAST EXIT - surfaces made from photographs: python3 real_tex.py <scans> <drawn pictures T_FI_*> <out_dir>

Takes real wear (peeled paint, cracked plaster, floor boards; CC0 scans of Poly Haven) apart and puts it on what the town needs:
old white weatherboards and trims, painted joinery, varnished doors, neutral plaster. Every set has colour, normal (DirectX) and
ARM (occlusion, roughness, metal). The drawn pictures (paper, cloth, tiles) get normals and roughness as well.
T_FR_Grime: R water runs, G blotches, B smears and prints, A scratches. T_FR_Micro_N: fine grain for close range.
"""
import math, os, sys  # noqa: E401
import cv2
import numpy as np
SRC, FI, OUT = sys.argv[1:4]; N = 2048; os.makedirs(OUT, exist_ok=True); F = np.float32


def noise(cx, cy, seed, n=N):
    g = np.random.default_rng(seed).random((cy, cx)).astype(F); p = np.pad(g, 2, "wrap"); sx, sy = n / cx, n / cy
    return cv2.warpAffine(p, F([[1 / sx, 0, 2 - .5 + .5 / sx], [0, 1 / sy, 2 - .5 + .5 / sy]]), (n, n), flags=cv2.INTER_CUBIC | cv2.WARP_INVERSE_MAP)
def fbm(seed, cx=4, cy=4, k=6, n=N): return sum(noise(cx * 2 ** i, cy * 2 ** i, seed + i, n) * .5 ** (i + 1) for i in range(k)) / (1 - .5 ** k)
def ss(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)
def blur(x, s): return cv2.GaussianBlur(np.pad(x, [(64, 64), (64, 64)] + [(0, 0)] * (x.ndim - 2), "wrap"), (0, 0), s)[64:-64, 64:-64]
def read(d, f): return cv2.imread(os.path.join(SRC, d, f)).astype(F)[..., ::-1] / 255
def scan(d): return read(d, "Diffuse.jpg"), read(d, "nor_dx.jpg") * 2 - 1, read(d, "arm.jpg")
def luma(a): return a @ F([.3, .59, .11])
def mix(a, b, m): m = m[..., None] if a.ndim == 3 and m.ndim == 2 else m; return a * (1 - m) + b * m
def rnm(n, h, k):
    """Adds the slope of a height map (0..1, k: pixels it stands proud) to a normal map."""
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * .5 * k; gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * .5 * k; o = n.copy(); o[..., 0] -= gx; o[..., 1] -= gy; return o
def flat(n=N): a = np.zeros((n, n, 3), F); a[..., 2] = 1; return a
def save(name, bc, nor, ao, rough, metal=0.0):
    nor = nor / np.maximum(np.linalg.norm(nor, axis=2, keepdims=True), 1e-5); w = lambda s, a: cv2.imwrite(os.path.join(OUT, "T_FR_%s_%s.jpg" % (name, s)), (np.clip(a, 0, 1)[..., ::-1] * 255 + .5).astype(np.uint8), [cv2.IMWRITE_JPEG_QUALITY, 92])
    w("BC", bc); w("N", nor * .5 + .5); z = np.zeros(bc.shape[:2], F); w("ARM", np.dstack([z + ao, z + rough, z + metal])); print(name, "mean %.2f rough %.2f" % (float(bc.mean()), float(np.mean(rough))), flush=True)


def lengthwise(d, grain, cut):
    """Boards laid side by side -> one sheet: the joints (with the nails beside them) are cut out and the pieces faded into each other."""
    a, n, r = scan(d)
    if grain == "v": a, r = np.rot90(a).copy(), np.rot90(r).copy(); n = np.rot90(n).copy(); n = np.dstack([n[..., 1], -n[..., 0], n[..., 2]])
    h = cv2.imread(os.path.join(SRC, d, "Displacement.jpg"), 0).astype(F) if os.path.exists(os.path.join(SRC, d, "Displacement.jpg")) else luma(a) * 255; h = np.rot90(h) if grain == "v" else h
    row = h.mean(1); row = row - cv2.GaussianBlur(np.pad(row, 100, "wrap")[None, :], (0, 0), 30)[0, 100:-100]; j = []
    for y in np.argsort(row):
        if all(min(abs(y - q), N - abs(y - q)) > 90 for q in j) and (row[y] < row.min() * .28): j.append(int(y))
    j.sort(); X = np.dstack([a, n, r]); f = 26; out = None
    for p, q in zip(j, j[1:] + [j[0] + N]):
        s = X[np.arange(p + cut, q - cut) % N]
        if len(s) < 60: continue
        if out is None: out = s; continue
        t = np.linspace(0, 1, f, dtype=F)[:, None, None]; out = np.concatenate([out[:-f], out[-f:] * (1 - t) + s[:f] * t, s[f:]])
    t = np.linspace(0, 1, f, dtype=F)[:, None, None]; out = np.concatenate([out[-f:] * (1 - t) + out[:f] * t, out[f:-f]]); print(d, "joints", len(j), "->", out.shape[0]); out = cv2.merge([cv2.resize(out[..., i], (N, N), interpolation=cv2.INTER_AREA) for i in range(9)])
    return out[..., :3], out[..., 3:6], out[..., 6:]


# ------------------------------------------------------------------------------------------------ old paint on wood
A, NO, AR = lengthwise("weathered_peeling_timber", "v", 13)
L = luma(A); red = A[..., 0] - A[..., 2]; green = A[..., 1] - np.maximum(A[..., 0], A[..., 2]); M = np.maximum(ss(.36, .50, L) * (1 - ss(.10, .22, red - .35 * (L - .45))), ss(.015, .06, green)); M = cv2.medianBlur((np.clip(M, 0, 1) * 255).astype(np.uint8), 3).astype(F) / 255
PL = L / np.maximum(blur(L * M, 40) / np.maximum(blur(M, 40), .05), .12); WD = L / np.maximum(blur(L, 60), .1)      # shading of paint and of wood without their colours


def painted(name, seed, cover, paint, wood, wear, up=False, dirt=.5, rough=.46):
    """cover: how many layers of the real peeling lie over each other; wear: share of the sheet where only one layer is left."""
    m = M.copy(); shade = PL.copy(); big = fbm(seed, 3, 5, 5); keep = ss(wear - .07, wear + .07, big); rng = np.random.default_rng(seed)
    for i in range(cover):
        dx, dy = (int(v) for v in rng.integers(200, 1800, 2)); m2 = np.roll(M, (dy, dx), (0, 1)); m2 = m2[:, ::-1] if i % 2 else m2; s2 = np.roll(PL, (dy, dx), (0, 1)); s2 = s2[:, ::-1] if i % 2 else s2
        t = m2 * keep * (1 - m); shade = shade * (1 - t) + s2 * t; m = np.maximum(m, m2 * keep)
    solid = ss(wear + .10, wear + .24, big + .10 * (fbm(seed + 20, 24, 60, 3) - .5)); shade = mix(shade, 1 + .10 * (noise(16, 700, seed + 3) - .5) + .05 * (noise(400, 400, seed + 4) - .5), solid * (1 - m)); m = np.maximum(m, solid)
    hair = ss(.79, .84, noise(9, 420, seed + 5) * .62 + noise(26, 700, seed + 6) * .38) * ss(.44, .62, fbm(seed + 7, 5, 5, 4)); m = m * (1 - hair * .9)                    # cracks along the grain
    soft = blur(m, 1.0); edge = np.clip(blur(m, 5) - soft, 0, 1) * (1 - m); lip = np.clip(soft - blur(m, 4), 0, 1)
    gr = fbm(seed + 8, 3, 4, 6); run = fbm(seed + 9, 40, 3, 4) if not up else fbm(seed + 9, 3, 40, 4); foul = np.clip(ss(.46, .74, gr) * .7 + ss(.5, .8, run) * .35, 0, 1) * dirt
    pc = F(paint) * np.clip(.62 + .38 * shade, .55, 1.12)[..., None] * (1 + .06 * (fbm(seed + 10, 5, 5, 4) - .5))[..., None]; pc = pc * (1 - foul[..., None] * (1 - F([.60, .55, .46]))) ; pc = mix(pc, pc * F([.80, .72, .58]), np.clip(blur(1 - m, 14) * 1.5, 0, 1) * .55)
    wc = F(wood) * np.clip(.35 + .75 * WD, .3, 1.5)[..., None] * (.82 + .36 * fbm(seed + 11, 3, 30, 5))[..., None]; bc = mix(wc, pc, m) * (1 - .62 * edge)[..., None]
    n = NO * F([.75, .75, 1]); n[..., :2] *= (1 - .55 * m)[..., None]; n = rnm(n, soft, 2.3); n = rnm(n, blur(noise(18, 620, seed + 12), .7), 1.0)
    r = mix(np.clip(.80 + .10 * (1 - WD), .6, .95), rough + .16 * foul + .10 * (noise(300, 300, seed + 13) - .5) + .12 * (1 - np.clip(shade, 0, 1)), m); ao = np.clip(AR[..., 0] * .5 + .5 - .5 * edge, 0, 1)
    if up: bc, r, ao = (np.rot90(q).copy() for q in (bc, r, ao)); n = np.rot90(n).copy(); n = np.dstack([n[..., 1], -n[..., 0], n[..., 2]])
    save(name, bc, n, ao, r); return m


painted("PaintBoard", 300, 2, (.655, .655, .630), (.30, .275, .245), .29, dirt=.5)
painted("PaintTrim", 330, 3, (.690, .685, .655), (.31, .28, .245), .24, dirt=.45, rough=.42)
painted("PaintIvory", 360, 3, (.600, .570, .490), (.30, .215, .145), .20, dirt=.55, rough=.36)          # indoors: yellowed gloss paint over pine
painted("PaintSage", 390, 3, (.335, .365, .315), (.28, .205, .140), .22, up=True, dirt=.5, rough=.38)     # kitchen fronts, panelling

# ------------------------------------------------------------------------------------------------ varnished wood
W, WN, WR = lengthwise("wood_floor_worn", "h", 26); wl = luma(W); wb = blur(wl, 90)


def wood(name, seed, tint, k, worn, rough):
    g = np.clip(wl / np.maximum(wb, .05), .2, 1.7) ** k; g = np.roll(g, seed * 37 % N, 1); hue = W / np.maximum(wl[..., None], .04); hue = np.roll(hue, seed * 37 % N, 1); hue = mix(hue / hue.mean((0, 1)), np.ones_like(hue), F(.35)); f = fbm(seed, 4, 3, 6); dull = np.clip(ss(worn, worn + .30, f) * (.45 + .9 * fbm(seed + 30, 40, 9, 5) - .25), 0, 1)
    bc = F(tint) * g[..., None] * hue * (.80 + .40 * fbm(seed + 5, 5, 3, 5))[..., None]; bc = mix(bc, bc * F([1.22, 1.20, 1.16]) + .006, dull * .6); scr = ss(.80, .86, noise(9, 900, seed + 6) * .5 + noise(30, 700, seed + 7) * .5); bc = mix(bc, bc * 1.5 + .02, scr * .45)
    n = np.roll(WN, seed * 37 % N, 1) * F([.8, .8, 1]); n = rnm(n, g, .9); n = rnm(n, scr, -1.0); r = rough + .30 * dull + .16 * scr + .10 * (fbm(seed + 8, 20, 20, 3) - .5) - .10 * (g - 1)
    bc, r = (np.rot90(q).copy() for q in (bc, r)); n = np.rot90(n).copy(); n = np.dstack([n[..., 1], -n[..., 0], n[..., 2]]); save(name, bc, n, .95, np.clip(r, .12, .95))


wood("WoodDoor", 11, (.205, .118, .062), 2.1, .50, .34); wood("WoodDark", 23, (.098, .054, .032), 2.2, .55, .27); wood("WoodKitchen", 37, (.27, .165, .088), 2.0, .46, .38)

# ------------------------------------------------------------------------------------------------ plaster
a, n, r = scan("peeling_painted_wall"); l = luma(a); rd = a[..., 0] - a[..., 1]; pm = cv2.medianBlur((ss(.05, .13, rd) * 255).astype(np.uint8), 5).astype(F) / 255; sh = l / np.maximum(blur(l * pm, 30) / np.maximum(blur(pm, 30), .05), .1)
v = fbm(500, 3, 3, 6); fine = fbm(507, 60, 60, 4); run = fbm(515, 26, 2, 5); wash = np.clip(.30 + .72 * sh, .3, 1.15)[..., None]
pc = F([.60, .59, .56]) * wash * (.86 + .24 * v)[..., None] * (.94 + .12 * fine)[..., None]; pc = mix(pc, pc * F([.66, .62, .54]), np.clip(ss(.58, .80, run) * .30 + ss(.55, .8, fbm(522, 4, 4, 5)) * .45, 0, 1)); bare = mix(a, np.repeat(l[..., None], 3, 2), F(.45)) * F([.86, .82, .76]); bc = mix(bare, pc, pm) * (1 - .5 * np.clip(blur(pm, 5) - pm, 0, 1))[..., None]
nn = rnm(rnm(n * F([1.15, 1.15, 1]), fine, 5.0), blur(pm, 1.0), 1.6); save("PlasterOld", bc, nn, r[..., 0], np.clip(mix(F(.93), .74 + .12 * fine, pm), 0, 1))
a, n, r = scan("concrete_wall_008"); l = luma(a); st = ss(.58, .84, fbm(530, 22, 2, 5)) * .6; g = np.repeat(l[..., None], 3, 2); bc = (mix(a, g, F(.72))) * F([1.02, 1, .95]) * (.78 + .40 * fbm(537, 3, 3, 6))[..., None]; bc = mix(bc, bc * F([.52, .50, .46]), st * .6); fine = fbm(544, 90, 90, 3); save("ConcreteOld", bc, rnm(n * F([1.3, 1.3, 1]), fine, 3.0), r[..., 0], np.clip(r[..., 1] + .06 * fine - .10 * st, .4, 1))

# ------------------------------------------------------------------------------------------------ the drawn pictures, now with relief and gloss
def drawn(name, relief, rough, dr, weave=0, soft=1.0, extra=None, tide=1.0):
    p = cv2.imread(os.path.join(FI, "T_FI_%s.png" % name)).astype(F)[..., ::-1] / 255; k = p.shape[0]; l = luma(p); h = l - blur(l, 12); y, x = np.mgrid[0:k, 0:k].astype(F); n = rnm(flat(k), blur(h, soft), relief)
    if weave: w = np.sin(x * math.pi * 2 * weave / k) * np.sin(y * math.pi * 2 * weave / k); n = rnm(n, w * .5 + .5 + .5 * noise(256, 256, 7, k), 1.4)
    if extra is not None: n = rnm(n, extra, 3.0)
    f = fbm(900 + len(name), 4, 4, 6, k); f = f + .10 * (fbm(930, 26, 26, 5, k) - .5); s = ss(.56, .60, f) * .45 + ss(.60, .85, f) * .55; td = np.exp(-((f - .575) / .010) ** 2) * tide; bc = p * (1 - .26 * s[..., None] * F([.75, 1, 1.35])) * (1 - .22 * td)[..., None]; save(name, bc, n, np.clip(.85 + 1.2 * h, .4, 1), np.clip(rough + dr * (f - .5) * 2 + .15 * s, .05, 1))


def tears(seed):                                              # paper: bubbles, seams each half metre
    b = ss(.60, .75, fbm(seed, 5, 8, 4, 1024)); s = np.zeros((1024, 1024), F); s[:, 508:512] = 1; return blur(b * .8, 2) - s * .5


for q in ("PaperA", "PaperB", "PaperC"): drawn(q, 1.4, .72, .10, extra=tears(ord(q[-1])))
drawn("WallTile", 9, .15, .10, tide=0.0); drawn("Lino", 1.5, .36, .14, tide=.3); drawn("Carpet", 7, .96, .02, 220); drawn("Rug", 3, .95, .02, 200); drawn("TarpGreen", 3, .50, .10, 128)
for q in ("CurtainA", "CurtainB", "LinenBlue", "LinenRed", "LinenGrey", "Mattress"): drawn(q, 2, .92, .03, 230)
drawn("Paper", .6, .82, .05)

# ------------------------------------------------------------------------------------------------ grime for everything else
runs = np.zeros((N, N), F); R = np.random.default_rng(77)
for _ in range(420):                                          # water that ran down from ledges: starts sharp, thins out, wanders
    x, y0, ln, w, s = R.uniform(0, N), R.uniform(0, N), R.uniform(200, 1500) * R.random() + 120, R.uniform(1.5, 13), R.uniform(.25, 1); t = np.arange(int(ln)); px = x + np.cumsum(R.normal(0, .16, len(t))); py = (y0 + t).astype(int) % N; amp = s * np.minimum(1, t / 14) * (1 - t / ln) ** 1.2
    for d in range(-int(w * 2.2), int(w * 2.2) + 1): q = (np.round(px).astype(int) + d) % N; runs[py, q] = np.maximum(runs[py, q], (amp * math.exp(-(d / w) ** 2)).astype(F))
runs = blur(runs, 1.4) * (.55 + .7 * fbm(610, 60, 6, 4)); blot = ss(.40, .80, fbm(620, 5, 5, 7) * .8 + .2 * noise(600, 600, 628)); sm = np.zeros((N, N), F)
for _ in range(260): c = (int(R.uniform(80, N - 80)), int(R.uniform(80, N - 80))); lay = np.zeros((160, 160), F); cv2.ellipse(lay, (80, 80), (int(R.uniform(14, 66)), int(R.uniform(4, 22))), R.uniform(0, 180), 0, 360, float(R.uniform(.2, .8)), -1); lay = cv2.GaussianBlur(lay, (0, 0), R.uniform(3, 9)); sm[c[1] - 80:c[1] + 80, c[0] - 80:c[0] + 80] = np.maximum(sm[c[1] - 80:c[1] + 80, c[0] - 80:c[0] + 80], lay)
sm = np.clip(sm * (.5 + noise(240, 240, 640)) + .5 * ss(.45, .8, fbm(645, 9, 9, 6)), 0, 1); sc = np.zeros((N, N), np.uint8)
for _ in range(900): x, y, g, ln = R.uniform(0, N), R.uniform(0, N), R.normal(.4, .9), R.exponential(110) + 14; cv2.line(sc, (int(x), int(y)), (int(x + ln * math.cos(g)), int(y + ln * math.sin(g))), int(R.uniform(60, 255)), 1, cv2.LINE_AA)
G = np.dstack([runs, blot, sm, sc.astype(F) / 255]); cv2.imwrite(os.path.join(OUT, "T_FR_Grime.png"), (np.clip(G, 0, 1)[..., [2, 1, 0, 3]] * 255).astype(np.uint8))
m = rnm(flat(1024), fbm(700, 90, 90, 3, 1024), 7); m = rnm(m, ss(.62, .8, noise(330, 330, 705, 1024)), -1.6); m /= np.linalg.norm(m, axis=2, keepdims=True); cv2.imwrite(os.path.join(OUT, "T_FR_Micro_N.png"), ((m[..., ::-1] * .5 + .5) * 255).astype(np.uint8))
