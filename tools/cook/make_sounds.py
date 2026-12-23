"""Writes the placeholder sounds to assets/sounds/: paper, stamp and ring. Run it only to change them, the .wav files are committed.

usage: python tools/cook/make_sounds.py [output folder]
"""
import math
import random
import struct
import sys
import wave
from pathlib import Path

HZ = 48000


def noise(count, seed):
    source = random.Random(seed)
    return [source.uniform(-1, 1) for _ in range(count)]


def low_pass(samples, hertz):
    """One pole: soft, and enough for placeholders."""
    keep, last, out = math.exp(-2 * math.pi * hertz / HZ), 0.0, []
    for sample in samples:
        last = sample + (last - sample) * keep
        out.append(last)
    return out


def high_pass(samples, hertz):
    return [a - b for a, b in zip(samples, low_pass(samples, hertz))]


def paper():
    """A sheet that slides over wood: soft noise that swells and dies away, with a little flutter."""
    count = int(0.32 * HZ)
    body = low_pass(low_pass(high_pass(noise(count, 1), 700), 3200), 4500)
    out = []
    for i, sample in enumerate(body):
        t = i / count
        swell = math.sin(math.pi * t ** 0.6) ** 2
        flutter = 0.75 + 0.25 * math.sin(2 * math.pi * 23 * i / HZ + 2 * math.sin(2 * math.pi * 7 * i / HZ))
        out.append(sample * swell * flutter)
    return out, 0.16


def stamp():
    """A rubber stamp on a wooden desk: a short knock, and the desk under it."""
    count = int(0.26 * HZ)
    knock = low_pass(low_pass(noise(count, 2), 900), 1800)
    out, phase = [], 0.0
    for i in range(count):
        t = i / HZ
        phase += 2 * math.pi * (62 + 70 * math.exp(-t * 45)) / HZ
        start = min(1.0, i / 48)
        out.append(start * (math.sin(phase) * math.exp(-t * 24) + 0.35 * math.sin(2 * math.pi * 187 * t) * math.exp(-t * 48) + 1.6 * knock[i] * math.exp(-t * 95)))
    return out, 0.42


def ring():
    """An old telephone, two bursts: a clapper that hits two small bells in turn, 22 times a second."""
    count = int(1.55 * HZ)
    out = [0.0] * count
    partials = [(1.0, 1.0, 9), (2.41, 0.42, 14), (3.86, 0.16, 22)]   # of a small bell: ratio, loudness, decay
    for burst in (0.0, 0.6):
        for hit in range(9):
            start = int((burst + hit / 22) * HZ)
            pitch = (1046, 1318)[hit % 2]
            for i in range(start, min(count, start + int(0.6 * HZ))):
                t = (i - start) / HZ
                attack = min(1.0, t * 700)
                for ratio, loudness, decay in partials:
                    out[i] += attack * loudness * math.exp(-t * decay) * math.sin(2 * math.pi * pitch * ratio * t)
    fade = int(0.15 * HZ)
    for i in range(fade):
        out[count - 1 - i] *= i / fade
    return out, 0.2


def main():
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / "assets/sounds"
    folder.mkdir(parents=True, exist_ok=True)
    for make in (paper, stamp, ring):
        samples, loudest = make()
        scale = loudest * 32767 / max(abs(sample) for sample in samples)
        with wave.open(str(folder / f"{make.__name__}.wav"), "wb") as file:
            file.setnchannels(1)
            file.setsampwidth(2)
            file.setframerate(HZ)
            file.writeframes(b"".join(struct.pack("<h", round(sample * scale)) for sample in samples))
        print(f"{make.__name__}: {len(samples) / HZ:.2f} s, loudest sample {loudest:.0%}")


if __name__ == "__main__":
    main()
