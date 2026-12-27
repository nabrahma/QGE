"""Every sound of Weather Permitting, made from numbers: noise, sines, and strings that are plucked. Needs numpy, and ffmpeg for the long ones."""
import subprocess
import wave
from pathlib import Path

import numpy as np

RATE = 48000
OUT = Path(__file__).resolve().parent.parent / "assets/sounds"
rng = np.random.default_rng(12)


def t(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def noise(seconds):
    return rng.uniform(-1, 1, int(seconds * RATE))


def band(x, low, high, steep=2.0):
    """Keeps what lies between two pitches, with soft edges. low and high in Hz."""
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    g = np.ones_like(f)
    if low:
        g *= 1 / (1 + (low / np.maximum(f, 1e-3)) ** (2 * steep))
    if high:
        g *= 1 / (1 + (f / high) ** (2 * steep))
    return np.fft.irfft(np.fft.rfft(x) * g, len(x))


def sweep(x, lows, highs, pieces=48):
    """The same, but the two pitches wander: crossfades through many bands."""
    n = len(x)
    out, at = np.zeros(n), np.linspace(0, n, pieces)
    for k in range(pieces):
        p = k / (pieces - 1)
        w = np.clip(1 - np.abs(np.arange(n) - at[k]) / (n / (pieces - 1)), 0, 1)
        out += band(x, np.interp(p, np.linspace(0, 1, len(lows)), lows), np.interp(p, np.linspace(0, 1, len(highs)), highs)) * w
    return out


def env(seconds, *points):
    """points: (second, height)"""
    return np.interp(t(seconds), [p[0] for p in points], [p[1] for p in points])


def dies(seconds, half):
    return 0.5 ** (t(seconds) / half)


def tone(seconds, start, end=None, curve=1.0):
    end = start if end is None else end
    f = start + (end - start) * np.linspace(0, 1, int(seconds * RATE)) ** curve
    return np.sin(2 * np.pi * np.cumsum(f) / RATE)


def metal(seconds, base, half, parts=((1, 1), (2.76, 0.6), (5.4, 0.35), (8.9, 0.2), (13.3, 0.1))):
    return sum(a * np.sin(2 * np.pi * base * r * t(seconds) + r) * 0.5 ** (t(seconds) / (half / r ** 0.6)) for r, a in parts)


def place(out, x, second, volume=1.0):
    i = int(second * RATE)
    m = min(len(x), len(out) - i)
    if m > 0:
        out[i:i + m] += x[:m] * volume
    return out


def room(x, much=0.2, long=0.5, seed=1):
    """A small room of its own, so that nothing sounds as if it hung in space."""
    r = np.random.default_rng(seed)
    n = int(long * RATE)
    tail = band(r.normal(size=n), 200, 5200, 1) * 0.5 ** (np.arange(n) / RATE / (long / 6))
    tail /= np.sqrt((tail ** 2).sum())
    size = len(x) + n
    return np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(tail, size), size) * much + np.pad(x, (0, n))


def save(name, x, peak=0.89, ends=0.004):
    x = np.atleast_2d(np.asarray(x, float))
    x = x - x.mean(1, keepdims=True)
    k = int(ends * RATE)
    if k:
        x[:, :k] *= np.linspace(0, 1, k)
        x[:, -k * 4:] *= np.linspace(1, 0, k * 4)
    x = x / np.abs(x).max() * peak
    data = (x.T * 32767).round().astype("<i2")
    OUT.mkdir(parents=True, exist_ok=True)
    with wave.open(str(OUT / f"{name}.wav"), "wb") as f:
        f.setnchannels(x.shape[0]), f.setsampwidth(2), f.setframerate(RATE)
        f.writeframes(data.tobytes())
    if len(data) > 3 * RATE:                                # a long one is packed
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", OUT / f"{name}.wav", "-c:a", "libvorbis", "-q:a", "6", "-bitexact", OUT / f"{name}.ogg"], check=True)
        (OUT / f"{name}.wav").unlink()


def drive(x, much):
    return np.tanh(x * much) / np.tanh(much)


