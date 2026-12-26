"""The sounds and the two pieces of music, made of noise, sines and filters. All of it is arithmetic of exact.py, so the files are the
same on every computer. The music is in D minor. When the lamp catches fire one hears the same D with a major third: that is the
whole idea of the game in one chord."""
import struct
from functools import lru_cache
from math import sqrt

from exact import Chance, sin, two_to

HZ = 32000                                                  # of the short ones
MUSIC_HZ = 24000
TABLE = [sin(i * 360 / 4096) for i in range(4097)]


def keep(half, hz=HZ):
    """What is left after one sample, when half is gone after `half` seconds."""
    return two_to(-1 / (half * hz))


def silence(seconds, hz=HZ):
    return [0.0] * int(seconds * hz)


def tone(seconds, start, end=None, bend=1.0, hz=HZ, partials=((1, 1.0),)):
    """A sine that glides from one pitch to another, with overtones. bend above 1: most of the way at first."""
    end = end or start
    n, out, table = int(seconds * hz), [], TABLE
    at = [0.0] * len(partials)
    step = 4096 / hz
    for i in range(n):
        left = 1 - i / n
        part = 1 - left * left if bend > 1 else i / n
        pitch, value = (start + (end - start) * part) * step, 0.0
        for k, (times, loud) in enumerate(partials):
            a = at[k]
            value += loud * table[int(a)]
            a += pitch * times
            while a >= 4096:
                a -= 4096
            at[k] = a
        out.append(value)
    return out


def noise(seconds, seed, hz=HZ):
    chance = Chance(seed)
    return [chance.next() * 2 - 1 for _ in range(int(seconds * hz))]


def low(samples, start, end=None, hz=HZ):
    """Takes away what is above a pitch."""
    last, out = 0.0, []
    if end is None:                                         # the same all the time, which is much quicker
        w = 6.283185 * start / hz
        w /= 1 + w
        for sample in samples:
            last += (sample - last) * w
            out.append(last)
        return out
    n = len(samples)
    for i, sample in enumerate(samples):
        w = 6.283185 * (start + (end - start) * i / n) / hz
        last += (sample - last) * w / (1 + w)
        out.append(last)
    return out


def high(samples, pitch, hz=HZ):
    return [a - b for a, b in zip(samples, low(samples, pitch, hz=hz))]


def band(samples, pitches, narrow, hz=HZ):
    """Lets a narrow band through that wanders along the pitches."""
    n, a, b, out = len(samples), 0.0, 0.0, []
    damp, parts = 1 / narrow, len(pitches) - 1
    for i, sample in enumerate(samples):
        x = i * parts / n
        k = int(x)
        f = 2 * TABLE[int(4096 * (pitches[k] + (pitches[k + 1] - pitches[k]) * (x - k)) / hz / 2)]
        a += f * b
        b += f * (sample - a - damp * b)
        out.append(b)
    return out


def fade(samples, attack, half, hold=0.0, hz=HZ):
    """Comes in `attack` seconds, stays for `hold`, then half of it is gone every `half` seconds."""
    rise, stay, factor, now, out = max(1, int(attack * hz)), int((attack + hold) * hz), keep(half, hz), 1.0, []
    last = len(samples) - int(0.012 * hz)                   # and it never ends with a click
    for i, sample in enumerate(samples):
        if i < rise:
            loud = i / rise
        else:
            if i > stay:
                now *= factor
            loud = now
        out.append(sample * loud * (1 if i < last else max(0.0, (len(samples) - 1 - i) / (0.012 * hz))))
    return out


def swell(samples, top):
    """Louder until `top` (0 to 1), then softer: something that passes by."""
    n = len(samples)
    out = []
    for i, sample in enumerate(samples):
        x = i / n
        loud = x / top if x < top else (1 - x) / (1 - top)
        out.append(sample * loud * loud)
    return out


