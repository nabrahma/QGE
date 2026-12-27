"""Writes the sounds of the test room to tests/projects/room/assets/sounds/. Run it only to change them, the .wav files are committed.

Two pieces of music of the same length, so that one can take over from the other in the middle of a bar, and four short sounds.
usage: python tests/projects/room/make/sounds.py
"""
import math
import random
import struct
import wave
from pathlib import Path

HZ = 16000
BEAT = 0.6                                       # seconds: 100 a minute
BEATS = 8


def noise(count, seed):
    source = random.Random(seed)
    return [source.uniform(-1, 1) for _ in range(count)]


def low_pass(samples, hertz):
    keep, last, out = math.exp(-2 * math.pi * hertz / HZ), 0.0, []
    for sample in samples:
        last = sample + (last - sample) * keep
        out.append(last)
    return out


def note(steps):                                 # half tones above the A at 110 hertz
    return 110 * 2 ** (steps / 12)


class Loop:
    """What rings on after the end is heard again at the beginning, so nobody hears where it starts over."""
    def __init__(self):
        self.samples = [0.0] * round(BEATS * BEAT * HZ)

    def add(self, beat, sound):
        start = round(beat * BEAT * HZ)
        for i, sample in enumerate(sound):
            self.samples[(start + i) % len(self.samples)] += sample


def pluck(hertz, loud, seconds=1.2, bright=0.3):
    out = []
    for i in range(int(seconds * HZ)):
        t = i / HZ
        turn = 2 * math.pi * hertz * t
        out.append(loud * min(1, t * 200) * math.exp(-4 * t) * min(1, (seconds - t) * 20) * (math.sin(turn) + bright * math.sin(2 * turn) * math.exp(-6 * t) + 0.5 * bright * math.sin(3 * turn) * math.exp(-9 * t)))
    return out


def pad(hertz, loud, seconds):
    return [loud * math.sin(math.pi * i / (seconds * HZ)) ** 0.5 * (math.sin(2 * math.pi * hertz * i / HZ) + 0.4 * math.sin(2 * math.pi * hertz * 1.003 * i / HZ)) for i in range(int(seconds * HZ))]


def drum(loud):
    out, turn = [], 0.0
    for i in range(int(0.3 * HZ)):
        t = i / HZ
        turn += 2 * math.pi * (50 + 90 * math.exp(-t * 40)) / HZ
        out.append(loud * min(1, t * 500) * math.exp(-14 * t) * math.sin(turn))
    return out


def rattle(loud, seed):
    body = noise(int(0.09 * HZ), seed)
    return [loud * math.exp(-60 * i / HZ) * (a - b) for i, (a, b) in enumerate(zip(body, low_pass(body, 3000)))]


def calm(loop):
    for beat, steps in ((0, (0, 7, 12)), (4, (-4, 3, 8))):
        for step in steps:
            loop.add(beat, pad(note(step), 0.16, 4.4 * BEAT))
    for beat, step in ((0, 24), (1.5, 19), (3, 27), (4, 20), (5.5, 15), (7, 19)):
        loop.add(beat, pluck(note(step), 0.22))


def fight(loop):
    calm(loop)
    for beat in range(BEATS):
        loop.add(beat, drum(0.75))
        loop.add(beat + 0.5, rattle(0.4, beat))
        loop.add(beat + 0.75, rattle(0.2, 50 + beat))
        for half in (0, 0.5):
            loop.add(beat + half, pluck(note(0 if beat < 4 else -4), 0.4, 0.3, 0.8))
    loop.add(7.5, drum(0.6))


def swing():
    count = int(0.16 * HZ)
    body = noise(count, 3)
    return [2 * math.sin(math.pi * (i / count) ** 0.7) ** 2 * (a - b) for i, (a, b) in enumerate(zip(low_pass(body, 2600), low_pass(body, 900)))]


def hit():
    count = int(0.18 * HZ)
    return [a + b for a, b in zip((drum(0.9) + [0.0] * count)[:count], (rattle(0.9, 7) + [0.0] * count)[:count])]


def shot():
    return [math.exp(-26 * i / HZ) * min(1, i / 20) * math.sin(2 * math.pi * (900 * i / HZ - 1500 * (i / HZ) ** 2)) for i in range(int(0.16 * HZ))]


def hurt():
    out, turn = [], 0.0
    for i in range(int(0.3 * HZ)):
        t = i / HZ
        turn += 2 * math.pi * (260 - 500 * t) / HZ
        out.append(math.exp(-9 * t) * min(1, t * 300) * (math.sin(turn) + 0.5 * math.sin(2 * turn) + 0.3 * math.sin(3 * turn)))
    return out


def main():
    folder = Path(__file__).resolve().parents[1] / "assets/sounds"
    folder.mkdir(parents=True, exist_ok=True)
    for make, loudest in ((calm, 0.3), (fight, 0.45), (swing, 0.25), (hit, 0.4), (shot, 0.2), (hurt, 0.3)):
        if make in (calm, fight):
            loop = Loop()
            make(loop)
            samples = loop.samples
        else:
            samples = make()
            fade = min(len(samples), 80)
            for i in range(fade):
                samples[-1 - i] *= i / fade
        scale = loudest * 32767 / max(abs(sample) for sample in samples)
        with wave.open(str(folder / f"{make.__name__}.wav"), "wb") as file:
            file.setnchannels(1)
            file.setsampwidth(2)
            file.setframerate(HZ)
            file.writeframes(b"".join(struct.pack("<h", round(sample * scale)) for sample in samples))
        print(f"{make.__name__}: {len(samples) / HZ:.2f} s, loudest sample {loudest:.0%}")


if __name__ == "__main__":
    main()