# ---- outside ----
def outside():
    n = 9.0
    gust = 0.55 + 0.45 * np.sin(2 * np.pi * t(n) / 3.1 + 1) * np.sin(2 * np.pi * t(n) / 7.3)
    two = [band(noise(n), 180, 620, 1.4) * gust + 0.35 * band(noise(n), 1400, 3200, 1.2) * np.roll(gust, 9000) for _ in range(2)]
    save("wind", np.array(two) * env(n, (0, 0), (0.5, 1), (4.2, 1), (6, 0.45), (9, 0)), 0.32)

    # a word through a bad loudspeaker: "next!", as a voice that is nobody's
    s = 0.46
    f0 = np.interp(t(s), [0, 0.1, 0.3, s], [175, 215, 170, 150])
    buzz = np.sign(np.sin(2 * np.pi * np.cumsum(f0) / RATE)) * 0.5 + (np.cumsum(f0) / RATE % 1 - 0.5)
    vowel = band(buzz, 480, 760, 4) + 0.7 * band(buzz, 1500, 2200, 4)
    word = vowel * env(s, (0, 0), (0.02, 0.5), (0.07, 1), (0.2, 0.9), (0.24, 0), (s, 0)) + band(buzz, 200, 420, 3) * env(s, (0, 0), (0.01, 0.8), (0.07, 0.2), (0.1, 0), (s, 0))
    word += band(noise(s), 2600, 6500) * env(s, (0, 0), (0.25, 0), (0.27, 0.9), (0.34, 0.8), (0.36, 0), (0.375, 0), (0.38, 1.3), (0.42, 0), (s, 0))
    word = drive(band(word, 500, 3400, 3), 5)
    horn = np.zeros(int(0.85 * RATE))
    place(horn, metal(0.2, 780, 0.05) * 0.25, 0)
    place(horn, word, 0.06, 0.9)
    place(horn, drive(band(noise(0.05), 600, 3000), 3) * dies(0.05, 0.01), 0.55, 0.3)
    save("horn", room(horn, 0.55, 0.7, 3), 0.6)

    hop = tone(0.2, 210, 430, 0.6) * env(0.2, (0, 0), (0.015, 1), (0.2, 0)) + 0.35 * tone(0.2, 420, 860, 0.6) * env(0.2, (0, 0), (0.01, 1), (0.12, 0))
    hop += band(noise(0.2), 500, 2200) * dies(0.2, 0.03) * 0.5
    save("hop", room(hop, 0.15, 0.25), 0.5)

    pan = sweep(noise(0.85), [150, 420, 160], [500, 1700, 420]) * env(0.85, (0, 0), (0.4, 1), (0.85, 0))
    save("pan", pan, 0.4)


# ---- the applicant ----
def cloud():
    s = 0.7
    air = sweep(noise(s), [250, 500], [700, 1500]) * env(s, (0, 0), (0.25, 1), (s, 0))
    save("rise", air + 0.25 * tone(s, 190, 330) * env(s, (0, 0), (0.2, 1), (0.55, 0), (s, 0)), 0.5)

    # it wants to be thunder when it is grown up
    s = 0.62
    small = tone(0.09, 340, 620) * env(0.09, (0, 0), (0.01, 1), (0.09, 0))
    grumble = drive(band(noise(s), 70, 260, 2), 2) * env(s, (0, 0), (0.03, 1), (0.12, 0.5), (0.2, 0.8), (s, 0))
    out = np.zeros(int(0.8 * RATE))
    place(out, small, 0, 0.5), place(out, grumble, 0.07, 1), place(out, band(noise(0.08), 900, 4200) * dies(0.08, 0.015), 0.07, 0.5)
    save("hiccup", room(out, 0.2, 0.4), 0.62)

    out = np.zeros(int(0.75 * RATE))
    for i, f in enumerate((523, 659, 784, 1047)):
        place(out, tone(0.17, f * 0.94, f * 1.03, 0.4) * env(0.17, (0, 0), (0.02, 1), (0.17, 0)) + 0.3 * tone(0.17, f * 1.9, f * 2.06, 0.4) * env(0.17, (0, 0), (0.01, 1), (0.1, 0)), i * 0.085)
    save("glad", room(out, 0.25, 0.4), 0.5)

    out = np.zeros(int(0.95 * RATE))
    for i, (f, g) in enumerate(((440, 415), (370, 330), (311, 233))):
        place(out, (tone(0.32, f, g) + 0.25 * tone(0.32, f * 2, g * 2)) * env(0.32, (0, 0), (0.05, 1), (0.32, 0)), i * 0.21)
    save("sad", room(out, 0.25, 0.5), 0.5)

    s = 0.75
    leap = sweep(noise(s), [200, 300, 1300, 2600], [500, 900, 4000, 7500]) * env(s, (0, 0), (0.1, 0.12), (0.34, 1), (s, 0))
    save("leap", leap + 0.35 * tone(s, 160, 900, 1.8) * env(s, (0, 0), (0.1, 0.6), (0.4, 0.5), (0.6, 0), (s, 0)), 0.62)

    s = 1.25
    deep = sum(tone(s, f, f * 1.5, 1.3) * a for f, a in ((49, 1), (73.4, 0.7), (98, 0.5), (147, 0.25)))
    air = sweep(noise(s), [70, 160], [260, 1100])
    save("swell", (deep * 0.6 + air * 1.6) * env(s, (0, 0), (0.72, 1), (0.95, 0.3), (s, 0)), 0.75)