def together(*layers):
    """(samples, volume, second at which it begins) on top of each other."""
    hz = HZ
    out = [0.0] * max(int(at * hz) + len(samples) for samples, _, at in layers)
    for samples, loud, at in layers:
        start = int(at * hz)
        for i, sample in enumerate(samples):
            out[start + i] += sample * loud
    return out


def driven(samples, much):                                  # rounder and fuller, as something too loud for its body
    return [much * s / (1 + abs(much * s)) for s in samples]


def struck(pitches, half, seed, click=0.5):
    """Something hard is hit: a click, and each of its own pitches rings for a moment."""
    chance, layers = Chance(seed), []
    for k, pitch in enumerate(pitches):
        rings = half * (1 - 0.12 * k)
        layers.append((fade(tone(rings * 7, pitch * (1 + chance.around(0.04))), 0.0008, rings), 1 / (1 + 0.5 * k), 0))
    layers.append((fade(high(noise(0.02, seed + 1), 1500), 0.0003, 0.003), click, 0))
    return together(*layers)


def gravel(seconds, grains, pitch, seed, falls=True):
    """Many small stones, fewer and fewer of them."""
    chance, layers = Chance(seed), []
    for k in range(grains):
        at = chance.next()
        at = seconds * (at * at if falls else at)
        size = 0.3 + 0.7 * chance.next()
        layers.append((fade(band(noise(0.03, seed + 7 * k), (pitch * (0.6 + chance.next()),) * 2, 4), 0.001, 0.005 + 0.004 * size), size * (1 - 0.6 * at / seconds), at))
    return together(*layers)


def fire(seconds, seed, thick=8):
    """It roars low, and it crackles."""
    chance = Chance(seed)
    roar = low(low(noise(seconds, seed), 420), 700)
    crackle = [(fade(high(noise(0.012, seed + 3 * k), 1800), 0.0004, 0.0016), 0.25 + 0.6 * chance.next(), chance.next() * (seconds - 0.02)) for k in range(int(seconds * thick * 2))]
    return together((roar, 2.2, 0), *crackle)


def bell(pitch, half, soft=0.004):
    """A small bell of glass: overtones that are not quite in tune and go sooner than the tone."""
    return together(*[(fade(tone(half * 7 / (1 + 0.6 * k), pitch * times), soft, half / (1 + 0.6 * k)), loud, 0) for k, (times, loud) in enumerate(((1, 1.0), (2.01, 0.42), (3.03, 0.2), (5.4, 0.08)))])


def warm(pitch, seconds, rise, half):
    """A tone like a breath: two that are a little apart, few overtones."""
    parts = ((1, 1.0), (2, 0.28), (3, 0.12), (4, 0.04))
    return fade([a + b for a, b in zip(tone(seconds, pitch * 0.9985, partials=parts), tone(seconds, pitch * 1.0015, partials=parts))], rise, half, seconds * 0.12)


D2, A2, D3, FS3, A3, D4, FS4, A4, D5, E5, FS5, A5 = 73.42, 110.0, 146.83, 185.0, 220.0, 293.66, 369.99, 440.0, 587.33, 659.26, 739.99, 880.0


# ---- the keeper ----
def swing_light(): return swell(band(noise(0.2, 1), (700, 2600, 1900, 800), 2.2), 0.42)
def swing_heavy(): return together((swell(band(noise(0.36, 2), (260, 1300, 900, 240), 1.8), 0.5), 1, 0), (swell(low(noise(0.36, 3), 260), 0.55), 1.6, 0))


def dash():
    cloth = swell(band(noise(0.3, 4), (500, 1500, 700), 1.4), 0.25)
    return [s * (0.72 + 0.28 * TABLE[int(i * 4096 * 34 / HZ) % 4096]) for i, s in enumerate(cloth)]                  # it flutters


def step(seed):
    return together((fade(low(noise(0.07, seed), 700, 260), 0.002, 0.012), 1.5, 0), (fade(low(noise(0.05, seed + 1), 1500, 500), 0.002, 0.008), 0.5, 0.035), (gravel(0.05, 3, 3200, seed + 2), 0.12, 0.02))


