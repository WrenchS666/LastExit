"""
LAST EXIT - forest city textures from Poly Haven scans (CC0): python3 textures.py <SourceArt/Downloaded> <out_dir>
surfaces.json: which scan each building material uses (the Unreal builder imports the scans from the download folder). Foliage atlas: T_FC_FirCards_BC (alpha) / _N,
branches composed from the scanned fir twigs. Everything a model brings along is copied as T_FC_<model>_<map>.
"""
import json
import os
import sys

import cv2
import numpy as np

SRC, OUT = sys.argv[1:3]
os.makedirs(OUT, exist_ok=True)
# slot -> scan
SURF = {"Plaster": "painted_plaster_wall", "PlasterWorn": "worn_mossy_plasterwall", "PlasterPeel": "peeling_painted_wall", "PlasterBroken": "rough_plaster_broken", "Brick": "red_brick_03", "BrickMoss": "brick_moss_001",
        "Stone": "mossy_brick", "Concrete": "concrete_wall_008", "ConcreteMoss": "concrete_moss", "RoofSlate": "roof_slates_02", "RoofTile": "grey_roof_tiles_02", "PaintedMetal": "rusty_painted_metal",
        "Rust": "rust_coarse_01", "Corrugated": "rusty_corrugated_iron", "Wood": "weathered_peeling_timber", "Siding": "weathered_plank_siding", "FloorTile": "floor_tiles_09", "FloorWood": "old_wooden_floor_02",
        "InteriorWall": "damaged_plaster", "Pavement": "overgrown_concrete_pavers", "Cobble": "mossy_cobblestone", "Asphalt": "road_damaged", "AsphaltB": "asphalt_04", "Leaves": "forest_leaves_02",
        "Forest": "forest_ground_04", "ForestB": "leaves_forest_ground", "Mud": "brown_mud_leaves_01", "Trail": "rocky_trail", "Rubble": "rubble", "MossRock": "mossy_rock", "Bark": "pine_bark"}
json.dump({k: {"BC": v + "/Diffuse.jpg", "N": v + "/nor_dx.jpg", "ARM": v + "/arm.jpg"} for k, v in SURF.items()}, open(os.path.join(OUT, "surfaces.json"), "w"), indent=1)

# ------------------------------------------------------------------------------------------------ old machine paint: pale, tinted per material, chipped down to the rust scan
def machine_paint(n=1024):
    g = np.random.default_rng(21)

    def cloud(cell, sx=1.0):                             # noise that tiles
        k = n // cell; kx = max(2, int(k * sx)); a = np.pad(g.random((k, kx)).astype(np.float32), 3, mode="wrap")
        b = cv2.resize(a, (int((kx + 6) * n / kx), int((k + 6) * n / k)), interpolation=cv2.INTER_CUBIC); o, q = int(3 * n / k), int(3 * n / kx)
        return b[o:o + n, q:q + n]
    rust, rn, ra = (cv2.resize(cv2.imread(os.path.join(SRC, "rust_coarse_01", f)), (n, n), interpolation=cv2.INTER_AREA).astype(np.float32) for f in ("Diffuse.jpg", "nor_dx.jpg", "arm.jpg"))
    chips = cloud(256) * .38 + cloud(64) * .30 + cloud(16) * .20 + cloud(8) * .12
    m = np.clip((chips - np.quantile(chips, .925)) / .018, 0, 1); near = cv2.GaussianBlur(m, (0, 0), 7, borderType=cv2.BORDER_WRAP if False else cv2.BORDER_REFLECT)
    dirt = np.clip(cloud(128) * .5 + cloud(32) * .3 + cloud(8) * .2 - .42, 0, 1) * .55 + np.clip(cloud(256, 14) - .62, 0, 1) * .5
    c = np.dstack([196 - 0 * m, 200 - 0 * m, 202 - 0 * m]) * (1 - dirt * .55)[..., None] * (1 + (cloud(4) - .5) * .05)[..., None]
    c = c * (1 - near[..., None] * np.array([.75, .50, .28]) * .8)
    bc = c * (1 - m[..., None]) + rust * .8 * m[..., None]
    h = cv2.GaussianBlur((1 - m) * 1.6 + cloud(8) * .10, (0, 0), .8); gy, gx = np.gradient(h); f = np.dstack([gx * 0, gx, gx]) * 0
    nx, ny = -gx * 1.2, -gy * 1.2; nz = np.ones_like(nx); l = np.sqrt(nx * nx + ny * ny + 1)
    flat = np.dstack([nz / l, ny / l, nx / l]) * 127.5 + 127.5; w = (m * .8)[..., None]; nr = flat * (1 - w) + rn * w
    arm = np.dstack([np.zeros((n, n)), np.clip(.40 + dirt * .45 + cloud(16) * .08, 0, 1) * 255, np.full((n, n), 255.0)]); arm = arm * (1 - m[..., None]) + ra * m[..., None]
    for k, im in (("BC", bc), ("N", nr), ("ARM", arm)): cv2.imwrite(os.path.join(OUT, "T_FC_MachinePaint_%s.png" % k), np.clip(im, 0, 255).astype(np.uint8))


