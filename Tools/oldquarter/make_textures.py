"""
LAST EXIT - procedural PBR textures of the Old Quarter map (numpy + OpenCV, no third-party images).

    python3 Tools/oldquarter/make_textures.py <out_dir>

Per surface: T_OQ_<name>_BC (sRGB base colour), _N (DirectX normal), _ORH (R occlusion, G roughness, B height). All tile.
"""
import os
import sys

import cv2
import numpy as np

OUT = sys.argv[1] if len(sys.argv) > 1 else "."
cv2.setNumThreads(2)


def rng(s):
    return np.random.default_rng(s)


def fft_noise(n, beta, seed, lo=0.0, hi=1e9):
    """Tileable 1/f^beta noise, 0..1; lo / hi limit the frequencies (cycles per tile)."""
    r = rng(seed)
    f = np.fft.fftfreq(n) * n
    k = np.hypot(*np.meshgrid(f, f))
    k[0, 0] = 1
    amp = np.where((k >= lo) & (k <= hi), k ** (-beta), 0)
    spec = np.fft.fft2(r.standard_normal((n, n))) * amp
    a = np.real(np.fft.ifft2(spec))
    a = (a - a.mean()) / (a.std() + 1e-9)
    return np.clip(a * 0.22 + 0.5, 0, 1).astype(np.float32)


def blur(a, s):
    p = int(s * 4) + 1
    return cv2.GaussianBlur(np.pad(a, p, mode="wrap"), (0, 0), s)[p:-p, p:-p]


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def spots(n, seed, lo, hi, share, soft=0.15):
    """Band-limited blobs covering about `share` of the surface."""
    a = blur(fft_noise(n, 0.1, seed, lo, hi), 1.0)
    t = np.quantile(a, 1 - share)
    return ss(t, t + soft * a.std() * 4, a)


def warp(a, dx, dy):
    n = a.shape[0]
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    big = np.pad(a, 64, mode="wrap")
    return cv2.remap(big, ((x + dx) % n + 64).astype(np.float32), ((y + dy) % n + 64).astype(np.float32), cv2.INTER_LINEAR)


def cracks(n, cells, seed, width):
    """Edges of a tileable Voronoi diagram with wobble: 1 in the crack."""
    r = rng(seed)
    pts = r.random((cells, 2)) * n
    lab, d1, d2 = voronoi(n, pts)
    e = d2 - d1
    w = fft_noise(n, 1.6, seed + 5, 2) * 40 - 20
    e = warp(e, w, warp(w, 100, 37))
    return 1 - ss(0, width, e)


def voronoi(n, pts):
    from scipy.spatial import cKDTree
    all_pts = np.concatenate([pts + np.array([i, j]) * n for i in (-1, 0, 1) for j in (-1, 0, 1)])
    idx = np.tile(np.arange(len(pts)), 9)
    y, x = np.mgrid[0:n, 0:n]
    d, i = cKDTree(all_pts).query(np.stack([x.ravel(), y.ravel()], 1), k=2, workers=2)
    return idx[i[:, 0]].reshape(n, n), d[:, 0].reshape(n, n).astype(np.float32), d[:, 1].reshape(n, n).astype(np.float32)


def col(*c):
    return np.array(c, np.float32) / 255


def mix(a, b, t):
    t = t[..., None] if t.ndim == 2 else t
    return a * (1 - t) + b * t


def save(name, bc, h, rough, strength, cavity=1.0):
    """h: height 0..1; strength: normal depth in pixels."""
    n = h.shape[0]
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength * 0.5
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength * 0.5
    nz = 1 / np.sqrt(gx * gx + gy * gy + 1)
    nrm = np.stack([-gx * nz, -gy * nz, nz], -1)     # image Y down = DirectX green
    ao = np.clip(1 - (blur(h, n / 90) - h) * 2.2 * cavity, 0.25, 1)
    bc = np.clip(bc * (0.55 + 0.45 * ao[..., None]), 0, 1)
    w = lambda s, a: cv2.imwrite(os.path.join(OUT, "T_OQ_%s_%s.png" % (name, s)), (np.clip(a, 0, 1) * 255 + 0.5).astype(np.uint8)[..., ::-1])
    w("BC", bc)
    w("N", nrm * 0.5 + 0.5)
    w("ORH", np.stack([ao, np.clip(rough, 0.03, 1), h], -1))
    print(name, n, "mean colour", (bc.reshape(-1, 3).mean(0) * 255).astype(int))