def throw(): return together((swell(band(noise(0.26, 21), (500, 1900, 1200), 1.6), 0.3), 1, 0), (swell(fire(0.3, 22, 22), 0.4), 0.7, 0))
def ember_lands(): return together((fade(low(noise(0.12, 23), 1600, 300), 0.001, 0.02), 1.4, 0), (fade(fire(0.4, 24, 40), 0.002, 0.07), 0.8, 0.01), (fade(high(noise(0.4, 25), 3500), 0.02, 0.07), 0.22, 0))
def ember_back(): return together((bell(A5, 0.09), 1, 0), (bell(D5 * 2, 0.12), 0.8, 0.07))


def hurt(): return together((flesh(31), 1, 0), (fade(driven(tone(0.4, 170, 62, 2), 2), 0.002, 0.07), 0.9, 0), (fade(tone(0.5, 233.1), 0.004, 0.08), 0.28, 0), (fade(tone(0.5, 246.9), 0.004, 0.08), 0.28, 0))


def fall():                                                 # the staff rolls away, and the light goes
    chord = [(warm(p, 2.4, 0.05, 0.42), 0.32, 0.12) for p in (D2 * 2, A2 * 2 * 0.9439, D4 * 0.9439)]
    wood = [(struck((410, 980, 1530), 0.02, 40 + k), 0.5 - 0.09 * k, at) for k, at in enumerate((0.36, 0.56, 0.69, 0.77))]
    return together((fade(driven(tone(0.9, 120, 34, 2), 2.5), 0.003, 0.16), 1, 0), (flesh(38), 0.6, 0), *chord, *wood)


# ---- what a blow meets ----
def flesh(seed): return together((fade(low(noise(0.16, seed), 1100, 240), 0.001, 0.02), 2, 0), (fade(tone(0.18, 150, 70, 2), 0.001, 0.035), 0.9, 0))


def bone(seed):
    c = Chance(seed)
    p = 620 + 260 * c.next()
    return together((struck((p, p * 1.83, p * 2.71, p * 4.1), 0.014, seed), 0.8, 0), (struck((p * 1.31, p * 2.4), 0.01, seed + 5), 0.45, 0.018 + 0.012 * c.next()), (fade(tone(0.1, 190, 90, 2), 0.001, 0.02), 0.7, 0))


def rock(seed):
    c = Chance(seed)
    p = 270 + 90 * c.next()
    return together((struck((p, p * 1.62, p * 2.37, p * 3.9), 0.026, seed), 0.8, 0), (gravel(0.24, 9, 2300, seed + 9), 0.4, 0.02), (fade(tone(0.2, 120, 58, 2), 0.001, 0.045), 1, 0))


def hit_heavy(): return together((fade(driven(tone(0.5, 128, 36, 2), 3), 0.001, 0.09), 1, 0), (fade(low(noise(0.2, 61), 1900, 200), 0.0008, 0.024), 1.3, 0))


# ---- the foes. What they announce has to be told apart with closed eyes ----
def foe_rises(): return together((swell(low(noise(0.85, 71), 190), 0.35), 3, 0), (gravel(0.8, 34, 1500, 72, False), 0.5, 0))


def husk_announces():                                       # a rasping breath that goes up
    rasp = tone(0.5, 120, 260, partials=tuple((k, 1 / k) for k in range(1, 9)))
    broken = [s * (0.55 + 0.45 * (1 if int(i * 46 / HZ) % 2 else -0.4)) for i, s in enumerate(rasp)]
    return swell(together((band(broken, (600, 900, 1500), 3), 0.8, 0), (band(noise(0.5, 73), (1200, 1900, 3100), 2.5), 0.7, 0)), 0.8)


def spitter_announces():                                    # it gurgles, faster and higher
    layers, at = [], 0.0
    for k in range(9):
        layers.append((fade(tone(0.075, 170 + 42 * k, 330 + 75 * k), 0.006, 0.016), 0.45 + 0.06 * k, at))
        at += 0.075 - 0.004 * k
    return together(*layers, (swell(low(noise(0.55, 74), 500), 0.85), 1.4, 0))


