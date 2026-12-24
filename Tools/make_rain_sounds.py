"""
LAST EXIT - the rain, from one long stereo field recording (nothing synthesised, nothing stitched from short loops).

    python Tools/make_rain_sounds.py <rain recording> <dripping water recording> <out_dir>

"rain ambience" by alex36917 (freesound.org/s/524605, CC BY 4.0: credit needed, see Docs/ThirdPartyAssets.md), drips: FilmCow.
"""
import os
import subprocess
import sys
import wave

import numpy as np

SR = 48000


def load(path, ch):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", str(ch), "-ar", str(SR), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(float).reshape(-1, ch)


def eq(x, points):
    """Smooth equaliser through (Hz, dB) points."""
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = np.interp(np.log10(np.maximum(f, 1)), np.log10([p[0] for p in points]), [p[1] for p in points])
    return np.fft.irfft(np.fft.rfft(x, axis=0) * 10 ** (g / 20)[:, None], len(x), axis=0)


def steady(x, share=0.7):
    """Takes most of the slow swell out, so that the loop has no recognisable shape."""
    n = SR * 2
    e = np.sqrt(np.convolve((x ** 2).mean(1), np.ones(n) / n, "same") + 1e-12)
    e[:n] = e[n]; e[-n:] = e[-n]
    return x * ((e / e.mean()) ** -share)[:, None]


def loop(x, fade):
    n = int(fade * SR)
    t = np.linspace(0, np.pi / 2, n)[:, None]
    y = x[:-n].copy()
    y[:n] = x[:n] * np.sin(t) + x[-n:] * np.cos(t)
    return y


def room(x, seconds=0.35):
    """A small dull room around it."""
    n = int(seconds * SR)
    rng = np.random.default_rng(3)
    ir = rng.standard_normal((n, 2)) * np.exp(-np.arange(n) / n * 6.9)[:, None]
    ir /= np.sqrt((ir ** 2).sum(0))
    m = len(x) + n
    return np.fft.irfft(np.fft.rfft(x, m, axis=0) * np.fft.rfft(ir, m, axis=0), m, axis=0)[:len(x)]


def loudness(x):
    """A-weighted level in dB: how loud the ear takes it."""
    f2 = np.fft.rfftfreq(len(x), 1 / SR) ** 2
    a = 12194 ** 2 * f2 ** 2 / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194 ** 2)) * 1.2589
    return 20 * np.log10(np.fft.irfft(np.fft.rfft(x, axis=0) * a[:, None], len(x), axis=0).std())


def save(path, x, level):
    x = x * 10 ** ((level - loudness(x)) / 20)
    x = np.where(np.abs(x) > .5, np.sign(x) * (.5 + .45 * np.tanh((np.abs(x) - .5) / .45)), x)
    with wave.open(path, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())
    print(os.path.basename(path), "%.1f s, %.1f dBA, peak %.2f" % (len(x) / SR, loudness(x), np.abs(x).max()))


if __name__ == "__main__":
    rain, drip, out = load(sys.argv[1], 2)[52 * SR:106 * SR], load(sys.argv[2], 1)[:, 0], sys.argv[3]
    os.makedirs(out, exist_ok=True)
    rain = steady(rain)
    # Outside: more body, less of the recorder's sharp top.
    save(os.path.join(out, "S_Rain_Outside.wav"), loop(eq(rain, [(30, -18), (70, 0), (180, 4), (600, 3), (1500, 0), (4000, -5), (8000, -10), (16000, -16)]), 4), -30)
    # Inside: the same rain through roof and walls, and water coming through somewhere in the room.
    roof = eq(rain, [(30, -18), (80, 3), (250, 6), (600, 2), (1200, -7), (2500, -18), (6000, -32), (16000, -50)])
    roof = .6 * roof + .6 * room(roof)
    n = len(rain)
    d = np.stack([drip[4 * SR:][:n], drip[50 * SR:][:n]], 1)
    d = eq(d, [(150, -30), (400, 0), (3000, 0), (9000, -6), (16000, -20)])
    d *= np.minimum(1, (np.abs(d) / (np.abs(d).std() * 2.5)) ** 1.2)  # only the drops, not the hiss between them
    save(os.path.join(out, "S_Rain_Inside.wav"), loop(roof / roof.std() + .3 * d / d.std(), 4), -31)