def bricks(n, rows, cols, seed, mortar, jitter=0.0, bond=0.5, roundness=6):
    """Running bond: returns (signed distance to the brick edge in px, brick id, u, v)."""
    r = rng(seed)
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    wob = fft_noise(n, 1.5, seed + 1, 3, 40) - 0.5
    x = x + wob * jitter * 2
    y = y + warp(wob, 90, 31) * jitter * 2
    rh, cw = n / rows, n / cols
    row = np.floor(y / rh).astype(int) % rows
    off = (row % 2) * bond * cw + r.uniform(-0.06, 0.06, rows)[row] * cw * (jitter > 0)
    xx = x + off
    c = np.floor(xx / cw).astype(int) % cols
    fy, fx = (y % rh), (xx % cw)
    dx, dy = np.minimum(fx, cw - fx) - mortar, np.minimum(fy, rh - fy) - mortar
    q = np.minimum(np.minimum(dx, dy), roundness)
    corner = roundness - np.hypot(np.maximum(roundness - dx, 0), np.maximum(roundness - dy, 0))
    d = np.where((dx < roundness) & (dy < roundness), corner, np.maximum(q, np.minimum(dx, dy)))
    return d, row * cols + c, fx / cw, fy / rh


def per_id(ids, seed, lo, hi):
    r = rng(seed)
    return r.uniform(lo, hi, int(ids.max()) + 1).astype(np.float32)[ids]


# ------------------------------------------------------------------------------------------------ surfaces

def cobble():
    """Granite setts, 2 m tile: rows of 12 cm stones, worn round, dirt in the joints."""
    n = 2048
    d, ids, u, v = bricks(n, 16, 14, 11, 9, jitter=16, roundness=34)
    dome = ss(-6, 60, d) ** 0.7
    tilt = (u - 0.5) * per_id(ids, 1, -0.16, 0.16) + (v - 0.5) * per_id(ids, 2, -0.16, 0.16)
    grain = fft_noise(n, 0.7, 3, 60)
    lump = fft_noise(n, 1.4, 4, 12, 120)
    h = np.clip(dome * (0.62 + per_id(ids, 5, -0.10, 0.10) + tilt + (lump - 0.5) * 0.3 + (grain - 0.5) * 0.12) + 0.08 * fft_noise(n, 1.0, 6, 40), 0, 1)
    tone = per_id(ids, 7, 0.68, 1.2)[..., None]
    warmth = per_id(ids, 8, 0, 1)
    stone = mix(col(104, 106, 110), col(122, 112, 102), warmth) * tone * (0.8 + 0.4 * grain[..., None])
    dirt = col(44, 38, 32) * (0.7 + 0.6 * fft_noise(n, 1.0, 9, 20)[..., None])
    moss = ss(0.62, 0.75, fft_noise(n, 1.7, 10, 1, 60)) * (1 - ss(0, 14, d))
    bc = mix(mix(stone, dirt, 1 - ss(-2, 12, d)), col(52, 62, 34), moss * 0.7)
    save("Cobble", bc, h, 0.62 + 0.25 * (1 - dome) + (grain - 0.5) * 0.2, 36)


