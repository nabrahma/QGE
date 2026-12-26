"""Every sound of samples/tallow and its two pieces of music: python samples/tallow/make/tones.py [--check]. They are sums of sines and filtered noise,
mixed here; tools of ember-hall's make/sounds.py do the arithmetic, which is the same on every computer."""
import struct
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
HERE = Path(__file__).resolve()
sys.path.append(str(HERE.parents[2] / "ember-hall/make"))
from sounds import HZ, MUSIC_HZ, Loop, band, bell, bone, driven, fade, flesh, gravel, high, levelled, loudness, low, noise, note, pad, pluck, drum, rock, struck, swell, together, tone, warm, write      # noqa: E402,F401

SOUNDS = HERE.parent.parent / "assets/sounds"


def bronze(pitch, half):
    """A church bell: a hum below, a minor third, and a strike that is gone first."""
    parts = ((0.5, 0.7, 1.5), (1, 1.0, 1.0), (1.19, 0.6, 0.8), (1.5, 0.35, 0.6), (2, 0.5, 0.5), (2.52, 0.22, 0.3), (3.01, 0.2, 0.22), (4.1, 0.14, 0.12))
    return together(*[(fade(tone(half * 5 * long, pitch * times), 0.002, half * long), loud, 0) for times, loud, long in parts], (fade(high(noise(0.05, 7), 1800), 0.0005, 0.006), 0.5, 0))


def swing(): return swell(band(noise(0.17, 11), (900, 3000, 1900, 700), 2.4), 0.4)
def clink(): return struck((1650, 2760, 4310, 6100), 0.07, 13, 0.7)
def hop(): return together((swell(band(noise(0.13, 15), (400, 1100, 800), 1.6), 0.35), 1, 0), (fade(tone(0.1, 210, 340), 0.004, 0.02), 0.25, 0))
def land(): return together((fade(low(noise(0.1, 17), 800, 220), 0.001, 0.016), 1.8, 0), (fade(tone(0.12, 130, 70, 2), 0.001, 0.024), 0.8, 0))
def draught(): return swell(band(noise(0.34, 19), (500, 1700, 2600, 900), 1.5), 0.3)
def hurt(): return together((flesh(21), 1, 0), (fade(tone(0.5, note("Eb4")), 0.003, 0.07), 0.35, 0), (fade(tone(0.5, note("D4")), 0.003, 0.09), 0.35, 0.01), (fade(high(noise(0.4, 23), 3000), 0.004, 0.06), 0.2, 0.02))
def out(): return together((swell(low(noise(1.0, 25), 2600, 200), 0.12), 1.2, 0), *[(warm(note(n), 2.2, 0.03, 0.4), 0.3, 0.12 + 0.16 * k) for k, n in enumerate(("D4", "Bb3", "F3", "D3"))])
def hit(): return together((bone(27), 1, 0), (flesh(29), 0.7, 0))
def burst(): return together((fade(low(noise(0.4, 31), 2400, 200), 0.001, 0.05), 1.6, 0), (gravel(0.6, 26, 1500, 33), 0.7, 0.02), (fade(tone(0.3, 150, 48, 2), 0.001, 0.05), 0.9, 0))
def chirr(): return swell(together(*[(fade(band(noise(0.03, 35 + k), (2300 + 60 * k,) * 2, 7), 0.002, 0.007), 1, 0.027 * k) for k in range(11)]), 0.75)
def spit(): return together((fade(driven(tone(0.18, 380, 120, 2), 1.6), 0.001, 0.03), 0.9, 0), (fade(low(noise(0.12, 47), 1800, 500), 0.001, 0.016), 0.9, 0))
def splash(): return together((fade(band(noise(0.25, 49), (1800, 700, 400), 1.5), 0.002, 0.035), 1.2, 0), (fade(tone(0.1, 420, 900), 0.002, 0.016), 0.5, 0.03), (fade(tone(0.08, 610, 1200), 0.002, 0.012), 0.35, 0.09))
def rest(): return together(*[(warm(note(n), 2.4, 0.12, 0.35), 0.3, 0.1 * k) for k, n in enumerate(("D3", "A3", "D4", "F4"))], (bell(note("A5"), 0.25, 0.01), 0.18, 0.5))
def gift(): return together(*[(bell(note(n), 0.35, 0.006), 0.5, 0.11 * k) for k, n in enumerate(("D4", "F4", "A4", "E5", "A5"))], (warm(note("D3"), 2.6, 0.1, 0.4), 0.4, 0), (swell(high(noise(1.0, 51), 3000), 0.4), 0.07, 0))
def light(): return together((swell(low(noise(0.35, 53), 400, 2600), 0.25), 1, 0), (bell(note("D5"), 0.12, 0.01), 0.3, 0.05))
def stone(): return rock(55)


