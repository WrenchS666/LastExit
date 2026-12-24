"""
LAST EXIT - pistol, storm, generator and hit sounds, cut from recordings (only the town siren is synthesised).

    python Tools/make_recorded_sounds.py <recordings_dir> <pistol_out> <storm_out> <audio_out>

recordings_dir holds the originals side by side (sources and licences: Docs/ThirdPartyAssets.md):
  X_*.wav                     Walther PPQ 9 mm, The Free Firearm Sound Library (CC0)
  sfx100v2_thunder_01   rubberduck, OpenGameArt (CC0)
  everything else             The FilmCow Royalty Free Sound Effects Library
"""
import os
import subprocess
import sys
import wave

import numpy as np

SR = 48000
rng = np.random.default_rng(5)


def load(name):
    p = next(os.path.join(REC, f) for f in os.listdir(REC) if f.rsplit(".", 1)[0] == name)
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", p, "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.float32).astype(float)


def cut(name, a, b, fade=0.03):
    x = load(name)[int(a * SR):int(b * SR)].copy()
    n, k = int(fade * SR), 48
    x[:k] *= np.linspace(0, 1, k)
    x[-n:] *= np.linspace(1, 0, n) ** 2
    return x


def onset(x, share=0.15):
    return int(np.argmax(np.abs(x) > share * np.abs(x).max()))


def hit(name, a, b, lead, length):
    """The event found between a and b seconds, with `lead` seconds before it and `length` in all."""
    x = load(name)
    s = int(a * SR) + onset(x[int(a * SR):int(b * SR)])
    y = x[max(s - int(lead * SR), 0):s + int((length - lead) * SR)].copy()
    n = int(0.25 * len(y))
    y[:48] *= np.linspace(0, 1, 48)
    y[-n:] *= np.linspace(1, 0, n) ** 1.5
    return y


def band(x, lo, hi, order=4):
    f, fr = np.fft.rfft(x), np.fft.rfftfreq(len(x), 1 / SR)
    return np.fft.irfft(f / (1 + (lo / np.maximum(fr, 1e-3)) ** order) / (1 + (fr / hi) ** order), len(x))


def speed(x, r):
    n = int(len(x) / r)
    return np.interp(np.arange(n) * r, np.arange(len(x)), x)


def mix(*parts):
    y = np.zeros(max(int(at * SR) + len(x) for x, _, at in parts))
    for x, g, at in parts:
        i = int(at * SR)
        y[i:i + len(x)] += x / np.abs(x).max() * g
    return y


def press(x, amount=0.5, win=0.004):
    """Upward compression: a gunshot recorded in the open is all peak; the ear (and a bodycam) hears its body."""
    n = int(win * SR)
    e = np.sqrt(np.convolve(x * x, np.ones(n) / n, "same")) + 1e-3 * np.abs(x).max()
    return x * (e / e.max()) ** -amount


def limit(x, drive):
    return np.tanh(x / np.abs(x).max() * drive) / np.tanh(drive)