def asphalt():
    n = 2048
    r = rng(21)
    ag = fft_noise(n, 0.15, 21, 160)
    stones = spots(n, 27, 90, 330, 0.34, 0.25)
    big = fft_noise(n, 1.8, 22, 1, 30)
    cr = np.maximum(cracks(n, 14, 23, 5), cracks(n, 90, 24, 3) * ss(0.55, 0.68, fft_noise(n, 2, 25, 1, 12)))
    patch = np.zeros((n, n), np.float32)
    for (x, y, w, hh) in ((300, 420, 620, 380), (1250, 1180, 420, 700)):
        patch[y:y + hh, x:x + w] = 1
    patch = blur(patch, 3)
    h = np.clip(0.5 + (big - 0.5) * 0.35 + stones * 0.16 + (fft_noise(n, 0.6, 26, 60) - 0.5) * 0.1 - cr * 0.4 + patch * 0.06, 0, 1)
    c = mix(col(58, 58, 60), col(98, 96, 93), stones * 0.75) * (0.78 + 0.45 * big[..., None])
    c = mix(c, c * 0.68, patch)
    c = mix(c, col(26, 24, 22), cr)
    save("Asphalt", c, h, 0.8 - 0.12 * stones + 0.1 * (big - 0.5), 14)


def pavement():
    """40 cm concrete slabs, 2.4 m tile, some cracked and stained."""
    n = 1024
    d, ids, u, v = bricks(n, 6, 6, 31, 2.2, jitter=1.5, bond=0.0, roundness=5)
    grain = fft_noise(n, 0.5, 32, 50)
    st = fft_noise(n, 1.7, 33, 1, 60)
    cr = cracks(n, 40, 34, 2.4) * (per_id(ids, 35, 0, 1) > 0.72)
    h = np.clip(ss(-3, 6, d) * (0.7 + per_id(ids, 36, -0.1, 0.1) + (u - 0.5) * per_id(ids, 37, -0.1, 0.1)) + (grain - 0.5) * 0.12 - cr * 0.35, 0, 1)
    c = col(120, 117, 111) * per_id(ids, 38, 0.8, 1.1)[..., None] * (0.72 + 0.5 * st[..., None]) * (0.88 + 0.24 * grain[..., None])
    c = mix(c, col(42, 38, 33), np.maximum(1 - ss(-1, 4, d), cr * 0.9))
    gum = spots(n, 39, 12, 45, 0.012)
    save("Pavement", mix(c, col(40, 40, 40), gum * 0.6), h, 0.78 + (grain - 0.5) * 0.2, 12)


def brick():
    n = 2048
    d, ids, u, v = bricks(n, 26, 8, 41, 7, jitter=4, roundness=7)
    grain = fft_noise(n, 0.8, 42, 30)
    chip = ss(0.66, 0.74, fft_noise(n, 1.2, 43, 10, 200))
    face = ss(-3, 5, d) * (1 - chip * 0.6 * (per_id(ids, 44, 0, 1) > 0.5))
    h = np.clip(face * (0.72 + per_id(ids, 45, -0.12, 0.12)) + (grain - 0.5) * 0.2 + 0.12, 0, 1)
    c = mix(col(134, 66, 46), col(92, 46, 38), per_id(ids, 46, 0, 1))
    c = mix(c, col(150, 98, 72), (per_id(ids, 47, 0, 1) > 0.86).astype(np.float32) * 0.8) * (0.7 + 0.6 * grain[..., None])
    mortar = col(136, 126, 112) * (0.65 + 0.6 * fft_noise(n, 0.9, 48, 30)[..., None])
    c = mix(c, mortar, 1 - ss(-2, 3, d))
    soot = ss(0.42, 0.8, fft_noise(n, 1.9, 49, 1, 40))
    save("Brick", c * (1 - 0.45 * soot[..., None]), h, 0.86 - 0.1 * (1 - grain), 20)
    return h, c * (1 - 0.35 * soot[..., None])