def gate():
    iron = [(struck((230 + 9 * k, 610, 1130), 0.03, 57 + k), 0.6, 0.09 * k) for k in range(11)]
    return together(*iron, (swell(low(noise(1.1, 69), 400), 0.6), 1.5, 0))


def creak():
    wood = tone(0.5, 95, 150, partials=tuple((k, 1 / k) for k in range(1, 9)))
    return swell(band([s * (1 if int(i * 38 / HZ) % 2 else 0.2) for i, s in enumerate(wood)], (420, 760, 980), 3), 0.7)


def slam(): return together((fade(driven(tone(1.0, 98, 30, 2), 3), 0.001, 0.15), 1, 0), (fade(low(noise(0.6, 71), 1700, 120), 0.001, 0.05), 2, 0), (gravel(0.9, 34, 1500, 73), 0.5, 0.04))
def great(): return bronze(note("D3"), 0.9)


SHORT = {"swing": (swing, 0.22), "clink": (clink, 0.3), "hop": (hop, 0.16), "land": (land, 0.24), "draught": (draught, 0.26), "hurt": (hurt, 0.62), "out": (out, 0.6), "hit": (hit, 0.42), "burst": (burst, 0.46),
         "chirr": (chirr, 0.26), "spit": (spit, 0.34), "splash": (splash, 0.26), "rest": (rest, 0.4), "gift": (gift, 0.48), "light": (light, 0.2), "stone": (stone, 0.44), "gate": (gate, 0.44), "creak": (creak, 0.42),
         "slam": (slam, 0.85), "bell": (great, 0.8)}

# ---- two pieces, a minute each: 24 bars in D minor. One is water and far bells, the other is the fight ----
CHORDS = (("D2", "A2 D3 F3"), ("Bb1", "Bb2 D3 F3"), ("F2", "A2 C3 F3"), ("C2", "G2 C3 E3"), ("G1", "Bb2 D3 G3"), ("Bb1", "Bb2 D3 A3"), ("Eb2", "Bb2 Eb3 G3"), ("A1", "A2 C#3 E3"),
          ("D2", "A2 D3 F3"), ("F2", "A2 C3 F3"), ("G1", "Bb2 D3 G3"), ("A1", "A2 D3 E3"))


def drips():
    loop = Loop()
    for k, (root, chord) in enumerate(CHORDS):
        loop.strings(8 * k - 1, pad(note(root), 8, 0.9), 0.12)
        for name in chord.split():
            loop.strings(8 * k - 1, pad(note(name), 8, 0.35), 0.085)
        notes = chord.split()
        for q, which in enumerate((0, 1, 2, 1, 2, 0)):      # water that falls into the crypt, each drop somewhere else
            beat = 8 * k + q * 1.25 + (0.25 if q % 3 == 1 else 0)
            drop, side = pluck(note(notes[which]) * 4, 0.16, 0.3), (-0.6, 0.5, -0.1, 0.7, -0.4, 0.2)[q]
            loop.add(beat, drop, 0.1, side)
            loop.add(beat + 0.6, drop, 0.045, -side)
            loop.add(beat + 1.2, drop, 0.02, side)
    for beat, name in ((4, "D5"), (6, "F5"), (7, "E5"), (12, "D5"), (20, "A4"), (22, "C5"), (23, "D5"), (28, "G4"), (36, "Bb4"), (38, "D5"), (39, "C5"), (44, "A4"), (52, "G4"), (54, "Bb4"), (60, "E4"),
                       (68, "A4"), (70, "D5"), (71, "E5"), (72, "F5"), (76, "C5"), (84, "Bb4"), (86, "A4"), (88, "E5"), (92, "D5")):
        loop.add(beat, pluck(note(name), 0.7, 0.35), 0.17, 0.15)
        loop.add(beat + 0.75, pluck(note(name), 0.5, 0.2), 0.05, -0.7)
    return loop.ears