# ---- the desk ----
def paper():
    s = 0.55
    scrape = sweep(noise(s), [1100, 1900, 900], [5200, 7600, 3600]) * env(s, (0, 0), (0.05, 0.8), (0.18, 1), (0.42, 0.25), (s, 0))
    scrape *= 0.75 + 0.25 * band(noise(s), 0, 60) / 0.05
    slide = scrape + np.pad(band(noise(0.1), 90, 420) * dies(0.1, 0.02) * 2.2, (int(0.4 * RATE), int(s * RATE) - int(0.4 * RATE) - int(0.1 * RATE)))
    save("slide", slide, 0.55)

    s = 0.62
    x = sweep(noise(s), [900, 2300, 1400, 500], [3600, 9000, 6800, 2400]) * env(s, (0, 0), (0.06, 0.5), (0.2, 0.32), (0.33, 0.95), (0.42, 0.4), (s, 0))
    for _ in range(26):                                     # paper crackles where it bends
        place(x, band(noise(0.012), 1800, 9000) * dies(0.012, 0.002), rng.uniform(0.03, 0.42), rng.uniform(0.3, 1.1))
    place(x, band(noise(0.14), 110, 700) * dies(0.14, 0.018), 0.40, 2.6)
    save("page", x, 0.6)

    s = 0.5
    drop = tone(0.1, 900, 1500, 0.5) * dies(0.1, 0.02)
    out = np.zeros(int(s * RATE))
    save("drip", room(place(out, drop, 0), 0.3, 0.4), 0.4)


