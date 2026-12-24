"""LAST EXIT - pictures for the flats: wallpapers, tiles, lino, carpet, cloth, papers. python3 interior_tex.py <out_dir>. All tile, all drawn here."""
import math, os, random, sys  # noqa: E401
import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont
OUT = sys.argv[1]; N = 1024; os.makedirs(OUT, exist_ok=True)


def noise(cells, seed, n=N):
    """Tiling value noise 0..1."""
    g = np.random.default_rng(seed).random((cells, cells)).astype(np.float32); p = np.pad(g, 2, "wrap"); s = n / cells
    return cv2.warpAffine(p, np.float32([[1 / s, 0, 2 - .5 + .5 / s], [0, 1 / s, 2 - .5 + .5 / s]]), (n, n), flags=cv2.INTER_CUBIC | cv2.WARP_INVERSE_MAP)
def fbm(seed, lo=4, k=5): return sum(noise(lo * 2 ** i, seed + i) * .5 ** (i + 1) for i in range(k)) / (1 - .5 ** k)
def save(name, a): cv2.imwrite(os.path.join(OUT, "T_FI_%s.png" % name), (np.clip(a, 0, 1)[..., ::-1] * 255).astype(np.uint8))
def col(*c): return np.array(c, np.float32) / 255


def aged(a, seed, k=.22, stain=(.52, .40, .22)):
    f = fbm(seed, 3, 5)[..., None]; s = np.clip((fbm(seed + 9, 3, 4) - .58) * 5, 0, 1)[..., None]
    return a * (1 - k + 1.6 * k * f) * (1 - s * .34 * (1 - np.array(stain, np.float32)))


def stamp(draw, tiles, seed=0, ss=2):
    """Draws a motif antialiased on a tiling sheet: draw(d, S) on one repeat."""
    S = N // tiles * ss; im = Image.new("L", (S, S), 0); draw(ImageDraw.Draw(im), S); t = np.asarray(im.resize((N // tiles, N // tiles), Image.LANCZOS)).astype(np.float32) / 255
    return cv2.resize(np.tile(t, (tiles, tiles)), (N, N), interpolation=cv2.INTER_LINEAR)


def petal(d, cx, cy, r, a, w, fill):
    p = [(cx + math.cos(a) * r * t + math.cos(a + 1.571) * w * math.sin(math.pi * t) ** .8 * s, cy + math.sin(a) * r * t + math.sin(a + 1.571) * w * math.sin(math.pi * t) ** .8 * s) for s, T in ((1, np.linspace(0, 1, 16)), (-1, np.linspace(1, 0, 16))) for t in T]; d.polygon(p, fill=fill)


def damask(d, S):
    for ox, oy in ((S / 2, S / 2), (0, 0), (S, 0), (0, S), (S, S)):
        for i in range(8): petal(d, ox, oy, S * (.30 if i % 2 == 0 else .19), i * math.pi / 4 - math.pi / 2, S * (.052 if i % 2 == 0 else .036), 255)
        d.ellipse((ox - S * .045, oy - S * .045, ox + S * .045, oy + S * .045), fill=0); d.ellipse((ox - S * .026, oy - S * .026, ox + S * .026, oy + S * .026), fill=255)
        for s in (-1, 1): d.arc((ox - S * .36, oy - S * .36, ox + S * .36, oy + S * .36), 90 - 40 * s - 18, 90 - 40 * s + 18, fill=200, width=int(S * .012)); d.arc((ox - S * .36, oy - S * .36, ox + S * .36, oy + S * .36), 270 - 40 * s - 18, 270 - 40 * s + 18, fill=200, width=int(S * .012))


def flowers(d, S):
    r = random.Random(4)
    for x, y, q in ((.26, .30, 1), (.74, .78, .9), (.76, .24, .62), (.24, .78, .66)):
        for dx in (-1, 0, 1):
            for dy in (-1, 0, 1):
                cx, cy = (x + dx) * S, (y + dy) * S
                for i in range(5): petal(d, cx, cy, S * .105 * q, i * 1.2566 + x * 5, S * .045 * q, 255)
                d.ellipse((cx - S * .02 * q, cy - S * .02 * q, cx + S * .02 * q, cy + S * .02 * q), fill=90)
                for i in (0, 1): petal(d, cx + S * .02, cy + S * .10 * q, S * .13 * q, .6 + i * 1.7 + x, S * .026 * q, 140)