def warden_announces():                                     # a horn of stone. A whole second, as long as the shield goes up
    horn = tone(1.05, 55, 73.42, partials=((1, 1.0), (2, 0.7), (3, 0.5), (4, 0.3), (5, 0.22), (6, 0.12), (7, 0.08)))
    return together((swell(driven(horn, 0.8), 0.78), 1.4, 0), (swell(gravel(1.0, 40, 900, 75, False), 0.6), 0.4, 0), (swell(low(noise(1.0, 76), 160), 0.7), 2, 0))


def foe_is_sure(): return together((fade(tone(0.3, 1244.5, partials=((1, 1.0), (1.51, 0.6), (2.74, 0.35))), 0.001, 0.035), 0.6, 0), (fade(high(noise(0.2, 77), 4000), 0.001, 0.022), 0.7, 0))
def husk_strikes(): return together((swell(band(noise(0.22, 78), (500, 2100, 700), 1.8), 0.35), 1.2, 0), (bone(79), 0.35, 0.06), (fade(tone(0.2, 140, 60, 2), 0.002, 0.04), 0.6, 0.05))
def spitter_shoots(): return together((fade(driven(tone(0.2, 420, 95, 2), 2), 0.001, 0.035), 0.9, 0), (swell(fire(0.42, 80, 26), 0.2), 1, 0.01), (fade(low(noise(0.1, 81), 2400, 600), 0.001, 0.014), 1, 0))


def warden_strikes():
    boom = fade(driven(tone(1.3, 92, 27, 2), 3.5), 0.002, 0.2)
    return together((boom, 1, 0), (fade(low(noise(0.9, 82), 1500, 90), 0.001, 0.07), 2.4, 0), (rock(83), 0.7, 0), (gravel(1.1, 44, 1700, 84), 0.45, 0.06))


def elder_calls():
    growl = tone(1.4, 49, 73.42, partials=tuple((k, 1 / (0.6 * k + 0.4)) for k in range(1, 12)))
    growl = [s * (0.7 + 0.3 * TABLE[int(i * 4096 * 23 / HZ) % 4096]) for i, s in enumerate(growl)]
    return together((swell(driven(together((band(growl, (380, 700, 520), 2), 1, 0), (low(growl, 240), 0.8, 0)), 1.6), 0.4), 1.3, 0), (swell(low(noise(1.4, 85), 300), 0.35), 2.2, 0), (gravel(1.3, 30, 1200, 86), 0.3, 0.1))


def elder_runs(): return together(*[(fade(driven(tone(0.3, 95, 34, 2), 3), 0.002, 0.05), 1, k * 0.166) for k in range(4)], *[(gravel(0.15, 6, 1600, 87 + k), 0.5, k * 0.166 + 0.02) for k in range(4)])


def foe_falls():
    c = Chance(91)
    bones = [(bone(92 + 3 * k), 0.75 - 0.07 * k, 0.03 + 0.07 * k + 0.03 * c.next()) for k in range(7)]
    return together(*bones, (swell(low(high(noise(0.7, 90), 300), 1500), 0.2), 0.8, 0), (fade(tone(0.3, 130, 50, 2), 0.001, 0.05), 0.8, 0))


# ---- after the fight ----
def spark_flies():                                          # rises for as long as the spark flies
    c, notes = Chance(95), (D4, FS4, A4, D5, E5, FS5, A5, D5 * 2, FS5 * 2)
    return together((swell(high(noise(0.8, 96), 2500), 0.85), 0.16, 0), *[(bell(p, 0.05), 0.3 + 0.05 * k, 0.03 + 0.08 * k + 0.01 * c.next()) for k, p in enumerate(notes)])