def machine():
    s = 0.9
    out = band(noise(s), 90, 420, 1.5) * env(s, (0, 0), (0.05, 0.9), (0.6, 0.7), (s, 0)) * 1.4
    out += band(noise(s), 2200, 4200) * env(s, (0, 0), (0.1, 0.12), (0.65, 0.08), (s, 0))
    at, gap = 0.0, 0.034
    while at < 0.78:                                        # the teeth of the rail, slower and slower
        click = metal(0.05, rng.uniform(950, 1250), 0.007) * 0.7 + band(noise(0.05), 700, 3800) * dies(0.05, 0.005)
        place(out, click, at, 0.85 - at * 0.45)
        gap *= 1.055
        at += gap
    save("roll", room(out, 0.12, 0.3), 0.6)

    s = 0.6
    out = tone(s, 120, 52, 0.4) * dies(s, 0.05) * 1.3 + band(noise(s), 200, 1700) * dies(s, 0.016) * 2
    out += metal(s, 340, 0.09) * 0.45
    place(out, metal(0.3, 910, 0.05) * 0.4 + band(noise(0.3), 1000, 5000) * dies(0.3, 0.008), 0.085, 0.8)
    save("stop", room(drive(out, 1.6), 0.18, 0.4), 0.78)

    s = 0.24
    lamp = (tone(s, 880) + 0.4 * tone(s, 1760) + 0.15 * tone(s, 2640)) * env(s, (0, 0), (0.004, 1), (0.08, 0.7), (s, 0))
    place(lamp, band(noise(0.02), 1500, 7000) * dies(0.02, 0.002), 0, 1.2)
    save("lamp", lamp, 0.4)

    s = 0.09
    save("tooth", metal(s, 1500, 0.01) * 0.8 + band(noise(s), 900, 5200) * dies(s, 0.006) * 1.2 + tone(s, 260, 170) * dies(s, 0.012) * 0.8, 0.6)

    # a pull on the handle: the spring is wound, then the bolt lets go
    s = 0.27
    creak = np.zeros(int(s * RATE))
    at, gap = 0.0, 0.021
    while at < 0.2:
        place(creak, metal(0.04, 620 + at * 2600, 0.006) + band(noise(0.04), 900, 3600) * dies(0.04, 0.004) * 0.8, at, 0.4 + at * 3)
        gap *= 0.93
        at += gap
    save("lever", creak + sweep(noise(s), [300, 1200], [900, 4200]) * env(s, (0, 0), (0.1, 0.1), (0.24, 0.8), (s, 0)), 0.55)

    # the stamp. Everything in the scene is for this one
    s = 1.5
    body = tone(s, 128, 36, 0.32) * dies(s, 0.13) * 1.7
    fist = band(noise(s), 60, 900, 1.5) * dies(s, 0.03) * 3.2
    crack = band(noise(s), 1500, 9000, 1) * dies(s, 0.006) * 2.2
    iron = metal(s, 183, 0.24, ((1, 1), (2.32, 0.7), (3.7, 0.5), (6.1, 0.3), (9.4, 0.14))) * 0.42
    out = body + fist + crack + iron
    for k, (at, v) in enumerate(((0.055, 0.6), (0.11, 0.35), (0.19, 0.22))):   # the frame rattles
        place(out, metal(0.2, 720 + k * 190, 0.03) * 0.6 + band(noise(0.2), 600, 4200) * dies(0.2, 0.008), at, v)
    save("stamp", room(drive(out, 1.9), 0.32, 0.9, 7), 0.97)

    s = 0.62
    hiss = sweep(noise(s), [1700, 3600], [6000, 10500]) * env(s, (0, 0), (0.02, 0.8), (0.12, 0.45), (0.3, 0.1), (s, 0))
    peel = band(noise(0.06), 400, 2600) * dies(0.06, 0.012) * 2
    out = place(hiss, peel, 0.0)
    spring = np.sin(2 * np.pi * np.cumsum(190 + 60 * np.sin(2 * np.pi * 21 * t(0.3)) * dies(0.3, 0.08)) / RATE) * dies(0.3, 0.05)
    place(out, spring, 0.17, 0.5), place(out, metal(0.25, 520, 0.05) + band(noise(0.25), 500, 3000) * dies(0.25, 0.01) * 1.5, 0.27, 0.8)
    save("lift", room(out, 0.15, 0.3), 0.6)

    s = 0.13
    flap = band(noise(s), 500, 4200) * dies(s, 0.007) * 1.4 + tone(s, 430, 250) * dies(s, 0.014)
    place(flap, band(noise(0.04), 1200, 6500) * dies(0.04, 0.004), 0.045, 1.1)
    save("count", room(flap, 0.15, 0.2), 0.66)