def plaster(bh, bc):
    """Painted lime plaster (white: tinted per building), flaked off to the bricks in places; 3 m tile."""
    n = 2048
    base = fft_noise(n, 1.7, 51, 2, 400)
    trowel = fft_noise(n, 1.1, 52, 8, 200)
    big = fft_noise(n, 2.1, 53, 1, 60)
    # flakes: ragged threshold with a thickness step
    edge = big + (fft_noise(n, 1.2, 54, 20, 300) - 0.5) * 0.16
    off = ss(0.815, 0.83, edge)
    thin = ss(0.765, 0.78, edge) * (1 - off)           # paint gone, plaster left
    cr = np.maximum(cracks(n, 16, 55, 3.2) * ss(0.45, 0.6, big), cracks(n, 160, 56, 2.0) * ss(0.58, 0.66, big)) * (1 - off)
    h = np.clip(mix((0.74 + (base - 0.5) * 0.18 + (trowel - 0.5) * 0.08 - thin * 0.04 - cr * 0.25)[..., None], (bh * 0.42)[..., None], off)[..., 0], 0, 1)
    paint = np.ones(3, np.float32) * 0.82 * (0.88 + 0.2 * base[..., None])
    under = col(150, 138, 120) * (0.8 + 0.35 * trowel[..., None])
    y = np.linspace(0, 1, n, dtype=np.float32)[:, None]
    # water streaks (vertical), tile because they come from noise stretched in y
    s = fft_noise(n, 0.9, 57, 3, 90)
    s = cv2.resize(cv2.resize(s, (n, 6), interpolation=cv2.INTER_AREA), (n, n), interpolation=cv2.INTER_CUBIC)
    s = np.clip((s - s.mean()) / s.std() * 0.22 + 0.5, 0, 1)
    c = mix(paint, under, thin)
    c = c * (1 - 0.30 * (ss(0.45, 1.0, s) * ss(0.35, 0.7, big))[..., None]) * (1 - 0.22 * ss(0.4, 0.8, fft_noise(n, 1.9, 58, 1, 30))[..., None])
    c = mix(c, col(52, 46, 40), cr * 0.85)
    c = mix(c, bc * 0.95, off)
    save("Plaster", c, h, mix((0.7 + (base - 0.5) * 0.15)[..., None], np.full((n, n, 1), 0.9), off)[..., 0], 26)
    # mask of the paint in the ORH alpha is not needed: the tint is multiplied, brick keeps some of it


def concrete():
    n = 1024
    b, f = fft_noise(n, 1.7, 61, 1, 80), fft_noise(n, 0.6, 62, 50)
    holes = spots(n, 63, 40, 160, 0.006)
    x = np.mgrid[0:n, 0:n][1]
    form = 1 - ss(0, 2.5, np.minimum(x % 256, 256 - x % 256).astype(np.float32))
    cr = cracks(n, 7, 64, 2.4)
    h = np.clip(0.62 + (b - 0.5) * 0.25 + (f - 0.5) * 0.12 - holes * 0.3 + form * 0.12 - cr * 0.3, 0, 1)
    c = col(126, 124, 119) * (0.80 + 0.32 * b[..., None]) * (0.92 + 0.16 * f[..., None])
    save("Concrete", mix(mix(c, col(58, 54, 50), holes), col(46, 42, 38), cr * 0.8), h, 0.8 + (f - 0.5) * 0.15, 14)


def stone():
    """Large dressed stone blocks: plinths, churches, arches."""
    n = 1024
    d, ids, u, v = bricks(n, 5, 3, 71, 3.4, jitter=4, roundness=10)
    g, l = fft_noise(n, 0.8, 72, 20), fft_noise(n, 1.6, 73, 4, 120)
    h = np.clip(ss(-3, 12, d) * (0.62 + per_id(ids, 74, -0.1, 0.1) + (l - 0.5) * 0.4) + (g - 0.5) * 0.18 + 0.05, 0, 1)
    c = mix(col(142, 132, 114), col(112, 107, 98), per_id(ids, 75, 0, 1)) * (0.68 + 0.55 * l[..., None]) * (0.86 + 0.28 * g[..., None])
    save("Stone", mix(c, col(58, 52, 44), 1 - ss(-1, 6, d)), h, 0.84 + (g - 0.5) * 0.14, 20)


