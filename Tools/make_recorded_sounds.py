"""
LAST EXIT - pistol, storm and generator sounds, cut from recordings (nothing here is synthesised).

    python Tools/make_recorded_sounds.py <recordings_dir> <pistol_out> <storm_out>

recordings_dir holds the originals side by side (sources and licences: Docs/ThirdPartyAssets.md):
  X_*.wav                     Walther PPQ 9 mm, The Free Firearm Sound Library (CC0)
  loop_rain, sfx100v2_thunder_01   rubberduck, OpenGameArt (CC0)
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
    meat, wet = load("punch flesh 4"), load("stab 2")
    save(out, "S_Bullet_Body", band(mix((meat[onset(meat):], 1, 0), (wet[onset(wet):][:int(.4 * SR)], .5, .01)), 60, 9000), 0.8)
    case = speed(load("metal hit floor small 2"), 2.1)
    save(out, "S_Casing", band(case[max(onset(case) - 48, 0):][:int(.7 * SR)], 1800, 16000), 0.6)


def storm(out):
    rain = load("loop_rain")
    pour = band(load("shower"), 500, 9000)
    rain /= rain.std(); pour /= pour.std()
    save(out, "S_Rain_Outside", weave([rain, speed(rain, 0.94), rain, speed(rain, 1.05)], 24) + 0.22 * weave([pour, speed(pour, .8)], 24), 0.8)
    # Indoors the roof takes the top; what is left are drops coming through somewhere.
    drip = band(load("ambience - dripping water 1"), 350, 7000)[:24 * SR]
    roof = weave([band(rain, 90, 900), band(speed(rain, .8), 90, 900)], 24)
    drip = weave([drip], 24, 4.8)
    save(out, "S_Rain_Inside", roof / roof.std() + 0.5 * drip / drip.std(), 0.7)
    clap = load("sfx100v2_thunder_01")
    clap = clap[max(onset(clap, .1) - int(.05 * SR), 0):]
    clap = clap * np.minimum(np.linspace(6, 0, len(clap)), 1)
    save(out, "S_Thunder_1", mix((clap, 1, 0), (band(speed(clap, .7), 20, 500), .45, .5)), 0.95)
    save(out, "S_Thunder_2", mix((band(speed(clap, .74), 20, 2200), 1, 0), (band(speed(clap, .55), 20, 300), .5, 1.1)), 0.95)
    save(out, "S_Thunder_3", mix((band(speed(clap, .52), 20, 700), 1, 0), (band(speed(clap, .62), 20, 260), .6, 2.3)), 0.95)
    idle = band(speed(load("ambience - car sedan idling"), .72), 38, 5000)[2 * SR:-2 * SR]
    save(out, "S_Generator", weave([idle], 14, 3.5), 0.8)


if __name__ == "__main__":
    REC = sys.argv[1]
    for d in sys.argv[2:4]:
        os.makedirs(d, exist_ok=True)
    pistol(sys.argv[2]); storm(sys.argv[3])
    print(sorted(os.listdir(sys.argv[2])), sorted(os.listdir(sys.argv[3])))