def weather():
    # one drop into an empty well
    s = 0.9
    f = 830 + 620 * np.clip(t(s) / 0.07, 0, 1) ** 2
    drop = np.sin(2 * np.pi * np.cumsum(f) / RATE) * dies(s, 0.055)
    drop += 0.5 * metal(s, 1244.5, 0.16, ((1, 1), (2.01, 0.3), (3.9, 0.12)))
    drop += band(noise(s), 2500, 9000) * dies(s, 0.003)
    save("plink", room(drop, 0.5, 1.1, 5), 0.6)

    s = 3.6
    two = []
    for side in range(2):
        crack = np.zeros(int(s * RATE))
        for _ in range(34):
            place(crack, band(noise(0.09), 500, 9000, 1) * dies(0.09, 0.012), abs(rng.normal(0, 0.09)), rng.uniform(0.3, 1.4))
        low = drive(band(noise(s), 28, 190, 1.6) * 7, 1.4) * env(s, (0, 0), (0.05, 1), (0.4, 0.62), (0.7, 0.85), (1.3, 0.42), (1.9, 0.5), (s, 0))
        mid = band(noise(s), 150, 900) * env(s, (0, 0), (0.03, 1), (0.5, 0.35), (1.2, 0.15), (s, 0)) * 1.6
        two.append(crack * 1.1 + low + mid)
    save("thunder", np.array([drive(x, 1.4) for x in two]), 0.92)

    s = 11.0
    two = []
    for side in range(2):
        x = band(noise(s), 900, 7800, 0.8) * 0.9 + band(noise(s), 180, 800, 1) * 0.8
        for _ in range(2600):
            place(x, band_drop(), rng.uniform(0, s - 0.05), rng.uniform(0.04, 0.36))
        two.append(x)
    save("rain", np.array(two) * env(s, (0, 0), (0.25, 0.7), (1.2, 1), (5.6, 0.8), (8, 0.5), (s, 0)), 0.5)

    s = 1.25
    turn = 0.6 + 0.4 * np.sin(2 * np.pi * np.cumsum(np.linspace(5, 13, int(s * RATE))) / RATE)
    x = sweep(noise(s), [220, 700, 500], [900, 2600, 1800]) * turn * env(s, (0, 0), (0.35, 1), (0.95, 0.9), (s, 0))
    howl = tone(s, 260, 520) * 0.18 * turn * env(s, (0, 0), (0.4, 1), (s, 0))
    save("twister", x + howl, 0.6)

    s = 1.0
    out = np.zeros(int(s * RATE))
    for i in range(9):
        place(out, metal(0.06, 600 + i * 45, 0.01) + band(noise(0.06), 500, 4000) * dies(0.06, 0.008) * 1.4, 0.117 * (i / 9) ** 0.5, 0.35 + i * 0.05)
    slam = tone(0.6, 150, 48, 0.4) * dies(0.6, 0.06) * 1.6 + band(noise(0.6), 150, 2600) * dies(0.6, 0.025) * 2.6 + metal(0.6, 260, 0.12) * 0.5
    place(out, slam, 0.117)
    place(out, metal(0.2, 640, 0.04) + band(noise(0.2), 600, 3600) * dies(0.2, 0.01), 0.2, 0.4)
    save("shutter", room(drive(out, 1.7), 0.25, 0.5), 0.88)

    # six people who have not cheered for a long time
    s = 1.5
    two = np.zeros((2, int(s * RATE)))
    for k in range(9):
        long = rng.uniform(0.5, 0.95)
        base = rng.choice([1, 1.33, 1.5, 2]) * rng.uniform(190, 235)
        f0 = base * np.interp(t(long) / long, [0, 0.25, 1], [0.8, 1.25, 0.95]) * (1 + 0.012 * np.sin(2 * np.pi * 6 * t(long)))
        buzz = np.cumsum(f0) / RATE % 1 - 0.5
        v = band(buzz, 600, 1000, 3) + 0.6 * band(buzz, 1000, 1500, 3) + 0.25 * band(buzz, 2300, 3100, 3) + 0.15 * band(noise(long), 1500, 4000)
        v *= env(long, (0, 0), (0.06, 1), (long * 0.6, 0.8), (long, 0))
        pan = rng.uniform(0.2, 0.8)
        at = rng.uniform(0, 0.45)
        place(two[0], v, at, 1 - pan), place(two[1], v, at, pan)
    save("cheer", np.array([room(x, 0.7, 0.7, 11 + i) for i, x in enumerate(two)]), 0.45)


DROPS = None


def band_drop():
    global DROPS
    if DROPS is None:
        DROPS = [band(noise(0.02), 1500, 9500) * dies(0.02, 0.0022) + 0.5 * tone(0.02, f, f * 1.4) * dies(0.02, 0.004) for f in np.linspace(900, 3200, 24)]
    return DROPS[rng.integers(len(DROPS))]


# ---- music ----
def pluck(note, seconds, bright=0.5, half=0.25, seed=0):
    """A string: noise that goes round and loses its edges on the way."""
    f = 440 * 2 ** ((note - 69) / 12)
    n = int(seconds * RATE)
    size = RATE / f
    whole = int(size - 0.5)
    part = size - 0.5 - whole
    r = np.random.default_rng(seed + note)
    first = band(r.uniform(-1, 1, 4096), 0, f * (3 + bright * 14), 1)[:whole + 1]
    first -= first.mean()
    out = np.zeros(n + whole + 2)
    out[:whole + 1] = first
    keep = 0.5 ** (1 / (half * f))
    for i in range(whole + 1, n, whole):                    # a round at a time; each needs only the one before
        j = min(n, i + whole)
        k = np.arange(i, j)
        a = out[k - whole - 1] if whole + 1 <= i else 0
        b = out[k - whole]
        out[i:j] = keep * ((0.5 + part * 0.5) * a + (0.5 - part * 0.5) * b)
    return out[:n] * np.linspace(1, 0, n) ** 0.3


def bell(note, seconds, half=0.5):
    f = 440 * 2 ** ((note - 69) / 12)
    x = t(seconds)
    return sum(a * np.sin(2 * np.pi * f * r * x) * 0.5 ** (x / (half / r ** 0.7)) for r, a in ((1, 1), (2.0, 0.35), (3.01, 0.22), (5.4, 0.1)))