def rooftile():
    """Clay pan tiles, 2 m tile: 10 columns, 8 courses."""
    n = 1024
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    cols, rows = 10, 8
    cw, rh = n / cols, n / rows
    c = np.floor(x / cw).astype(int)
    yy = y + rng(81).uniform(-6, 6, cols).astype(np.float32)[c]
    r = np.floor(yy / rh).astype(int) % rows
    fx, fy = (x % cw) / cw, (yy % rh) / rh
    prof = np.where(fx < 0.62, np.sin(fx / 0.62 * np.pi), -0.45 * np.sin((fx - 0.62) / 0.38 * np.pi))
    ids = r * cols + c
    g = fft_noise(n, 0.9, 82, 20)
    h = np.clip(0.42 + prof * 0.3 + fy * 0.24 - 0.12 + per_id(ids, 83, -0.05, 0.05) + (g - 0.5) * 0.08, 0, 1)
    bcx = mix(col(148, 76, 50), col(96, 54, 42), per_id(ids, 84, 0, 1)) * (0.66 + 0.6 * g[..., None])
    moss = ss(0.56, 0.7, fft_noise(n, 1.7, 85, 2, 60)) * (0.4 + 0.6 * (fx > 0.6))
    bcx = mix(bcx, col(58, 62, 40), moss * 0.75)
    save("RoofTile", bcx * (0.55 + 0.45 * ss(0.0, 0.12, fy))[..., None], h, 0.82 + (g - 0.5) * 0.15, 34)


def metal():
    """Painted sheet steel (white: tinted), scratched, rust from the edges of the chips."""
    n = 1024
    big, f = fft_noise(n, 1.8, 91, 2, 200), fft_noise(n, 0.8, 92, 40)
    rust = ss(0.62, 0.72, big + (fft_noise(n, 1.2, 93, 20, 300) - 0.5) * 0.22)
    h = np.clip(0.6 + (f - 0.5) * 0.05 + rust * ((f - 0.5) * 0.4 - 0.03), 0, 1)
    s = fft_noise(n, 1.0, 94, 5, 100)
    s = cv2.resize(cv2.resize(s, (n, 16), interpolation=cv2.INTER_AREA), (n, n), interpolation=cv2.INTER_CUBIC)
    s = np.clip((s - s.mean()) / s.std() * 0.2 + 0.5, 0, 1)
    paint = np.ones(3, np.float32) * 0.72 * (0.88 + 0.2 * big[..., None])
    rc = mix(col(112, 58, 30), col(58, 34, 24), fft_noise(n, 1.0, 95, 20))
    c = mix(mix(paint, rc * 1.1, ss(0.62, 1.0, s) * 0.6), rc, rust)
    save("PaintedMetal", c, h, 0.42 + 0.45 * rust + (f - 0.5) * 0.1, 12)
    r2 = fft_noise(n, 1.4, 96, 2, 300)
    c2 = mix(col(120, 64, 34), col(52, 36, 30), r2) * (0.7 + 0.6 * f[..., None])
    save("Rust", c2, np.clip(0.5 + (r2 - 0.5) * 0.5 + (f - 0.5) * 0.3, 0, 1), 0.82 + (f - 0.5) * 0.2, 12)


def wood():
    """Weathered boards (vertical grain), 1.6 m tile, 10 boards."""
    n = 1024
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    b = 10
    bw = n / b
    c = np.floor(x / bw).astype(int)
    fx = x % bw
    base = fft_noise(n, 1.1, 101, 4, 300)
    g = cv2.resize(cv2.resize(base, (n, 40), interpolation=cv2.INTER_AREA), (n, n), interpolation=cv2.INTER_CUBIC)
    g = np.clip((g - g.mean()) / g.std() * 0.22 + 0.5, 0, 1)
    g = warp(g, (fft_noise(n, 2.0, 102, 1, 8) - 0.5) * 60, np.zeros((n, n), np.float32))
    e = np.minimum(fx, bw - fx)
    h = np.clip(ss(0, 4, e) * (0.62 + rng(103).uniform(-0.1, 0.1, b).astype(np.float32)[c]) + (g - 0.5) * 0.35, 0, 1)
    tone = rng(104).uniform(0.7, 1.15, b).astype(np.float32)[c][..., None]
    cc = mix(col(126, 104, 80), col(66, 52, 42), g) * tone
    save("Wood", mix(cc, col(18, 15, 13), 1 - ss(0, 3, e)), h, 0.78 + (g - 0.5) * 0.2, 16)


