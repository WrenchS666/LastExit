"""
LAST EXIT - synthesises the pistol sounds (no recordings, no licences): python Tools/make_pistol_sounds.py <out_dir>
Writes 16-bit mono 48 kHz WAVs: S_Pistol_Shot, S_Pistol_Dry, S_Pistol_MagOut, S_Pistol_MagIn, S_Pistol_Slide,
S_Bullet_Impact, S_Bullet_Body, S_Casing.
"""
import os
import sys
import wave

import numpy as np

SR = 48000
rng = np.random.default_rng(9)


def t(sec):
    return np.arange(int(SR * sec)) / SR


def noise(n):
    return rng.standard_normal(n)


def band(x, lo, hi):
    f = np.fft.rfft(x)
    fr = np.fft.rfftfreq(len(x), 1 / SR)
    g = 1 / (1 + (lo / np.maximum(fr, 1e-3)) ** 4) * 1 / (1 + (fr / hi) ** 4)
    return np.fft.irfft(f * g, len(x))


def ring(sec, partials, decay):
    tt = t(sec)
    return sum(a * np.sin(2 * np.pi * f * tt + rng.uniform(0, 6)) * np.exp(-tt / (decay * d)) for f, a, d in partials)


def put(dst, src, at, gain=1.0):
    i = int(at * SR)
    n = min(len(src), len(dst) - i)
    dst[i:i + n] += src[:n] * gain


def click(sec, lo, hi, decay, partials=(), pd=0.02):
    tt = t(sec)
    x = band(noise(len(tt)), lo, hi) * np.exp(-tt / decay)
    x /= np.abs(x).max() + 1e-9
    if partials:
        r = ring(sec, partials, pd)
        x = x + 0.5 * r / (np.abs(r).max() + 1e-9)
    return x


def save(path, x, peak=0.89):
    x = x / (np.abs(x).max() + 1e-9) * peak
    n = min(240, len(x) // 4)
    x[-n:] *= np.linspace(1, 0, n)
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())


def shot():
    tt = t(1.7)
    n = len(tt)
    # Muzzle blast: one sharp pressure wave (Friedlander), then crackle, body and the street's answer.
    p = tt / 0.0011
    blast = (1 - p) * np.exp(-p) * (tt < 0.02)
    crack = band(noise(n), 1800, 15000) * np.exp(-tt / 0.012)
    body = band(noise(n), 180, 2400) * np.exp(-tt / 0.055)
    thump = np.sin(2 * np.pi * (52 * tt + 60 * 0.03 * (1 - np.exp(-tt / 0.03)))) * np.exp(-tt / 0.085)
    tail = band(noise(n), 120, 1700) * (np.exp(-tt / 0.32) * (1 - np.exp(-tt / 0.02)))
    x = 1.0 * blast + 0.55 * crack / np.abs(crack).max() + 0.75 * body / np.abs(body).max() + 0.8 * thump + 0.16 * tail / np.abs(tail).max()
    dry = x.copy()
    for d, g, hi in ((0.043, 0.20, 5000), (0.081, 0.15, 3600), (0.137, 0.12, 2600), (0.214, 0.09, 1900), (0.33, 0.055, 1400)):
        put(x, band(dry[:int(0.25 * SR)], 90, hi), d, g)
    put(x, click(0.06, 1500, 9000, 0.007, [(2900, 1, 1), (4700, .6, 1)]), 0.052, 0.05)  # slide returning
    return np.tanh(x * 2.4)


def main(out):
    os.makedirs(out, exist_ok=True)
    S = lambda n, x, p=0.89: save(os.path.join(out, n + ".wav"), x, p)
    S("S_Pistol_Shot", shot(), 0.97)
    x = np.zeros(int(0.12 * SR)); put(x, click(0.05, 1800, 9000, 0.004, [(3300, 1, 1), (5200, .5, 1)], 0.012), 0.002); S("S_Pistol_Dry", x, 0.6)
    x = np.zeros(int(0.3 * SR)); put(x, click(0.05, 1500, 8000, 0.005, [(2500, 1, 1)], 0.01), 0.0, 0.7)
    sl = t(0.16); put(x, band(noise(len(sl)), 900, 6000) * np.sin(np.pi * sl / 0.16) ** 2 * 0.12, 0.03); S("S_Pistol_MagOut", x, 0.6)
    x = np.zeros(int(0.3 * SR)); sl = t(0.08); put(x, band(noise(len(sl)), 900, 6000) * (sl / 0.08) * 0.14, 0.0)
    put(x, click(0.12, 500, 7000, 0.009, [(1500, 1, 1), (2700, .7, .8), (410, .8, 1.3)], 0.022), 0.082, 1.0); S("S_Pistol_MagIn", x, 0.75)
    x = np.zeros(int(0.28 * SR)); sl = t(0.045); put(x, band(noise(len(sl)), 1200, 8000) * 0.12, 0.0)
    put(x, click(0.14, 700, 9000, 0.008, [(2100, 1, 1), (3900, .7, .8), (640, .6, 1.4)], 0.03), 0.045, 1.0); S("S_Pistol_Slide", x, 0.8)
    tt = t(0.45); x = band(noise(len(tt)), 700, 9000) * np.exp(-tt / 0.012); x /= np.abs(x).max()
    d = band(noise(len(tt)), 300, 3500) * np.exp(-tt / 0.09); x += 0.22 * d / np.abs(d).max()
    for _ in range(9):
        put(x, click(0.03, 2500, 9000, 0.003), rng.uniform(0.06, 0.36), rng.uniform(0.03, 0.12))
    S("S_Bullet_Impact", x, 0.85)
    tt = t(0.3); x = np.sin(2 * np.pi * 88 * tt * np.exp(-tt * 1.5)) * np.exp(-tt / 0.045) + 0.5 * band(noise(len(tt)), 150, 1500) * np.exp(-tt / 0.03) * 3
    S("S_Bullet_Body", x, 0.8)
    x = np.zeros(int(0.7 * SR)); P = [(4700, 1, 1), (7350, .7, .8), (10900, .4, .6), (3100, .3, 1.2)]
    for at, g in ((0.0, 1), (0.13, .6), (0.22, .42), (0.285, .3), (0.33, .2), (0.36, .14)):
        put(x, click(0.16, 3000, 14000, 0.002, P, 0.035), at, g)
    S("S_Casing", x, 0.6)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "SourceArt", "Generated", "Pistol"))