def toll():
    loop = Loop()
    deep, skin, rim = drum(90, 36, 0.14, 0.7, 81), drum(170, 82, 0.06, 0.9, 83), fade(high(noise(0.06, 85, MUSIC_HZ), 2800, hz=MUSIC_HZ), 0.001, 0.008, hz=MUSIC_HZ)
    for bar in range(24):
        at = 4 * bar
        for beat, loud in ((0, 1.0), (0.75, 0.6), (2, 0.9), (2.75, 0.6)) + (((3.5, 0.8), (3.75, 0.9)) if bar % 4 == 3 else ()):
            loop.add(at + beat, deep, 0.5 * loud)
        for beat in (1, 3) + ((2.5,) if bar % 2 else ()):
            loop.add(at + beat, skin, 0.28, 0.2)
        for k in range(12):
            loop.add(at + k / 3, rim, 0.12 if k % 3 == 0 else 0.06, 0.5 if k % 2 else -0.5)
    for k, (root, chord) in enumerate(CHORDS):
        names, base = chord.split(), note(root) * (2 if note(root) < 60 else 1)
        for third in range(24):
            loop.add(8 * k + third / 3, pluck(base * (1.5 if third % 6 == 5 else 1), 0.08, 1.4), 0.3 if third % 3 == 0 else 0.17)
        for name in names:
            loop.strings(8 * k - 0.5, pad(note(name), 8, 1.2), 0.05)
        for half in range(2):                               # his bell, on every bar
            for times, loud, long in ((1, 1.0, 0.7), (1.19, 0.5, 0.5), (2, 0.4, 0.35), (2.52, 0.2, 0.2)):
                loop.add(8 * k + 4 * half, pluck(note("D3") * times, long, 0.2), 0.13 * loud, -0.3)
        for q, which in enumerate((0, 1, 2, 1, 0, 2, 1, 2, 0, 1, 2, 2)):
            loop.add(8 * k + q * 2 / 3, pluck(note(names[which]) * 4, 0.05, 1.4), 0.07, -0.6 if q % 2 else 0.6)
    for beat, name, long in ((0, "D4", 4), (4, "A4", 4), (8, "Bb4", 6), (14, "A4", 2), (16, "F4", 4), (20, "C5", 4), (24, "E4", 8), (32, "G4", 4), (36, "D5", 4), (40, "D5", 6), (46, "C5", 2), (48, "Bb4", 4),
                             (52, "G4", 4), (56, "C#5", 8), (64, "D5", 4), (68, "F5", 4), (72, "C5", 8), (80, "Bb4", 4), (84, "D5", 4), (88, "E5", 7)):
        horn = tone(long * 0.625 + 0.3, note(name), hz=MUSIC_HZ, partials=((1, 1.0), (2, 0.5), (3, 0.35), (4, 0.16), (5, 0.08)))
        loop.add(beat, fade(horn, 0.06, 0.4, long * 0.4, hz=MUSIC_HZ), 0.07, 0.1)
    return loop.ears


MUSIC = {"drips": (drips, 0.28), "toll": (toll, 0.5)}


def one(folder, name):
    made, loud = {**SHORT, **MUSIC}[name]
    hz = MUSIC_HZ if name in MUSIC else HZ
    ears = levelled(made() if name in MUSIC else [made()], loud, hz)
    write(folder / f"{name}.wav", ears, hz)
    return f"{name}: {len(ears[0]) / hz:.2f} s"


def differs(folder, name):
    one(folder, name)
    old = SOUNDS / f"{name}.wav"
    return [] if old.is_file() and old.read_bytes() == (folder / f"{name}.wav").read_bytes() else [f"assets/sounds/{name}.wav is not what tones.py makes: run it"]


def main(names):
    every = [*SHORT, *MUSIC]
    with ProcessPoolExecutor() as pool:
        if names == ["--check"]:
            import tempfile
            with tempfile.TemporaryDirectory() as made:
                wrong = [line for lines in pool.map(differs, [Path(made)] * len(every), every) for line in lines]
            print("\n".join(wrong) or "the sounds are up to date")
            return 1 if wrong else 0
        SOUNDS.mkdir(parents=True, exist_ok=True)
        names = names or every
        print("\n".join(pool.map(one, [SOUNDS] * len(names), names)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