def lamp_catches():
    """The one that has to be beautiful. The flame takes a breath, then the chord opens from below, one voice after the other."""
    breath = swell(low(noise(0.9, 97), 260, 2400), 0.3)
    chord = [(warm(p, 4.6, rise, 0.75), loud, at) for p, loud, rise, at in ((D2, 0.62, 0.05, 0.05), (A2, 0.4, 0.12, 0.08), (D3, 0.4, 0.16, 0.12), (FS3, 0.3, 0.22, 0.18), (A3, 0.27, 0.26, 0.24),
                                                                      (D4, 0.2, 0.32, 0.32), (FS4, 0.17, 0.4, 0.42), (E5, 0.05, 0.6, 0.7))]
    sparks = [(bell(p, 0.3, 0.008), loud, at) for p, loud, at in ((A4, 0.16, 0.42), (D5, 0.15, 0.6), (FS5, 0.13, 0.8), (A5, 0.09, 1.04), (D5 * 2, 0.06, 1.34))]
    return together((breath, 1.5, 0), (fade(tone(0.8, 70, 36.7, 2), 0.004, 0.16), 0.9, 0.04), (fade(fire(3.6, 98, 9), 0.1, 0.7, 0.4), 0.36, 0.1), *chord, *sparks)


def pillar_catches(): return together((swell(low(noise(0.4, 99), 400, 2200), 0.3), 1.2, 0), (fade(fire(0.9, 100, 10), 0.03, 0.17), 0.45, 0.05), (warm(D4, 1.1, 0.06, 0.17), 0.14, 0.04), (warm(A3, 1.1, 0.06, 0.17), 0.12, 0.04))
def gift_comes(): return together((bell(D5, 0.16, 0.01), 0.8, 0), (bell(A4, 0.16, 0.01), 0.6, 0.06), (swell(high(noise(0.5, 101), 3000), 0.3), 0.08, 0))
def gift_taken(): return together(*[(bell(p, 0.2, 0.006), 0.6, 0.07 * k) for k, p in enumerate((D4, FS4, A4, D5, FS5))], (swell(low(noise(0.6, 102), 300, 2600), 0.35), 0.8, 0), (warm(D3, 1.3, 0.05, 0.2), 0.3, 0.05))


def door():                                                 # sinks for three quarters of a second, then it is down
    grind = band(noise(0.8, 103), (240, 330, 210), 1.6)
    grind = [s * (0.6 + 0.4 * TABLE[int(i * 4096 * 17 / HZ) % 4096]) for i, s in enumerate(grind)]
    return together((swell(grind, 0.5), 1.8, 0), (swell(gravel(0.75, 40, 1300, 104, False), 0.5), 0.4, 0), (fade(driven(tone(0.5, 88, 38, 2), 2.5), 0.002, 0.08), 1, 0.74), (rock(105), 0.4, 0.74))


# How loud each one is at its loudest, for the ear and not for the file: 1 is the blow of a warden. What tells the player something
# is louder than what only belongs to it.
SHORT = {
    "swing_light": (swing_light, 0.24), "swing_heavy": (swing_heavy, 0.36), "dash": (dash, 0.24), "throw": (throw, 0.28), "ember_lands": (ember_lands, 0.32), "ember_back": (ember_back, 0.2),
    "hurt": (hurt, 0.7), "fall": (fall, 0.75), "hit_heavy": (hit_heavy, 0.66),
    **{f"step{k}": ((lambda k=k: step(10 + 3 * k)), 0.1) for k in range(1, 5)},
    **{f"bone{k}": ((lambda k=k: bone(50 + 11 * k)), 0.42) for k in range(1, 4)}, **{f"stone{k}": ((lambda k=k: rock(150 + 11 * k)), 0.46) for k in range(1, 4)},
    **{f"flesh{k}": ((lambda k=k: flesh(250 + 11 * k)), 0.42) for k in range(1, 4)},
    "foe_rises": (foe_rises, 0.24), "husk_announces": (husk_announces, 0.34), "spitter_announces": (spitter_announces, 0.34), "warden_announces": (warden_announces, 0.55), "foe_is_sure": (foe_is_sure, 0.3),
    "husk_strikes": (husk_strikes, 0.42), "spitter_shoots": (spitter_shoots, 0.42), "warden_strikes": (warden_strikes, 1.0), "elder_calls": (elder_calls, 0.85), "elder_runs": (elder_runs, 0.7),
    "foe_falls": (foe_falls, 0.5), "spark_flies": (spark_flies, 0.24), "lamp_catches": (lamp_catches, 0.72), "pillar_catches": (pillar_catches, 0.3), "gift_comes": (gift_comes, 0.24), "gift_taken": (gift_taken, 0.45),
    "door": (door, 0.5),
}


