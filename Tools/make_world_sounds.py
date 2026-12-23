"""
LAST EXIT - zombie voices, footsteps and forest ambience, edited from recordings.

    python Tools/make_world_sounds.py <creature_dir> <kenney_dir> <filmcow_dir> <out_dir>

Sources (see Docs/ThirdPartyAssets.md): "80 CC0 creature SFX" 1 + 2 (rubberduck, CC0), Kenney impact sounds (CC0),
The FilmCow Royalty Free Sound Effects Library (royalty free, commercial use allowed, no credit needed).
Every voice is a human or animal recording slowed down, roughened and layered with breath and wet mouth noise.
48 kHz mono 16-bit; forest beds are stereo loops.
"""
import glob
import os
import subprocess
import sys
import wave

import numpy as np

CRE, KEN, FC, OUT = sys.argv[1:5]
SR = 48000
rng = np.random.default_rng(23)
os.makedirs(OUT, exist_ok=True)


def load(path):
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    x = np.frombuffer(raw, np.float32).astype(float)
    return x / (np.abs(x).max() + 1e-9)


def cre(name):
    return trim(load(next(p for d in (CRE, FC) for p in glob.glob(os.path.join(d, "*")) if os.path.basename(p).rsplit(".", 1)[0] == name)))


def trim(x, floor=0.02):
    on = np.nonzero(np.abs(x) > floor * np.abs(x).max())[0]
    return x[max(on[0] - 96, 0):on[-1] + 480]


def speed(x, r):
    """Tape speed: r < 1 is slower and deeper."""
    n = int(len(x) / r)
    return np.interp(np.arange(n) * r, np.arange(len(x)), x)


def stretch(x, k, grain=2400):
    """Longer by k at the same pitch (overlapping grains aligned by correlation)."""
    hop = grain // 2
    out = np.zeros(int(len(x) * k) + 2 * grain)
    win = np.hanning(grain)
    pos, prev = 0, None
    x = np.concatenate([x, np.zeros(2 * grain)])
    while pos / k + grain < len(x) - grain and pos + grain < len(out):
        at = int(pos / k)
        if prev is not None:
            want = x[prev + hop:prev + hop + 600]
            best = max(range(max(at - 480, 0), at + 480, 12), key=lambda a: float(np.dot(want, x[a:a + 600])))
            at = best
        out[pos:pos + grain] += x[at:at + grain] * win
        prev = at
        pos += hop
    return trim(out)


def band(x, lo, hi, order=4):
    f = np.fft.rfft(x)
    fr = np.fft.rfftfreq(len(x), 1 / SR)
    g = 1 / (1 + (lo / np.maximum(fr, 1e-3)) ** order) / (1 + (fr / hi) ** order)
    return np.fft.irfft(f * g, len(x))


def smooth(n, hz):
    k = max(int(n / SR * hz) + 3, 4)
    return np.interp(np.linspace(0, k - 1, n), np.arange(k), rng.uniform(-1, 1, k))


def rough(x, depth, hz=46):
    """Vocal fry: the folds let go irregularly."""
    phase = np.cumsum(hz * (1 + 0.35 * smooth(len(x), 9))) / SR
    pulse = np.clip(np.sin(2 * np.pi * phase) * 0.5 + 0.5, 0, 1) ** 1.7
    return x * (1 - depth + depth * pulse * 1.6)


def env(x, a, r):
    n = len(x)
    e = np.minimum(np.arange(n) / max(a * SR, 1), 1) * np.minimum((n - np.arange(n)) / max(r * SR, 1), 1)
    return x * np.clip(e, 0, 1) ** 0.8


def follow(x, hz=14):
    n = min(int(SR / hz), len(x))
    return np.sqrt(np.convolve(x * x, np.ones(n) / n, "same"))


def mix(*parts):
    n = max(int(at * SR) + len(x) for x, _, at in parts)
    y = np.zeros(n)
    for x, g, at in parts:
        i = int(at * SR)
        y[i:i + len(x)] += x / (np.abs(x).max() + 1e-9) * g
    return y


def body(x):
    """A chest and a slack mouth instead of a studio microphone."""
    y = band(x, 65, 5200) + 0.55 * band(x, 90, 260) + 0.4 * band(x, 480, 900)
    tail = np.zeros(int(0.16 * SR))
    for d, g in ((0.011, 0.2), (0.019, 0.15), (0.031, 0.1), (0.047, 0.07), (0.083, 0.04)):
        tail[int(d * SR)] = g
    n = len(y) + len(tail)
    return y.tolist() and np.fft.irfft(np.fft.rfft(y, n) * (1 + np.fft.rfft(tail, n)), n)