a = stamp(damask, 4); g = (noise(256, 5) - .5)[..., None] * .05; save("PaperA", aged(col(138, 128, 96) * (1 - a[..., None]) + col(104, 98, 72) * a[..., None] + g, 1))
x = (np.arange(N) * 10 / N) % 1; s = ((x < .5) * 1.0)[None, :, None]; l = (np.minimum(np.abs(x - .25), np.abs(x - .75)) < .018)[None, :, None]; save("PaperB", aged(np.broadcast_to(col(150, 134, 112) * (1 - s) + col(122, 100, 88) * s, (N, N, 3)) * (1 - .25 * l) + g, 20, .24))
a = stamp(flowers, 3); base = col(152, 150, 134); f = a[..., None]; save("PaperC", aged(np.where(f > .75, base * (1 - f) + col(140, 82, 78) * f, base * (1 - f) + col(96, 112, 84) * f) + g, 40, .2))
# tiles 15 x 15 cm: every tile its own shade, grey grout, some cracked
k = 8; y, x = np.mgrid[0:N, 0:N]; c = N // k; u, v = x % c, y % c; e = np.minimum(np.minimum(u, c - 1 - u), np.minimum(v, c - 1 - v)); R = np.random.default_rng(3).random((k, k)).astype(np.float32); t = R[(y // c), (x // c)]
a = (col(190, 190, 178) * (1 - .10 * t[..., None])) * (.90 + .10 * np.clip(e / 9, 0, 1))[..., None]; gr = (e < 3)[..., None]; a = np.where(gr, col(92, 86, 74) * (.7 + .5 * fbm(8, 16, 3)[..., None]), a)
im = Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)); d = ImageDraw.Draw(im); r = random.Random(5)
for i, j in ((2, 5), (6, 1), (4, 3)):
    p = (i * c + r.uniform(8, c - 8), j * c + 4)
    while p[1] < (j + 1) * c - 6: q = (p[0] + r.uniform(-14, 14), p[1] + r.uniform(8, 22)); d.line((*p, q[0], min(q[1], (j + 1) * c - 4)), fill=(70, 64, 54), width=2); p = q