machine_paint()
if "--paint" in sys.argv: sys.exit()

# ------------------------------------------------------------------------------------------------ fir branches
d = os.path.join(SRC, "fir_sapling_medium", "textures", "fir_sapling_medium_twigs_")
rgb, nor = cv2.imread(d + "diff_1k.jpg").astype(np.float32), cv2.imread(d + "nor_gl_1k.jpg").astype(np.float32)
nor[..., 1] = 255 - nor[..., 1]                          # to DirectX
lum = rgb.max(2)
al = np.clip((cv2.GaussianBlur(lum, (0, 0), .6) - 14) / 26, 0, 1)
# The five sprays of the scan: boxes in the 1k sheet, each growing upwards.
BOX = [(190, 40, 445, 330), (660, 40, 965, 380), (300, 400, 665, 800), (645, 450, 985, 855), (500, 250, 650, 410)]
SPRAY = []
for x0, y0, x1, y1 in BOX:
    a = al[y0:y1, x0:x1].copy()
    k, lab, st, _ = cv2.connectedComponentsWithStats((cv2.dilate(a, np.ones((5, 5))) > .3).astype(np.uint8))
    a *= lab == 1 + np.argmax(st[1:, 4])
    SPRAY.append((rgb[y0:y1, x0:x1], nor[y0:y1, x0:x1], a))
rng = np.random.default_rng(5)
W, H = 1024, 512


def paste(C, N, A, spray, x, y, size, ang, shade):
    c, n, a = spray
    h, w = a.shape
    s = size / h
    M = cv2.getRotationMatrix2D((w / 2, h), ang, s)
    M[:, 2] += (x - w / 2, y - h)
    q = lambda im: cv2.warpAffine(im, M, (W, H), flags=cv2.INTER_AREA if s < .7 else cv2.INTER_LINEAR)
    a2 = q(a); m = a2[..., None]
    r = np.radians(ang)
    nn = q(n); v = nn / 127.5 - 1                       # turn the normals with the twig
    vx, vy = v[..., 2] * np.cos(r) + v[..., 1] * -np.sin(r), v[..., 2] * np.sin(r) + v[..., 1] * np.cos(r)
    nn = np.dstack([v[..., 0], vy, vx]) * 127.5 + 127.5
    C[:] = C * (1 - m) + q(c) * shade * m; N[:] = N * (1 - m) + nn * m; A[:] = np.maximum(A, a2)


def branch(dead=0.0, density=1.0):
    C, N, A = np.zeros((H, W, 3), np.float32), np.zeros((H, W, 3), np.float32) + (255, 128, 128), np.zeros((H, W), np.float32)
    n = int(34 * density)
    order = []
    for i in range(n):
        t = .10 + .86 * (i + .5) / n
        for side in (-1, 1):
            order.append((rng.uniform(0, 1), t + rng.uniform(-.02, .02), side))
    order.append((2, .97, 0))
    for _, t, side in sorted(order):
        x = 14 + t * (W - 60); y = H / 2 + 14 * np.sin(t * 5)
        reach = (H * .54) * (1 - .62 * t) * (.55 + .45 * min(1, t / .16)) * rng.uniform(.72, 1.08)
        if side == 0: reach = 150
        if rng.random() < dead: continue
        paste(C, N, A, SPRAY[rng.integers(0, 4) if reach > 95 else 4], x, y, max(reach, 60), -90 + side * rng.uniform(38, 62), rng.uniform(.55, 1.08) * (1 - .25 * (1 - t)))
    # the wood in the middle
    pts = np.array([(14 + t * (W - 90), H / 2 + 14 * np.sin(t * 5)) for t in np.linspace(0, 1, 30)])
    for i in range(29):
        w = int(round(11 * (1 - i / 29) + 3))
        for im, col in ((C, (38, 48, 60)), (A, 1.0)):
            cv2.line(im, tuple(pts[i].astype(int)), tuple(pts[i + 1].astype(int)), col, w, cv2.LINE_AA)
    return C, N, A