def save(folder, name, x, peak):
    x = x / np.abs(x).max() * peak
    with wave.open(os.path.join(folder, name + ".wav"), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes((x * 32767).astype("<i2").tobytes())


def weave(sources, seconds, grain=2.4):
    """An endless bed out of short recordings: long overlapping pieces from random places, closed to a loop."""
    n, g, hop = int(seconds * SR), int(grain * SR), int(grain * SR / 2)
    n -= n % hop
    win, y = np.sin(np.pi * (np.arange(g) + 0.5) / g), np.zeros(n)
    for i in range(n // hop):
        x = sources[i % len(sources)]
        s = rng.integers(0, len(x) - g)
        y[(np.arange(g) + i * hop) % n] += x[s:s + g] * win
    return y


def pistol(out):
    # Muzzle blast from beside the gun, the shooter's side under it, and the field answering from far away.
    near, own, far = hit("X_39", 1.2, 2.0, 0.002, 1.1), hit("X_38", 0.6, 1.4, 0.002, 1.3), hit("X_31", 0.8, 1.6, 0.0, 2.2)
    save(out, "S_Pistol_Shot", limit(mix((press(near, .45), 1.0, 0), (press(own, .45), 0.8, 0), (press(band(far, 60, 5000), .3), 0.2, 0.03)) + 0, 2.6), 0.97)
    save(out, "S_Pistol_Dry", band(hit("X_18", 0.4, 0.9, 0.004, 0.16), 200, 15000), 0.6)
    save(out, "S_Pistol_MagOut", band(hit("X_5", 1.1, 1.8, 0.03, 0.40), 120, 15000), 0.6)
    save(out, "S_Pistol_MagIn", band(hit("X_4", 0.7, 1.3, 0.06, 0.42), 120, 15000), 0.75)
    save(out, "S_Pistol_Slide", band(hit("X_17", 0.9, 1.5, 0.03, 0.40), 120, 15000), 0.8)
    rock, dust = speed(load("rock 7"), 1.25), band(load("rock 12"), 1500, 12000)
    save(out, "S_Bullet_Impact", mix((rock[onset(rock):][:int(.35 * SR)], 1, 0), (dust[onset(dust):][:int(.4 * SR)], .5, .012)), 0.6)
    case = speed(load("metal hit floor small 2"), 2.1)
    save(out, "S_Casing", band(case[max(onset(case) - 48, 0):][:int(.7 * SR)], 1800, 16000), 0.6)


def storm(out):
    # The rain itself: Tools/make_rain_sounds.py
    clap = load("sfx100v2_thunder_01")
    clap = clap[max(onset(clap, .1) - int(.05 * SR), 0):]
    clap = clap * np.minimum(np.linspace(6, 0, len(clap)), 1)
    save(out, "S_Thunder_1", mix((clap, 1, 0), (band(speed(clap, .7), 20, 500), .45, .5)), 0.95)
    save(out, "S_Thunder_2", mix((band(speed(clap, .74), 20, 2200), 1, 0), (band(speed(clap, .55), 20, 300), .5, 1.1)), 0.95)
    save(out, "S_Thunder_3", mix((band(speed(clap, .52), 20, 700), 1, 0), (band(speed(clap, .62), 20, 260), .6, 2.3)), 0.95)
    idle = band(speed(load("ambience - car sedan idling"), .72), 38, 5000)[2 * SR:-2 * SR]
    save(out, "S_Generator", weave([idle], 14, 3.5), 0.8)


def first(name, length, r=1.0, share=.15):
    x = speed(load(name), r); x = x[max(onset(x, share) - 24, 0):][:int(length * SR)].copy(); n = min(len(x) // 2, int(.12 * SR)); x[-n:] *= np.linspace(1, 0, n) ** 1.5
    return x


def thud(i, r=1.0, tau=.07):
    """Only the fall itself out of a recorded one: its heaviest moment, dying away at once."""
    x = band(speed(load("body fall with lots of bass %d" % i), r), 36, 900); at = max(onset(x, .55) - int(.004 * SR), 0); x = x[at:at + int(.5 * SR)].copy(); x[:48] *= np.linspace(0, 1, 48)
    return x * np.exp(-np.arange(len(x)) / SR / tau)


def hits(out):
    """What a bullet or a boot does to a body: the slap, the weight behind it, what breaks, what comes out."""
    for i, (p, w) in enumerate((("punch flesh 4", "stab 2"), ("punch flesh 9", "stab 5"), ("punch flesh 14", "stab 3"), ("punch flesh 18", "stab 7"))):
        save(out, "S_Hit_Flesh_%d" % (i + 1), limit(band(mix((first(p, .3), 1, 0), (thud(i + 1), .8, .002), (first(w, .3), .4, .012)), 40, 10000), 1.7), .85)
    for i, (p, c) in enumerate((("punch flesh 12", "branch moved 3"), ("punch flesh 10", "footstep on branch heavy"), ("punch flesh 1", "wood break 1"))):
        save(out, "S_Hit_Head_%d" % (i + 1), limit(band(mix((first(c, .16, .8, .4), 1, 0), (first(p, .3, 1.1), .9, .002), (thud(i + 2, 1.5, .04), .6, .001), (first("squishy and wet %d" % (i + 1), .4, 1.15), .4, .03)), 60, 13000), 2.2), .9)
    for i, (p, c) in enumerate((("punch flesh 16", "footstep on branch light"), ("punch flesh 6", "branch moved 6"), ("punch flesh 20", "footstep on branch heavy"))):
        save(out, "S_Hit_Limb_%d" % (i + 1), limit(band(mix((first(p, .3, 1.12), 1, 0), (first(c, .14, 1.05, .4), .7, .004), (thud(i + 3, 1.4, .04), .5, .001)), 60, 11000), 1.9), .8)
    for i in range(3):
        save(out, "S_Hit_Kick_%d" % (i + 1), limit(band(mix((thud(i + 3, .85, .12), 1, 0), (first("punch flesh %d" % (i + 11), .4, .85), .9, .002), (first("bushes %d" % (i + 3), .3), .2, .02)), 32, 9000), 2.0), .95)
    for i in range(3):
        save(out, "S_Blood_Splat_%d" % (i + 1), band(first("squishy and wet %d" % (3 - i), .45, 1.3, .5), 300, 12000), .5)


def gas(out):
    # The town's siren a few streets away: a rotor chopping air, winding up and down, thrown back by the houses.
    n = int(9.5 * SR); t = np.arange(n) / SR; up = np.minimum(t / 2.6, 1) ** .6 * np.clip((9.2 - t) / 3.4, 0, 1) ** .5; f = 150 + 330 * up; ph = 2 * np.pi * np.cumsum(f) / SR
    y = sum(np.sin(ph * k + k) / k ** 1.15 for k in range(1, 9)) + .55 * sum(np.sin(ph * 1.2 * k) / k ** 1.3 for k in range(1, 7)); y = np.tanh(y * .9) * up * (1 + .04 * rng.normal(size=n))
    wet = y * .5
    for d, g in ((.09, .5), (.17, .4), (.31, .34), (.52, .26), (.83, .18), (1.21, .12)): m = int(d * SR); wet[m:] += band(y, 80, 1800)[:-m] * g
    save(out, "S_Gas_Siren", band(wet, 110, 2600) * np.minimum(np.linspace(40, 0, n), 1), .8)
    air, low = band(load("shower")[SR:-SR], 900, 7000), band(load("rumbling 3"), 30, 260)
    save(out, "S_Gas_Loop", mix((weave([air], 12, 3), 1, 0), (weave([low if len(low) > 4 * SR else np.tile(low, 1 + int(4 * SR / len(low)))], 12, 3), .5, 0)), .5)
    for i, c in enumerate(("cough 1", "cough 2")): save(out, "S_Cough_%d" % (i + 1), band(first(c, 1.4, 1, .1), 120, 6000), .6)
    # Roof breaker thrown over: the lever, the contacts, the transformer comes up.
    hum = band(speed(load("ventilation hum"), .8)[SR:], 60, 2400); hum = hum[:int(2.2 * SR)] * np.interp(np.arange(int(2.2 * SR)) / SR, [0, .25, 1.2, 2.2], [0, 1, .6, 0])
    save(out, "S_Relay_On", mix((first("metal clang 2", .8, .8), 1, 0), (first("gun hit 5", .3, .7), .7, .07), (hum, .6, .1)), .8)


if __name__ == "__main__":
    REC = sys.argv[1]
    for d in sys.argv[2:5]:
        os.makedirs(d, exist_ok=True)
    pistol(sys.argv[2]); storm(sys.argv[3]); hits(sys.argv[4]); gas(sys.argv[4])
    print(sorted(os.listdir(sys.argv[2])), sorted(os.listdir(sys.argv[3])), sorted(os.listdir(sys.argv[4])))