def interior():
    n = 1024
    # patterned cement tiles ("karo"), 20 cm, 1.6 m tile
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    t = n / 8
    fx, fy = (x % t) / t - 0.5, (y % t) / t - 0.5
    r = np.hypot(fx, fy)
    a = np.arctan2(fy, fx)
    star = (r < 0.24 + 0.12 * np.cos(4 * a)).astype(np.float32)
    ring = (np.abs(np.hypot(np.abs(fx) - 0.5, np.abs(fy) - 0.5) - 0.3) < 0.045).astype(np.float32)
    ids = (np.floor(y / t) * 8 + np.floor(x / t)).astype(int)
    d = np.minimum(np.minimum(x % t, t - x % t), np.minimum(y % t, t - y % t))
    dirt = fft_noise(n, 1.7, 111, 1, 80)
    f = fft_noise(n, 0.7, 112, 40)
    c = np.ones((n, n, 3), np.float32) * col(158, 148, 128)
    c = mix(c, col(94, 52, 42), blur(star, 1))
    c = mix(c, col(58, 66, 70), blur(ring, 1)) * per_id(ids, 113, 0.82, 1.05)[..., None]
    c = mix(c * (0.55 + 0.6 * (1 - dirt)[..., None]), col(44, 40, 36), 1 - ss(0.5, 2.5, d))
    save("FloorTile", c, np.clip(0.6 * ss(0, 3, d) + per_id(ids, 114, -0.05, 0.05) + 0.2 + (f - 0.5) * 0.05, 0, 1), 0.45 + 0.4 * dirt, 8)
    # stained interior plaster
    b = fft_noise(n, 1.9, 121, 1, 60)
    stain = ss(0.6, 0.72, b) * (1 - 0.6 * ss(0.72, 0.8, b))
    c = col(148, 142, 122) * (0.78 + 0.3 * fft_noise(n, 1.3, 122, 3)[..., None])
    c = mix(c, col(92, 76, 50), stain * 0.7)
    mould = ss(0.68, 0.74, fft_noise(n, 1.3, 123, 3, 200)) * ss(0.5, 0.7, b)
    cr = cracks(n, 8, 124, 2.2)
    save("InteriorWall", mix(mix(c, col(34, 36, 28), mould * 0.85), col(50, 46, 40), cr * 0.7),
         np.clip(0.6 + (fft_noise(n, 1.4, 125, 3) - 0.5) * 0.2 - cr * 0.2, 0, 1), 0.82 - 0.2 * mould, 8)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    cobble()
    asphalt()
    pavement()
    plaster(*brick())
    concrete()
    stone()
    rooftile()
    metal()
    wood()
    interior()


def sign_atlas():
    """2 x 8 painted shop boards (generic trade words, invented; no real brands)."""
    from PIL import Image, ImageDraw, ImageFont
    import glob
    words = ["ECZANE", "BAKKAL", "OTEL", "BERBER", "KASAP", "TAMİRCİ", "ÇAY EVİ", "TERZİ", "KUYUMCU", "LOKANTA", "FIRIN", "NALBUR", "SAHAF",
             "ELEKTRİK", "HASTANE"]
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
    a = mix(a, col(120, 112, 100), wear * 0.75) * (0.72 + 0.4 * fft_noise(n, 1.8, 132, 2)[..., None])
    cv2.imwrite(os.path.join(OUT, "T_OQ_SignAtlas_BC.png"), (np.clip(a, 0, 1) * 255).astype(np.uint8)[..., ::-1])
    print("SignAtlas", [os.path.basename(f) for f in fonts])


if __name__ == "__main__":
    sign_atlas()