sheets = [branch(), branch(.06, .9), branch(.42, .8), branch(.9, .8)]
C = np.vstack([s[0] for s in sheets]); N = np.vstack([s[1] for s in sheets]); A = np.vstack([s[2] for s in sheets])
# Colour bleeds past the needles, so the mips do not get dark edges.
m = (A > .25).astype(np.float32); f, w = C * m[..., None], m.copy()
for r in (3, 9, 27, 81):
    b, bw = cv2.GaussianBlur(f, (0, 0), r), cv2.GaussianBlur(w, (0, 0), r)
    C = np.where((m[..., None] > 0), C, np.where(bw[..., None] > 1e-3, b / np.maximum(bw[..., None], 1e-3), C)); m = np.maximum(m, bw > .02); f, w = C * m[..., None], m.astype(np.float32)
C = C * np.array([1.0, 1.0, .96]) * 1.15
cv2.imwrite(os.path.join(OUT, "T_FC_FirCards_BC.png"), np.dstack([np.clip(C, 0, 255), A * 255]).astype(np.uint8))
cv2.imwrite(os.path.join(OUT, "T_FC_FirCards_N.png"), np.clip(N, 0, 255).astype(np.uint8))
print("surfaces", len(SURF), "cards alpha", [round(float(s[2].mean()), 2) for s in sheets])


# ------------------------------------------------------------------------------------------------ shop signs
def seeded(s):
    return np.random.default_rng(s)


def fft_noise(n, beta, seed, lo=0.0, hi=1e9):
    """Tileable 1/f^beta noise, 0..1; lo / hi limit the frequencies (cycles per tile)."""
    r = seeded(seed)
    f = np.fft.fftfreq(n) * n
    k = np.hypot(*np.meshgrid(f, f))
    k[0, 0] = 1
    amp = np.where((k >= lo) & (k <= hi), k ** (-beta), 0)
    spec = np.fft.fft2(r.standard_normal((n, n))) * amp
    a = np.real(np.fft.ifft2(spec))
    a = (a - a.mean()) / (a.std() + 1e-9)
    return np.clip(a * 0.22 + 0.5, 0, 1).astype(np.float32)


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def col(*c):
    return np.array(c, np.float32) / 255


def mix(a, b, t):
    t = t[..., None] if t.ndim == 2 else t
    return a * (1 - t) + b * t


def sign_atlas():
    """2 x 8 painted shop boards (generic trade words, invented; no real brands)."""
    from PIL import Image, ImageDraw, ImageFont
    import glob
    words = ["DINER", "HARDWARE", "MOTEL", "BARBER", "BUTCHER", "AUTO REPAIR", "COFFEE", "TAILOR", "PAWN SHOP", "BAKERY", "PHARMACY", "BOOKS", "LUMBER CO.",
             "RADIO", "HOSPITAL"]
    pal = [((168, 20, 24), (240, 236, 226)), ((22, 70, 52), (236, 214, 130)), ((20, 32, 66), (238, 232, 214)), ((214, 204, 180), (120, 26, 22)),
           ((226, 180, 44), (30, 26, 22)), ((34, 34, 36), (222, 96, 36)), ((122, 44, 26), (242, 226, 190)), ((56, 88, 118), (240, 240, 234))]
    fonts = [f for k in ("DejaVuSans-Bold.ttf", "DejaVuSerif-Bold.ttf", "DejaVuSansCondensed-Bold.ttf", "LiberationSans-Bold.ttf") for f in glob.glob("/usr/share/fonts/**/" + k, recursive=True)]
    im = Image.new("RGB", (2048, 2048))
    d = ImageDraw.Draw(im)
    for i, w in enumerate(words):
        x, y = (i % 2) * 1024, (i // 2) * 256
        ww = 2048 if i == 14 else 1024
        bg, fg = pal[(i * 3) % 8]
        bg, fg = ((226, 226, 220), (170, 18, 22)) if i == 14 else (bg, fg)
        d.rectangle((x, y, x + ww, y + 256), fill=bg)
        d.rectangle((x + 14, y + 14, x + ww - 15, y + 241), outline=fg, width=5)
        size = 190
        while True:
            f = ImageFont.truetype(fonts[i % len(fonts)], size)
            b = d.textbbox((0, 0), w, font=f)
            if b[2] - b[0] < 900:
                break
            size -= 6
        d.text((x + ww / 2 - (b[0] + b[2]) / 2, y + 128 - (b[1] + b[3]) / 2), w, font=f, fill=fg)
    a = np.asarray(im).astype(np.float32) / 255
    n = 2048
    wear = ss(0.60, 0.70, fft_noise(n, 1.5, 131, 4, 300))
    a = mix(a, col(120, 112, 100), wear * 0.9) * (0.72 + 0.4 * fft_noise(n, 1.8, 132, 2)[..., None])
    cv2.imwrite(os.path.join(OUT, "T_FC_SignAtlas_BC.png"), (np.clip(a, 0, 1) * 255).astype(np.uint8)[..., ::-1])
    print("SignAtlas", [os.path.basename(f) for f in fonts])


sign_atlas()