def pad(notes, seconds, side):
    out = np.zeros(int(seconds * RATE))
    r = np.random.default_rng(40 + side)
    for note in notes:
        f = 440 * 2 ** ((note - 69) / 12)
        for k in range(4):
            slow = 1 + 0.0035 * np.sin(2 * np.pi * r.uniform(4.6, 5.8) * t(seconds) + r.uniform(0, 6))
            out += (np.cumsum(f * 2 ** (r.normal(0, 7) / 1200) * slow) / RATE + r.random()) % 1 - 0.5
    return band(out, 130, 2100, 1)


BEAT = 0.5                                                  # 30 ticks


def loop(two, tail):
    """What still sounds at the end goes on at the beginning."""
    n = two.shape[1] - int(tail * RATE)
    out = two[:, :n].copy()
    out[:, :two.shape[1] - n] += two[:, n:]
    return out


def music():
    # a clerk's music: low strings that walk, a wooden clock
    beats, tail = 8, 1.5
    two = np.zeros((2, int((beats * BEAT + tail) * RATE)))
    def put(x, beat, volume, pan=0.5):
        place(two[0], x, beat * BEAT, volume * (1 - pan) * 2 ** 0.5), place(two[1], x, beat * BEAT, volume * pan * 2 ** 0.5)
    for b, note in enumerate((38, 45, 41, 45, 34, 41, 37, 40)):
        put(pluck(note, 0.9, 0.35, 0.22), b, 1.0, 0.45)
        for k, up in enumerate(((62, 65), (62, 65), (62, 65), (62, 65), (58, 62), (58, 65), (61, 64), (61, 67))[b]):
            put(pluck(up, 0.35, 0.4, 0.08, k), b + 0.5, 0.34, 0.65)
    for b, note in ((0, 74), (1.5, 77), (2, 76), (2.5, 74), (3, 69), (4, 70), (5.5, 74), (6, 73), (6.5, 76), (7, 69)):
        put(pluck(note, 0.8, 0.8, 0.2), b, 0.62, 0.35)
    for b in range(16):
        tick = (tone(0.05, 1900 if b % 2 == 0 else 1430) * dies(0.05, 0.006) + band(noise(0.05), 1500, 6000) * dies(0.05, 0.003) * 0.6)
        put(tick, b / 2, 0.13 if b % 2 == 0 else 0.08, 0.6)
    save("waiting", loop(two, tail), 0.6, ends=0)

    # and what is under it all the time: the same notes, but the sun comes out of them
    beats, tail = 16, 3.0
    two = np.zeros((2, int((beats * BEAT + tail) * RATE)))
    chords = ((38, (62, 66, 69, 74)), (37, (61, 64, 69, 73)), (35, (62, 66, 71, 74)), (43, (62, 67, 71, 74)))
    for bar, (low, high) in enumerate(chords):
        for side in range(2):
            swell = env(2.6, (0, 0), (0.09, 1), (1.9, 0.8), (2.6, 0))
            place(two[side], pad((low + 12,) + high, 2.6, side) * swell, bar * 4 * BEAT, 0.62)
        for b in (0, 1.5, 2, 3):
            put(pluck(low if b != 3 else low + 7, 1.0, 0.45, 0.32), bar * 4 + b, 1.25, 0.5)
        up = (high[0], high[2], high[3], high[1] + 12, high[2] + 12, high[1] + 12, high[3], high[2])
        for k, note in enumerate(up):
            put(pluck(note, 1.1, 0.9, 0.3, k), bar * 4 + k / 2, 0.62, 0.3 + 0.4 * (k % 2))
    for b, note, long in ((0, 78, 1.5), (1.5, 81, 0.5), (2, 86, 2), (4, 85, 1), (5, 81, 1), (6, 76, 1), (7, 81, 1), (8, 83, 1.5), (9.5, 86, 0.5), (10, 90, 2), (12, 88, 1), (13, 86, 1), (14, 83, 1), (15, 79, 1)):
        put(bell(note, 1.6, 0.4), b, 0.5, 0.56)
        put(bell(note - 12, 1.6, 0.3), b, 0.22, 0.44)
    save("valley", loop(two, tail), 0.72, ends=0)


if __name__ == "__main__":
    for part in (outside, cloud, paper, machine, weather, music):
        part()
