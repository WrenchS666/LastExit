"""LAST EXIT - synthesises the storm and generator sounds (no recordings, no licences): python3 make_storm_sounds.py <out_dir>"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from make_pistol_sounds import SR, band, noise, put, ring, save, t  # noqa: E402

rng = np.random.default_rng(21)
out = sys.argv[1]
os.makedirs(out, exist_ok=True)


def loop(x, sec):
    """Cross-fades the tail into the head: the file repeats without a seam."""
    n, f = int(SR * sec), len(x) - int(SR * sec)
    w = np.sqrt(np.linspace(0, 1, f))
    y = x[:n].copy()
    y[:f] = x[:f] * w + x[n:n + f] * w[::-1]
    return y


def save_loop(name, x, peak):
    p = os.path.join(out, name + ".wav")
    import wave
    x = x / np.abs(x).max() * peak
    with wave.open(p, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())


L = 14.0
N = len(t(L + 2))
swell = 1 + 0.25 * np.interp(np.arange(N), np.linspace(0, N, 9), rng.uniform(-1, 1, 9))
hiss = band(noise(N), 900, 9000) * 0.55 + band(noise(N), 250, 1400) * 0.7 + band(noise(N), 60, 220) * 0.35
drops = np.zeros(N)
for _ in range(2600):  # single drops near the ear: on stone, sheet metal, water
    s = 0.012 + rng.random() * 0.03
    f = rng.uniform(900, 5200)
    tt = t(s)
    put(drops, np.sin(2 * np.pi * f * tt * (1 + 2 * tt)) * np.exp(-tt / (s * 0.22)) * rng.random() ** 3, rng.uniform(0, L + 1.9))
save_loop("S_Rain_Outside", loop((hiss * swell / np.abs(hiss).std() * 0.12 + drops * 0.5), L), 0.8)
roof = band(noise(N), 90, 700) * swell
pat = np.zeros(N)
for _ in range(900):
    tt = t(0.05)
    put(pat, np.sin(2 * np.pi * rng.uniform(180, 620) * tt) * np.exp(-tt / 0.012) * rng.random() ** 2, rng.uniform(0, L + 1.9))
for _ in range(9):  # a leak
    tt = t(0.12)
    put(pat, np.sin(2 * np.pi * rng.uniform(1100, 1700) * tt * (1 + 3 * tt)) * np.exp(-tt / 0.03) * 1.6, rng.uniform(0, L + 1.8))
save_loop("S_Rain_Inside", loop(roof / roof.std() * 0.16 + pat * 0.35, L), 0.7)

for i in range(3):
    sec = 7.0 + i
    n = len(t(sec))
    tt = t(sec)
    x = np.zeros(n)
    if i == 0:  # close: a tearing crack first
        for k in range(26):
            put(x, band(noise(int(SR * 0.09)), 400, 7000) * np.exp(-t(0.09) / 0.018), 0.02 + 0.5 * rng.random() ** 2, rng.uniform(0.2, 0.9))
        x /= np.abs(x).max()
    low = band(noise(n), 22, 140 - 25 * i)
    mid = band(noise(n), 90, 420)
    env = np.zeros(n)
    for k in range(9 + i * 2):
        at = 0.05 + (sec * 0.55) * rng.random() ** 1.4
        d = tt - at
        env += np.where(d > 0, np.minimum(d / 0.06, 1) * np.exp(-np.maximum(d, 0) / rng.uniform(0.35, 1.1)), 0) * rng.uniform(0.4, 1)
    env *= np.exp(-tt / (sec * 0.42))
    x = x * 0.8 + low / low.std() * env * 0.32 + mid / mid.std() * env ** 1.5 * 0.07
    save(os.path.join(out, "S_Thunder_%d.wav" % (i + 1)), np.tanh(x * 1.2), 0.95)

L2 = 4.0
n = len(t(L2 + 0.5))
x = np.zeros(n)
period = 1 / 25.0  # 1500 rpm, one firing every other turn and cylinder
for k in range(int((L2 + 0.45) / period)):
    tt = t(0.06)
    hit = np.sin(2 * np.pi * (72 + (k % 4) * 4) * tt) * np.exp(-tt / 0.016) + band(noise(len(tt)), 200, 2500) * np.exp(-tt / 0.007) * 0.5
    put(x, hit * (1 + 0.12 * rng.standard_normal()) * (1.25 if k % 4 == 0 else 1), k * period)
tt = t(L2 + 0.5)
hum = np.sin(2 * np.pi * 100 * tt) * 0.12 + np.sin(2 * np.pi * 300 * tt) * 0.05 + band(noise(n), 500, 3000) * 0.05
save_loop("S_Generator", loop(x + hum, L2), 0.8)
print(sorted(os.listdir(out)))