def loudness(samples, hz=HZ):
    """Of the loudest twentieth of a second. The ear hears little of the deep part, so half of what is below 150 hertz does not count."""
    heard = [s - 0.5 * d for s, d in zip(samples, low(samples, 150, hz=hz))]
    n, most, total = int(0.05 * hz), 0.0, 0.0
    for i, s in enumerate(heard):
        total += s * s
        if i >= n:
            total -= heard[i - n] * heard[i - n]
        most = max(most, total)
    return sqrt(most / n)


def levelled(ears, loud, hz=HZ):
    """One list of samples or two, all by the same measure, so that what is on the left stays there."""
    size = 0.32 * loud / loudness([sum(both) / len(ears) for both in zip(*ears)], hz)
    if max(abs(s) for samples in ears for s in samples) * size <= 0.97:
        return [[s * size for s in samples] for samples in ears]

    def bent(x):                                            # its highest points are bent, or all of it would have to be softer
        over = abs(x) - 0.6
        return x if over <= 0 else (0.6 + 0.38 * over / (over + 0.38)) * (1 if x > 0 else -1)
    return [[bent(s * size) for s in samples] for samples in ears]


# ---- the music: 24 bars at 96 beats a minute, one minute exactly. Both pieces have the same chords at the same time ----
BEATS = 96
NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
CHORDS = [("D2", "A2 D3 F3 A3"), ("F2", "A2 C3 F3 A3"), ("Bb1", "Bb2 D3 F3 Bb3"), ("C2", "G2 C3 E3 G3"),        # each two bars long
          ("D2", "A2 D3 F3 A3"), ("G1", "Bb2 D3 G3 Bb3"), ("Bb1", "Bb2 D3 F3 A3"), ("A1", "A2 D3 E3 A3"),
          ("D2", "A2 D3 F3 A3"), ("G1", "G2 Bb2 D3 G3"), ("A1", "A2 C#3 E3 G3"), ("D2", "A2 D3 E3 A3")]


def note(name):
    step_ = NAMES[name[0]] + name.count("#") - name.count("b") + 12 * int(name[-1])
    return 440 * two_to((step_ - 57) / 12)


class Loop:
    """What still rings at the end is heard at the beginning, so nobody hears where it starts again."""

    def __init__(self):
        self.ears = [0.0] * (60 * MUSIC_HZ), [0.0] * (60 * MUSIC_HZ)

    def add(self, beat, sound, loud=1.0, side=0.0):
        """side: -1 is only heard on the left, 1 only on the right."""
        at = int(beat * 0.625 * MUSIC_HZ + 0.5)
        for samples, much in zip(self.ears, (loud * min(1, 1 - side), loud * min(1, 1 + side))):
            n = len(samples)
            for i, s in enumerate(sound):
                samples[(at + i) % n] += s * much

    def strings(self, beat, pair, loud):
        """The two of them stand apart, so that the hall is wide."""
        self.add(beat, pair[0], loud, -0.75)
        self.add(beat, pair[1], loud, 0.75)


