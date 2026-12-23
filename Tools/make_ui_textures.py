"""LAST EXIT - textures of the interface (numpy + OpenCV, no source pictures): make_ui_textures.py <output folder>

White with alpha; the interface tints them. slab: worn paint of a lit sign / selected line. panel: soiled sheet metal.
wear: what has flaked off lettering (drawn over it in the colour below). lens: dirt and rain on the camera glass.
glow: light around a lit sign. static: noise of a lost signal."""
import os
import sys

import cv2
import numpy as np

OUT = sys.argv[1]
R = np.random.default_rng(23)


def noise(w, h, cell, octaves=5, fall=0.55, stretch=(1, 1)):
    out = np.zeros((h, w), np.float32); a = 1.0; s = 0.0
    for _ in range(octaves):
        gw, gh = max(2, int(w / cell / stretch[0]) + 2), max(2, int(h / cell / stretch[1]) + 2)
        out += a * cv2.resize(R.random((gh, gw), np.float32), (w, h), interpolation=cv2.INTER_CUBIC); s += a; a *= fall; cell = max(1.0, cell / 2)
    out /= s
    return (out - out.min()) / (out.max() - out.min())


def step(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def scratches(w, h, n, length, strength, slope=0.08):
    im = np.zeros((h, w), np.uint8)
    for _ in range(n):
        x, y = R.integers(0, w), R.integers(0, h); l = R.exponential(length); a = R.normal(0, slope) + (np.pi if R.random() < .5 else 0)
        cv2.line(im, (int(x), int(y)), (int(x + l * np.cos(a)), int(y + l * np.sin(a))), int(R.integers(60, 255) * strength), 1, cv2.LINE_AA)
    return im.astype(np.float32) / 255


def edge(w, h, rough, depth):
    """1 inside, 0 outside an irregular border (pixels)."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    d = np.minimum(np.minimum(x, w - 1 - x), np.minimum(y, h - 1 - y))
    n = noise(w, h, 26, 5, .7)
    return step(d, n * rough - depth, n * rough - depth + 2.2)


def save(name, alpha, value=None):
    v = np.full_like(alpha, 1.0) if value is None else np.clip(value, 0, 1)
    a = np.clip(alpha, 0, 1)
    im = np.dstack([v, v, v, a]); cv2.imwrite(os.path.join(OUT, name + ".png"), (im * 255 + .5).astype(np.uint8))


# worn slab, 1024 x 128
w, h = 1024, 128
chips = noise(w, h, 40, 6, .72); fine = noise(w, h, 6, 3, .6)
a = edge(w, h, 6, 2.2) * (1 - .9 * step(chips, .74, .79) * step(fine, .30, .55)) * (1 - .45 * scratches(w, h, 34, 90, 1.0))
v = .80 + .20 * noise(w, h, 220, 4) - .22 * step(noise(w, h, 90, 5, .6, (3, 1)), .55, .9) - .10 * step(fine, .6, 1)
save("T_UI_Slab", a, v)

# panel, 1024 x 1024: dark metal with run-off stains, a little lighter where it was wiped
w = h = 1024
base = noise(w, h, 300, 6, .6); runs = noise(w, h, 60, 5, .6, (.35, 7)); fine = noise(w, h, 4, 2)
a = edge(w, h, 4, 1.5) * (.92 + .06 * base)
v = .30 + .34 * base + .26 * step(runs, .5, .95) + .10 * (fine - .5) + .40 * scratches(w, h, 260, 70, .5, 1.2)
save("T_UI_Panel", a, v)

# wear on letters, 1024 x 512, alpha = paint gone
w, h = 1024, 512
c = noise(w, h, 34, 6, .74); f = noise(w, h, 5, 3, .7)
save("T_UI_Wear", np.maximum(step(c, .63, .69) * step(f, .25, .5), .9 * scratches(w, h, 90, 60, 1.0, .5)))

# lens, 1920 x 1080: grime at the rim, smears, drops (bright lower rim, dark upper one)
w, h = 1920, 1080
y, x = np.mgrid[0:h, 0:w].astype(np.float32); r = np.hypot((x - w / 2) / (w / 2), (y - h / 2) / (h / 2))
grime = step(r, .55, 1.35) * (.25 + .75 * noise(w, h, 180, 6, .65)) * .55 + .10 * step(noise(w, h, 260, 5, .6, (3, 1)), .55, .95)
light = np.zeros((h, w), np.float32)
for _ in range(120):
    cx, cy = R.integers(0, w), R.integers(0, h)
    if np.hypot((cx - w / 2) / (w / 2), (cy - h / 2) / (h / 2)) < R.uniform(.55, 1.15): continue
    q = 2.0 + R.exponential(4.2); q = min(q, 17); tall = R.uniform(1.0, 1.35); m = int(q * 2.2) + 2
    y0, y1, x0, x1 = max(0, cy - m), min(h, cy + m), max(0, cx - m), min(w, cx + m)
    dy, dx = (y[y0:y1, x0:x1] - cy) / (q * tall), (x[y0:y1, x0:x1] - cx) / q; d = np.hypot(dx, dy)
    body = 1 - step(d, .88, 1.05); rim = np.exp(-((d - .84) / .13) ** 2)
    light[y0:y1, x0:x1] = np.maximum(light[y0:y1, x0:x1], body * (.10 + .75 * rim * np.clip(.35 + dy, 0, 1) + .8 * np.exp(-((dx + .3) ** 2 + (dy + .4) ** 2) / .02)))
save("T_UI_Grime", grime); save("T_UI_Drops", light * .9)

# glow; static, 512 x 512 tile
y, x = np.mgrid[0:256, 0:256].astype(np.float32); d = np.hypot(x - 127.5, y - 127.5) / 127.5; save("T_UI_Glow", np.clip(1 - d, 0, 1) ** 2.4)
n = R.random((512, 512), np.float32); n = cv2.GaussianBlur(n, (0, 0), .6, sigmaY=.01); save("T_UI_Static", step(n, .55, .95) * (.5 + .5 * noise(512, 512, 90, 3, .6, (6, .5))))
