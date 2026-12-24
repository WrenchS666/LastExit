"""LAST EXIT - blood on walls, floors and bodies: draws the 2 x 2 atlas T_LE_Blood (R cover, G thickness) and its normal map.

    python Tools/make_blood.py <out_dir>          then Tools/import_blood.py in the editor

Cells: 0 a splash with its drops, 1 fine spray, 2 a pool, 3 what a bullet leaves in cloth and skin."""
import math
import os
import sys

import cv2
import numpy as np

N, S = 512, 4                      # a cell, drawn four times as large
rng = np.random.default_rng(11)


def noise(n, cells, seed):
    r = np.random.default_rng(seed); g = r.random((cells + 3, cells + 3)).astype(np.float32); k = n / cells
    return cv2.resize(g, None, fx=k, fy=k, interpolation=cv2.INTER_CUBIC)[int(k):int(k) + n, int(k):int(k) + n]


def blob(img, x, y, r, seed, rough=.28, n=72):
    """Closed wobbly outline."""
    q = np.random.default_rng(seed); ph, am = q.random(7) * 6.28, q.uniform(.3, 1, 7) / np.arange(1, 8) ** .8
    t = np.arange(n) * 2 * math.pi / n; w = 1 + rough * sum(a * np.sin((i + 2) * t + p) for i, (a, p) in enumerate(zip(am, ph))) / 2
    cv2.fillPoly(img, [np.round(np.stack([x + r * w * np.cos(t), y + r * w * np.sin(t)], 1) * 16).astype(np.int32)], 255, cv2.LINE_AA, 4)


def drop(img, x, y, r, a, stretch):
    cv2.ellipse(img, (int(x * 16), int(y * 16)), (int(r * stretch * 16), int(r * 16)), math.degrees(a), 0, 360, 255, -1, cv2.LINE_AA, 4)


def cell(kind):
    M = N * S; c = M / 2; img = np.zeros((M, M), np.uint8)
    if kind == 0:
        blob(img, c, c, M * .15, 3, .5)
        for i in range(34):                                      # thrown outwards: a tail, a neck, a drop
            a, d = rng.random() * 6.283, M * (.13 + .30 * rng.random() ** 1.4); r = M * rng.uniform(.004, .017) * (1.25 - d / M * 1.6); x, y = c + d * math.cos(a), c + d * math.sin(a)
            drop(img, x, y, r, a, rng.uniform(1.2, 2.8))
            if d < M * .30 and rng.random() < .6: cv2.line(img, (int(c + M * .1 * math.cos(a)), int(c + M * .1 * math.sin(a))), (int(x), int(y)), 255, max(2, int(r * .55)), cv2.LINE_AA)
        for i in range(90): a, d = rng.random() * 6.283, M * rng.uniform(.12, .47); drop(img, c + d * math.cos(a), c + d * math.sin(a), M * rng.uniform(.0014, .005), a, rng.uniform(1, 2.4))
    elif kind == 1:
        for i in range(780):
            a, d = rng.random() * 6.283, M * min(.485, abs(rng.normal(0, .17))); r = M * min(.013, .0011 * math.exp(abs(rng.normal(0, .95)))) * (1.15 - d / M); drop(img, c + d * math.cos(a), c + d * math.sin(a), max(r, 1.2), a, 1 + d / M * rng.uniform(1, 5))
        for i in range(5): a, d = rng.random() * 6.283, M * rng.uniform(.02, .12); blob(img, c + d * math.cos(a), c + d * math.sin(a), M * rng.uniform(.012, .03), 40 + i, .5)
    elif kind == 2:
        blob(img, c, c, M * .30, 21, .42, 160); blob(img, c + M * .16, c - M * .13, M * .15, 22, .4); blob(img, c - M * .19, c + M * .14, M * .13, 23, .4)
        for i in range(16): a, d = rng.random() * 6.283, M * rng.uniform(.36, .47); drop(img, c + d * math.cos(a), c + d * math.sin(a), M * rng.uniform(.003, .012), a, rng.uniform(1, 1.6))
    else:
        blob(img, c, c, M * .055, 31, .5)
        for i in range(9): a = rng.random() * 6.283; drop(img, c + M * .06 * math.cos(a), c + M * .06 * math.sin(a), M * .013, a, 2.6)
    # Surface tension rounds every edge; the thickness comes from how far in one is.
    m = cv2.GaussianBlur(img, (0, 0), M * .0016); m = np.clip((m.astype(np.float32) / 255 - .5) * 3 + .5, 0, 1)
    dist = cv2.distanceTransform((m > .5).astype(np.uint8), cv2.DIST_L2, 5) / M
    thick = 1 - np.exp(-dist / {0: .010, 1: .004, 2: .016, 3: .02}[kind])
    cover = m
    if kind == 3:                                                # soaked round the hole, ragged where the cloth drank it
        y, x = np.mgrid[0:M, 0:M].astype(np.float32); r = np.hypot(x - c, y - c) / M; a = np.arctan2(y - c, x - c)
        w = noise(M, 9, 5) * .6 + noise(M, 34, 6) * .3 + noise(M, 120, 7) * .1
        soak = np.clip((.27 + .16 * (w - .5) * 2 - r) / .10, 0, 1); cover = np.maximum(m, soak * (.72 + .28 * noise(M, 150, 8))); thick = np.maximum(thick * 1.0, soak * .42 * w); thick[m > .5] = 1
    h = cv2.GaussianBlur(thick * cover, (0, 0), 3)
    if kind == 3: h = h - 1.6 * cv2.GaussianBlur((m > .5).astype(np.float32), (0, 0), M * .008)     # the hole goes in
    down = lambda q: cv2.resize(q.astype(np.float32), (N, N), interpolation=cv2.INTER_AREA)
    cover, thick, h = down(cover), down(thick), down(h); gx, gy = cv2.Sobel(h, cv2.CV_32F, 1, 0, ksize=3) * 2.2, cv2.Sobel(h, cv2.CV_32F, 0, 1, ksize=3) * 2.2
    n = np.dstack([-gx, -gy, np.ones_like(gx)]); n /= np.linalg.norm(n, axis=2, keepdims=True)
    edge = np.zeros((N, N), np.float32); edge[6:-6, 6:-6] = 1
    return cover * cv2.GaussianBlur(edge, (0, 0), 2), thick, n


out = sys.argv[1]; os.makedirs(out, exist_ok=True); C = [cell(k) for k in range(4)]
grid = lambda f: np.vstack([np.hstack([f(C[0]), f(C[1])]), np.hstack([f(C[2]), f(C[3])])])
cover, thick, n = grid(lambda c: c[0]), grid(lambda c: c[1]), grid(lambda c: c[2])
cv2.imwrite(os.path.join(out, "T_LE_Blood.png"), (np.dstack([np.zeros_like(cover), thick, cover]) * 255).clip(0, 255).astype(np.uint8))
cv2.imwrite(os.path.join(out, "T_LE_Blood_N.png"), ((n[:, :, ::-1] * .5 + .5) * 255).clip(0, 255).astype(np.uint8))