@lru_cache(None)
def pad(pitch, beats, bright):
    """Two slow strings, a little apart in pitch: they come and go over their whole length."""
    seconds = beats * 0.625 + 1.6
    parts = ((1, 1.0), (2, 0.4 * bright), (3, 0.22 * bright), (4, 0.1 * bright), (5, 0.06 * bright))
    a, b = tone(seconds, pitch * 0.9975, hz=MUSIC_HZ, partials=parts), tone(seconds, pitch * 1.0025, hz=MUSIC_HZ, partials=parts)
    rise, n = 1.6 * MUSIC_HZ, len(a)
    return tuple([s * min(1.0, i / rise, (n - i) / rise) for i, s in enumerate(string)] for string in (a, b))


@lru_cache(None)
def pluck(pitch, half, bright=1.0):
    parts = ((1, 1.0, 1.0), (2, 0.5 * bright, 0.6), (3, 0.25 * bright, 0.4), (4.02, 0.12 * bright, 0.25))
    layers = [fade(tone(half * 6 * short, pitch * times, hz=MUSIC_HZ), 0.004, half * short, hz=MUSIC_HZ) for times, _, short in parts]
    out = [0.0] * len(layers[0])
    for (_, loud, _), layer in zip(parts, layers):
        for i, s in enumerate(layer):
            out[i] += s * loud
    return out


def drum(start, end, half, skin, seed):
    n = half * 6
    body = fade(driven(tone(n, start, end, 2, hz=MUSIC_HZ), 2), 0.002, half, hz=MUSIC_HZ)
    slap = fade(low(noise(0.08, seed, MUSIC_HZ), 1800, 300, hz=MUSIC_HZ), 0.001, 0.01, hz=MUSIC_HZ)
    for i, s in enumerate(slap[:len(body)]):
        body[i] += s * skin
    return body


def calm():
    loop = Loop()
    for k, (root, chord) in enumerate(CHORDS):
        loop.strings(8 * k - 1, pad(note(root), 8, 1.3), 0.13)
        for name in chord.split():
            loop.strings(8 * k - 1, pad(note(name), 8, 0.5), 0.09)
    # A tune that is mostly waiting: beat, note. Somebody hums it while he walks from lamp to lamp.
    for beat, name in ((2, "A4"), (3, "D5"), (4, "F5"), (7, "E5"), (10, "C5"), (12, "A4"), (18, "F4"), (19, "Bb4"), (20, "D5"), (23, "C5"), (26, "G4"), (28, "E4"),
                       (34, "A4"), (35, "D5"), (36, "F5"), (39, "A5"), (42, "G5"), (43, "F5"), (44, "D5"), (50, "F5"), (51, "E5"), (52, "D5"), (56, "E5"), (58, "A4"),
                       (66, "D5"), (67, "E5"), (68, "F5"), (74, "D5"), (76, "Bb4"), (80, "A4"), (82, "C#5"), (84, "E5"), (88, "D5"), (92, "A4")):
        loop.add(beat, pluck(note(name), 0.5, 0.6), 0.2, -0.2)
        loop.add(beat + 0.75, pluck(note(name), 0.4, 0.3), 0.065, 0.7)               # the hall answers
    wind = low(low(noise(60, 301, MUSIC_HZ), 320, hz=MUSIC_HZ), 500, hz=MUSIC_HZ)
    wind = [s * (0.5 + 0.3 * TABLE[int(i * 4096 * 4 / len(wind)) % 4096] + 0.2 * TABLE[int(i * 4096 * 7 / len(wind)) % 4096]) for i, s in enumerate(wind)]
    n = MUSIC_HZ                                            # its last second goes over into the first one
    wind = [s if i >= n else s * i / n for i, s in enumerate(wind)]
    tail = low(low(noise(1, 302, MUSIC_HZ), 320, hz=MUSIC_HZ), 500, hz=MUSIC_HZ)
    for i in range(n):
        wind[i] += tail[i] * 0.5 * (1 - i / n) * i / n * 4
        wind[len(wind) - n + i] *= 1 - i / n
    loop.add(0, wind, 0.4, -0.9)                            # it blows from the left, and a little later from the right
    loop.add(0.8, wind, 0.4, 0.9)
    return loop.ears