def breath(n, lo=350, hi=2600):
    return band(rng.standard_normal(n), lo, hi)


def save(name, x, rms_db=-19.0, peak=0.9):
    x = np.asarray(x, float)
    mono = x if x.ndim == 1 else x.mean(1)
    loud = follow(mono, 8)
    level = np.sqrt(np.mean(mono[loud > 0.3 * loud.max()] ** 2))
    x = x * 10 ** (rms_db / 20) / (level + 1e-9)
    x = np.tanh(x / peak) * peak
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1 if x.ndim == 1 else x.shape[1]); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((np.clip(x, -1, 1) * 32767).astype("<i2").tobytes())


def voice(core, r, k, fry, wet=None, air=0.16, attack=0.05, release=0.25):
    x = speed(cre(core), r)
    if k != 1:
        x = stretch(x, k)
    x = rough(x, fry)
    a = breath(len(x)) * follow(x)
    parts = [(x, 1.0, 0), (a, air, 0)]
    if wet:
        w = speed(cre(wet), 0.8)
        parts.append((w, 0.16, max(len(x) / SR - len(w) / SR, 0) * 0.6))
    return body(env(mix(*parts), attack, release))


# --- voices -------------------------------------------------------------------------------------------------------
# core, tape speed, length, vocal fry, wet mouth. Names with a space are people (FilmCow), the others are people and animals (rubberduck).
# The effects stay small on purpose: a slowed voice sounds dead, a chopped one sounds like a machine.
IDLE = [("human_03", .74, 1.2, .18, "slime_03"), ("human_06", .72, 1.25, .2, None), ("grunt_03", .85, 1.5, .15, "slime_07"), ("troll_02", .82, 1.2, .15, None),
        ("human_07", .7, 1.15, .2, "slime_01"), ("snore_02", .85, 1.3, .08, None), ("human_05", .72, 1.3, .18, "slime_04"), ("oof 10", .52, 1.3, .2, "slime_05")]
CHASE = [("human_02", .78, 1.1, .15, None), ("troll_03", .85, 1.3, .15, None), ("scream 9", .62, 1.0, .18, "slime_02"), ("human_08", .78, 1.1, .18, None),
         ("scream 17", .6, 1.0, .2, None), ("human_01", .76, 1.1, .18, "slime_05"), ("scream 22", .64, 1.0, .15, None)]
ATTACK = [("human_04", .85, 1.0, .15, None), ("grunt_04", .78, 1.1, .12, None), ("scream 12", .66, 1.0, .15, None), ("oof 4", .62, 1.1, .12, "slime_02"), ("scream 11", .68, 1.0, .18, None)]
HURT = [("oof 13", .7, 1.0, .1, None), ("cough_01", .8, 1.0, .1, "slime_06"), ("oof 20", .68, 1.0, .1, None), ("cough 1", .72, 1.0, .1, None), ("body hit with grunt 1", .72, 1.0, .05, "slime_03")]
DEATH = [("scream 14", .56, 1.15, .22, "slime_08"), ("human_06", .62, 1.3, .25, "slime_02"), ("troll_02", .68, 1.2, .2, "slime_04"), ("scream 16", .54, 1.1, .25, None)]
SCREAM = [("scream_02", .8, 1.2, .12, None), ("scream 2", .74, 1.05, .15, None), ("scream 1", .7, 1.2, .15, None)]
for label, table, level, rel in (("Idle", IDLE, -23, .5), ("Chase", CHASE, -19, .25), ("Attack", ATTACK, -17, .15), ("Hurt", HURT, -18, .12), ("Death", DEATH, -19, .6), ("Scream", SCREAM, -15, .4)):
    for i, (core, r, k, fry, wet) in enumerate(table):
        save("S_Z_%s_%d" % (label, i + 1), voice(core, r, k, fry, wet, air=.12 if label in ("Idle", "Death") else .05, attack=.12 if label == "Idle" else .02, release=rel), level)
# Feeding: chewing and tearing.
for i in range(3):
    parts = []
    t = 0.0
    for name in rng.permutation(["eat_01", "eat_02", "eat_04", "slime_01", "slime_02", "slime_04", "slime_08"]):
        parts.append((speed(cre(str(name)), rng.uniform(.62, .85)), rng.uniform(.4, 1), t))
        t += rng.uniform(.25, .55)
    save("S_Z_Feed_%d" % (i + 1), band(mix(*parts), 90, 4200), -24)