a = np.asarray(im).astype(np.float32) / 255; run = np.clip((noise(24, 7) - .62) * 4, 0, 1)[..., None]; save("WallTile", aged(a, 60, .10) * (1 - .22 * run * np.array([.3, .6, 1], np.float32)))
q = ((x // (N // 4) + y // (N // 4)) % 2)[..., None]; e = np.minimum(np.minimum(x % (N // 4), N // 4 - 1 - x % (N // 4)), np.minimum(y % (N // 4), N // 4 - 1 - y % (N // 4))); sp = noise(300, 11)[..., None]
save("Lino", aged((col(118, 96, 72) * q + col(166, 152, 122) * (1 - q)) * (.86 + .26 * sp) * np.where(e < 1.5, .72, 1)[..., None], 70, .30))
w = (noise(340, 21) * .6 + noise(170, 22) * .4)[..., None]; save("Carpet", aged(col(98, 74, 60) * (.62 + .75 * w), 80, .34))
yy, xx = np.mgrid[0:N, 0:N] / N; b = np.minimum(np.minimum(xx, 1 - xx) * 1.4, np.minimum(yy, 1 - yy)); m = stamp(damask, 8); dm = np.abs(xx - .5) * 1.5 + np.abs(yy - .5); red, nav, cre = col(108, 30, 28), col(34, 36, 56), col(168, 144, 104); A = np.empty((N, N, 3), np.float32); A[:] = red
A = A * (1 - m[..., None] * .7) + cre * m[..., None] * .7; ins = (dm < .30)[..., None]; A = np.where(ins, nav * (1 - m[..., None]) + cre * m[..., None], A); A = np.where((np.abs(dm - .31) < .012)[..., None], cre, A); brd = (b < .13)[..., None]; A = np.where(brd, nav * (1 - m[..., None]) + red * 1.5 * m[..., None], A)
for z in (.13, .025): A = np.where((np.abs(b - z) < .006)[..., None], cre, A)
A = np.where((b < .012)[..., None], cre * .8, A); wv = .80 + .28 * noise(420, 31)[..., None]; save("Rug", aged(A * wv, 90, .26))
def cloth(name, c1, c2, seed, stripes=0, checks=0):
    wv = (.84 + .16 * np.sin(x * math.pi * .9) * np.sin(y * math.pi * .9) + .10 * noise(256, seed))[..., None]; a = np.empty((N, N, 3), np.float32); a[:] = col(*c1); t = np.zeros((N, N), np.float32)
    if stripes: t += ((x * stripes / N) % 1 < .32)
    if checks: t += .5 * (((x * checks / N) % 1 < .5).astype(np.float32) + ((y * checks / N) % 1 < .5))
    t = np.clip(t, 0, 1)[..., None]; save(name, aged((a * (1 - t) + col(*c2) * t) * wv, seed, .24))
cloth("CurtainA", (122, 60, 44), (150, 104, 62), 101, 6); cloth("CurtainB", (118, 122, 104), (92, 100, 90), 111, 9); cloth("LinenBlue", (70, 84, 104), (112, 122, 130), 121, 0, 8); cloth("LinenRed", (112, 44, 40), (146, 122, 96), 131, 0, 6); cloth("LinenGrey", (120, 114, 102), (96, 92, 84), 141, 10); cloth("Mattress", (156, 148, 126), (120, 116, 108), 151, 14)
def veneer(name, dark, light, seed, knots=3):
    """Sawn wood, grain upright: growth rings cut lengthwise, pores, a worn varnish."""
    v = (np.arange(N) / N)[:, None]; u = (np.arange(N) / N)[None, :]; w = (noise(3, seed) - .5) * .10 + (noise(6, seed + 1) - .5) * .03; r = random.Random(seed); X = u + w
    for _ in range(knots): cx, cy = r.random(), r.random(); dx = (u - cx + .5) % 1 - .5; dy = ((v - cy + .5) % 1 - .5) * .28; q = np.exp(-(dx ** 2 + dy ** 2) / .0016); X = X + q * .06 * np.sign(dx) * np.minimum(np.abs(dx) / .01, 1)
    ring = .5 + .5 * np.sin(2 * math.pi * (X * 14 + .35 * np.sin(2 * math.pi * X * 3))); fine = cv2.resize(np.random.default_rng(seed).random((24, N)).astype(np.float32), (N, N), interpolation=cv2.INTER_CUBIC)
    pore = cv2.resize((np.random.default_rng(seed + 5).random((110, N)) > .93).astype(np.float32), (N, N), interpolation=cv2.INTER_LINEAR); t = np.clip(.55 * ring ** 1.6 + .45 * fine, 0, 1)[..., None]
    save(name, aged((col(*dark) * (1 - t) + col(*light) * t) * (1 - .32 * pore[..., None]), seed + 60, .26, (.30, .22, .16)))
veneer("VeneerDark", (44, 26, 16), (84, 52, 32), 201); veneer("VeneerMid", (92, 62, 38), (142, 102, 66), 211); veneer("VeneerPaint", (134, 134, 118), (150, 149, 132), 221, 0)
im = Image.new("RGB", (512, 720), (206, 200, 180)); d = ImageDraw.Draw(im); F = "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf"; d.text((60, 46), "NOTICE", font=ImageFont.truetype(F, 46), fill=(40, 36, 32)); r = random.Random(3); yv = 130
while yv < 660: w = r.randint(300, 392) if r.random() > .16 else r.randint(90, 240); d.line((60, yv, 60 + w, yv), fill=(94, 88, 80), width=5); yv += 21 if r.random() > .14 else 42
a = cv2.resize(np.asarray(im), (512, 512)).astype(np.float32) / 255; save("Paper", a * (.8 + .3 * noise(8, 2, 512)[..., None]))
# ---- outside: spray paint, sheet
def graffiti():
    """16 throw-ups and scrawls of a hand that does not exist: loops, arrows, drips. No words, nobody's tag."""
    A = np.zeros((2048, 2048, 4), np.uint8); C = [(34, 34, 38), (30, 30, 34), (36, 36, 40), (150, 30, 36), (26, 58, 116), (24, 96, 62), (208, 208, 204), (176, 92, 30)]
    for k in range(16):
        r = random.Random(500 + k); W, H = 512, 256; im = Image.new("L", (W * 2, H * 2), 0); d = ImageDraw.Draw(im); n = r.randint(5, 9); w = r.uniform(10, 20); x = 90.0; pts = []
        for i in range(n):
            s = (W * 2 - 180) / n; kind = r.randrange(5); y0, y1 = 130 + r.uniform(-20, 20), 380 + r.uniform(-20, 20)
            if kind == 0: pts += [(x, y1), (x + s * .2, y0), (x + s * .5, y1), (x + s * .75, y0), (x + s, y1 - 40)]
            elif kind == 1: pts += [(x + s * .5 + s * .52 * math.cos(t), (y0 + y1) / 2 + (y1 - y0) / 2 * math.sin(t)) for t in np.linspace(-2.6, 4.2, 9)]
            elif kind == 2: pts += [(x, y0 + 30), (x + s * .9, y0), (x + s * .1, y1), (x + s, y1 - 14)]
            elif kind == 3: pts += [(x + s * .3, y0), (x + s * .1, (y0 + y1) / 2), (x + s * .8, (y0 + y1) / 2 - 20), (x + s * .4, y1), (x - s * .1, y1 - 30)]
            else: pts += [(x, y0), (x + s * .1, y1), (x + s * .5, (y0 + y1) / 2), (x + s * .95, y0 + 20), (x + s, y1)]
            x += s
        P = []                                             # Catmull-Rom through them
        for i in range(len(pts) - 1):
            p0, p1, p2, p3 = (np.array(pts[min(max(j, 0), len(pts) - 1)], float) for j in (i - 1, i, i + 1, i + 2))
            for t in np.linspace(0, 1, 14, endpoint=False): P.append(.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3))
        for i, p in enumerate(P): q = w * (.75 + .35 * math.sin(i * .13)); d.ellipse((p[0] - q, p[1] - q, p[0] + q, p[1] + q), fill=255)
        for _ in range(r.randint(3, 8)): p = P[r.randrange(len(P))]; L = r.uniform(30, 120); d.line((p[0], p[1], p[0], p[1] + L), fill=220, width=5); d.ellipse((p[0] - 4, p[1] + L - 4, p[0] + 4, p[1] + L + 5), fill=230)
        if r.random() < .5: d.line((100, 440, W * 2 - 110, 410 + r.uniform(-20, 20)), fill=255, width=int(w * 1.1))
        a = np.asarray(im.resize((W, H), Image.LANCZOS)).astype(np.float32) / 255; mist = cv2.GaussianBlur(a, (0, 0), 7) * .5; sp = np.random.default_rng(k).random((H, W)); a = np.maximum(a * (.92 + .10 * fbm(k + 3, 8, 4)[:H, :W]), np.where(sp < mist, mist * 1.2, mist * .25)); c = C[k % len(C)] if k % 2 else (C[0] if k % 4 else C[6])
        X, Y = (k % 4) * W, (k // 4) * 512 + 128; A[Y:Y + H, X:X + W, :3] = c[::-1]; A[Y:Y + H, X:X + W, 3] = (np.clip(a, 0, 1) * 255).astype(np.uint8)
    B = np.zeros((1024, 2048, 4), np.uint8)
    for k in range(16): X, Y = (k % 4) * 512, k // 4; B[Y * 256:(Y + 1) * 256, X:X + 512] = A[Y * 512 + 128:Y * 512 + 384, X:X + 512]
    cv2.imwrite(os.path.join(OUT, "T_FI_Graffiti.png"), B)
graffiti()
wv = (.80 + .20 * np.sin(x * math.pi / 2) * np.sin(y * math.pi / 2))[..., None]; fold = (noise(5, 77) * .5 + noise(11, 78) * .5)[..., None]; save("TarpGreen", aged(col(38, 104, 62) * wv * (.70 + .55 * fold), 79, .20, (.5, .45, .36)))
# ---- old white paint on boards, grain and cracks along u
def aniso(cx, cy, seed): return cv2.resize(cv2.copyMakeBorder(np.random.default_rng(seed).random((cy, cx)).astype(np.float32), 2, 2, 2, 2, cv2.BORDER_WRAP), (N * (cx + 4) // cx, N * (cy + 4) // cy), interpolation=cv2.INTER_CUBIC)[2 * N // cy:2 * N // cy + N, 2 * N // cx:2 * N // cx + N]
def painted(name, seed, worn, light):
    grain = aniso(8, 512, seed) * .6 + aniso(16, 256, seed + 1) * .4; big = fbm(seed + 2, 3, 6); chips = aniso(48, 170, seed + 3) * .5 + aniso(20, 90, seed + 4) * .5
    off = np.clip((big * .62 + chips * .55 + grain * .12 - (1 - worn)) * 14, 0, 1); edge = np.clip(1 - np.abs(off - .5) * 2, 0, 1); wood = (.62 + .55 * grain)[..., None] * col(112, 104, 95)
    paint = col(*light) * (.90 + .13 * fbm(seed + 5, 6, 5))[..., None] * (1 - .16 * np.clip((grain - .60) * 6, 0, 1))[..., None]; dirt = np.clip((fbm(seed + 6, 4, 5) - .46) * 2.6, 0, 1)[..., None]
    a = paint * (1 - dirt * col(70, 78, 92) * .9) * (1 - off[..., None]) + wood * off[..., None]; save(name, a * (1 - .30 * edge)[..., None])
painted("PaintBoard", 300, .255, (206, 207, 203)); painted("PaintTrim", 330, .21, (216, 216, 211))
# ---- gravel: stones of three sizes over wet grit, with height -> normal
def gravel():
    from scipy.spatial import cKDTree
    H = fbm(400, 24, 4) * .18; C = (.30 + .16 * fbm(401, 60, 3))[..., None] * col(214, 206, 194); yy, xx = np.mgrid[0:N, 0:N].astype(np.float32); Q = np.stack([xx.ravel(), yy.ravel()], 1)
    wx, wy = (noise(40, 402) - .5) * 9, (noise(40, 403) - .5) * 9; Q2 = Q + np.stack([wx.ravel(), wy.ravel()], 1)
    for n, seed in ((5200, 1), (1500, 2), (240, 3)):
        g = np.random.default_rng(seed); p = g.random((n, 2)) * N; keep = g.random(n) < (.95, .75, .55)[seed - 1]; P = np.concatenate([p + np.array([i, j]) * N for i in (-1, 0, 1) for j in (-1, 0, 1)]); d, k = cKDTree(P).query(Q2, 2); a = (d[:, 1] - d[:, 0]).reshape(N, N) / (N / math.sqrt(n)); k = k[:, 0].reshape(N, N) % n
        h = np.clip(a * 1.7, 0, 1) ** .55; on = (a > .10) & keep[k]; s = (.42, .66, 1.0)[seed - 1]; tone = (.36 + .42 * g.random(n) ** 1.3)[k][..., None] * (col(206, 202, 196) + (g.random((n, 3)) - .5) * .10)[k] * (.86 + .24 * noise(200, 410 + seed))[..., None]
        C = np.where(on[..., None], tone * (.55 + .45 * h[..., None]), C * (1 - .30 * np.exp(-((a / .10) ** 2)) * keep[k])[..., None]); H = np.where(on, np.maximum(H, h * s * .8 + (g.random(n) * .2)[k]), H)
    C = aged(C * 1.5, 420, .18, (.7, .62, .5)); cv2.imwrite(os.path.join(OUT, "T_FC_Gravel_BC.png"), (np.clip(C, 0, 1)[..., ::-1] * 255).astype(np.uint8))
    b = cv2.GaussianBlur(np.pad(H, 8, "wrap"), (0, 0), 1.0); gx, gy = np.gradient(b, axis=1)[8:-8, 8:-8] * 9, np.gradient(b, axis=0)[8:-8, 8:-8] * 9; l = np.sqrt(gx * gx + gy * gy + 1); nr = np.stack([-gx / l, -gy / l, 1 / l], 2) * .5 + .5
    cv2.imwrite(os.path.join(OUT, "T_FC_Gravel_N.png"), (nr[..., ::-1] * 255).astype(np.uint8)); ao = np.clip(.45 + H * .75, 0, 1); cv2.imwrite(os.path.join(OUT, "T_FC_Gravel_ARM.png"), (np.dstack([np.zeros_like(ao), .82 - .12 * H, ao]) * 255).clip(0, 255).astype(np.uint8))
gravel()