def fight():
    loop = Loop()
    deep, middle, rim = drum(95, 38, 0.13, 0.7, 311), drum(150, 74, 0.07, 0.9, 312), fade(high(noise(0.07, 313, MUSIC_HZ), 2600, hz=MUSIC_HZ), 0.001, 0.009, hz=MUSIC_HZ)
    for bar in range(24):
        at, last = bar * 4, bar % 4 == 3
        for beat, loud in ((0, 1.0), (1.5, 0.7), (2.5, 0.85)) + (((3.25, 0.6), (3.5, 0.75), (3.75, 0.9)) if last else ()):
            loop.add(at + beat, deep, 0.5 * loud)
        for beat, loud in ((1, 0.9), (3, 1.0)) + (((2.75, 0.5),) if bar % 2 else ()):
            loop.add(at + beat, middle, 0.3 * loud, 0.25)
        for k in range(8):
            loop.add(at + k / 2, rim, 0.13 if k % 2 else 0.07, 0.5 if k % 2 else -0.5)
    for k, (root, chord) in enumerate(CHORDS):
        names = chord.split()
        bass = pluck(note(root) * (2 if note(root) < 60 else 1), 0.09, 1.4)
        fifth = pluck(note(root) * (2 if note(root) < 60 else 1) * 1.5, 0.07, 1.2)
        for half in range(16):                              # the engine of it: eighths, with a push before every third
            loop.add(8 * k + half / 2, fifth if half % 8 in (3, 6) else bass, 0.34 if half % 8 in (0, 3, 6) else 0.22)
        for name in names[1:]:
            loop.strings(8 * k - 0.5, pad(note(name), 8, 1.3), 0.05)
        for q, which in enumerate((0, 2, 1, 3, 2, 3, 1, 2)):                          # short strings above
            loop.add(8 * k + q * 0.75, pluck(note(names[which]) * 2, 0.06, 1.5), 0.1, -0.6 if q % 2 else 0.6)
    for beat, name, long in ((0, "D4", 6), (6, "E4", 2), (8, "F4", 6), (14, "C4", 2), (16, "D4", 6), (22, "F4", 2), (24, "E4", 8), (32, "A4", 6), (38, "G4", 2), (40, "Bb4", 6), (46, "A4", 2),
                             (48, "F4", 6), (54, "G4", 2), (56, "E4", 8), (64, "D4", 4), (68, "F4", 4), (72, "G4", 6), (78, "Bb4", 2), (80, "A4", 4), (84, "C#5", 4), (88, "D5", 7)):
        horn = tone(long * 0.625 + 0.3, note(name), hz=MUSIC_HZ, partials=((1, 1.0), (2, 0.55), (3, 0.35), (4, 0.16), (5, 0.08)))
        loop.add(beat, fade(horn, 0.07, 0.5, long * 0.4, hz=MUSIC_HZ), 0.075, -0.15)
    return loop.ears


MUSIC = {"calm": (calm, 0.3), "fight": (fight, 0.55)}


def write(path, ears, hz):
    n = len(ears)
    data = struct.pack(f"<{n * len(ears[0])}h", *(int(max(-1.0, min(1.0, s)) * 32767 + (0.5 if s >= 0 else -0.5)) for both in zip(*ears) for s in both))
    path.write_bytes(b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVEfmt " + struct.pack("<IHHIIHH", 16, 1, n, hz, hz * 2 * n, 2 * n, 16) + b"data" + struct.pack("<I", len(data)) + data)
    return len(data) + 44


def one(folder, name):
    sound, loud = {**SHORT, **MUSIC}[name]
    hz = MUSIC_HZ if name in MUSIC else HZ
    made = sound()
    ears = levelled(made if name in MUSIC else [made], loud, hz)
    size = write(folder / f"{name}.wav", ears, hz)
    return f"{name}: {size} bytes, {len(ears[0]) / hz:.2f} s, highest {max(abs(s) for samples in ears for s in samples):.2f}"