# --- footsteps ----------------------------------------------------------------------------------------------------
def pick(folder, pattern, n, longest=0.75):
    got = []
    for p in sorted(glob.glob(os.path.join(folder, pattern))):
        x = trim(load(p), .03)
        if .02 < len(x) / SR < longest:
            got.append(x)
    order = np.linspace(0, len(got) - 1, min(n, len(got))).astype(int)
    return [got[i] for i in order]


STEPS = {"Leaves": (FC, "footstep leaves*", 8), "Grass": (FC, "footstep grass [0-9]*", 8), "Dirt": (FC, "footstep dirt*", 8),
         "Concrete": (KEN, "footstep_concrete*", 5), "Wood": (KEN, "footstep_wood*", 5)}
for name, (folder, pattern, n) in STEPS.items():
    got = pick(folder, pattern, n)
    print("steps", name, len(got))
    for i, x in enumerate(got):
        low = env(np.sin(2 * np.pi * 62 * np.arange(int(.09 * SR)) / SR), .002, .08)
        save("S_Step_%s_%d" % (name, i + 1), env(mix((band(x, 60, 9000), 1, 0), (low, .22, int(np.argmax(np.abs(x))) / SR * .7)), .002, .05), -21)
for i, x in enumerate(pick(KEN, "impactMetal_medium*", 5)):
    save("S_Step_Metal_%d" % (i + 1), env(band(speed(x, .8), 90, 5000), .001, .1), -23)
for i, x in enumerate(pick(FC, "body fall*", 4, 1.6)):
    save("S_Body_Fall_%d" % (i + 1), band(x, 40, 5000), -18)


# --- forest beds --------------------------------------------------------------------------------------------------
def loop(x, fade):
    n = int(fade * SR)
    k = np.linspace(0, 1, n)[:, None]
    y = x[n:].copy()
    y[-n:] = y[-n:] * np.sqrt(1 - k) + x[:n] * np.sqrt(k)
    return y


def outdoors(name, lo, hi):
    x = band(load(os.path.join(FC, name)), lo, hi)
    return x / (x.std() + 1e-9)


# Wind in the trees: a recorded wood as the ground, recorded leaves and bushes woven over it, thicker in the gusts.
N = 40 * SR
gust = np.clip(np.interp(np.linspace(0, 1, N), np.linspace(0, 1, 17), rng.uniform(.1, 1, 17)), 0, 1)
gust = np.convolve(gust, np.hanning(SR) / np.hanning(SR).sum(), "same")
wood = outdoors("ambience - woods near suburbs.wav", 260, 6000)
rustle = [trim(load(p), .02) for k in ("leaves rustle*", "bushes*", "branch moved*") for p in sorted(glob.glob(os.path.join(FC, k)))]
wind = np.zeros((N, 2))
for ch in range(2):
    wind[:, ch] = wood[(7 + 25 * ch) * SR:][:N] * .5
for _ in range(620):  # each piece slow and soft: together they are a crown, not a bush
    x = speed(rustle[rng.integers(len(rustle))], rng.uniform(.38, .62))
    x = band(env(x, .35, .6), 160, 3800)[:6 * SR]
    at, pan = int(rng.uniform(0, N / SR) * SR), rng.uniform(.1, .9)
    x = x / (x.std() + 1e-9) * .2 * gust[at] ** 1.5
    i = (at + np.arange(len(x))) % N
    wind[i, 0] += x * np.sqrt(1 - pan); wind[i, 1] += x * np.sqrt(pan)
save("S_Forest_Wind", loop(wind, 3), -26)
# Trees working in the wind: recorded wood under strain, slowed until it is a trunk.
for i, (name, r) in enumerate((("wood_squeak_01", .24), ("wood bark friction 6", .4), ("wood_squeak_02", .2), ("wood bark friction 17", .36))):
    save("S_Forest_Creak_%d" % (i + 1), body(band(env(speed(cre(name), r), .1, .4), 90, 1900)), -27)
for i, p in enumerate(sorted(glob.glob(os.path.join(FC, "branch moved*")))[:4]):
    save("S_Forest_Branch_%d" % (i + 1), band(speed(trim(load(p)), .8), 150, 4500), -26)
print(len(os.listdir(OUT)), "files")
