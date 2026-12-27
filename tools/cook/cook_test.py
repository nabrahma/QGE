"""Tests the cook tool with small made-up files. ./check cook_twice runs it.

usage: python cook_test.py <program> [<its first arguments>...]
"""
import json
import math
import random
import struct
import subprocess
import sys
import tempfile
import zlib
from fractions import Fraction
from math import floor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent / "check"))
import make_test_model  # noqa: E402
import model_reference  # noqa: E402

COOK = sys.argv[1:]
CORPUS = Path(__file__).resolve().parent.parent.parent / "tests/corpus/cook"


def cook(source, output, code=0):
    done = subprocess.run([*COOK, str(source), str(output)], capture_output=True, text=True, encoding="utf-8")
    assert done.returncode == code, f"exit code {done.returncode}, expected {code}:\n{done.stdout}{done.stderr}"
    return done.stdout


def png(width, height, pixels, channels):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    row = width * channels
    rows = b"".join(b"\0" + pixels[i:i + row] for i in range(0, len(pixels), row))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, {3: 2, 4: 6}[channels], 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def wav(rate, channels, frames, extensible=False):
    data = b"".join(struct.pack("<h", sample) for frame in frames for sample in frame)
    head = struct.pack("<HHIIHH", 0xFFFE if extensible else 1, channels, rate, rate * channels * 2, channels * 2, 16)
    if extensible:
        head += struct.pack("<HHI", 22, 16, 0) + struct.pack("<H", 1) + b"\0\0\0\0\x10\0\x80\0\0\xaa\0\x38\x9b\x71"
    chunks = b"fmt " + struct.pack("<I", len(head)) + head + b"LIST" + struct.pack("<I", 3) + b"odd\0" + b"data" + struct.pack("<I", len(data)) + data
    return b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks


def resample(rate, channels, frames):
    """The slow reference for sound.cpp, with exact fractions. Two channels stay apart, more are put together."""
    if channels == 2:
        both = [resample(rate, 1, [frame[ear:ear + 1] for frame in frames]) for ear in range(2)]
        return [value for pair in zip(*both) for value in pair]
    mono = [Fraction(sum(frame), channels) for frame in frames]
    last = len(mono) - 1
    out = []
    for i in range(max(1, (len(mono) * 48000 + rate // 2) // rate)):
        start = Fraction(i * rate, 48000)
        if rate <= 48000:
            whole = floor(start)
            value = mono[min(whole, last)] * (1 - (start - whole)) + mono[min(whole + 1, last)] * (start - whole)
        else:
            end, value = start + Fraction(rate, 48000), Fraction(0)
            for k in range(floor(start), floor(end) + 1):
                value += max(Fraction(0), min(end, k + 1) - max(start, k)) * mono[min(k, last)]
            value /= end - start
        out.append(floor(value + Fraction(1, 2)) if value >= 0 else -floor(-value + Fraction(1, 2)))
    return out


def unpacked(data, count, channels):
    """The slow reference for src/base/qoa.c, from the specification of the Quite OK Audio format: the samples of a file."""
    assert data[:8] == b"qoaf" + struct.pack(">I", count)
    sizes = [floor((s + 1) ** 2.75 + 0.5) for s in range(16)]
    factors = [Fraction(3, 4), Fraction(-3, 4), Fraction(5, 2), Fraction(-5, 2), Fraction(9, 2), Fraction(-9, 2), Fraction(7), Fraction(-7)]
    nearest = [[floor(f * s + Fraction(1, 2)) if f > 0 else -floor(-f * s + Fraction(1, 2)) for f in factors] for s in sizes]
    out, at = [[] for _ in range(channels)], 8
    while at < len(data):
        kind, rate, here, whole = data[at], int.from_bytes(data[at + 1:at + 4], "big"), *struct.unpack_from(">HH", data, at + 4)
        assert (kind, rate) == (channels, 48000) and whole <= len(data) - at
        state = [(list(struct.unpack_from(">4h", data, at + 8 + 16 * c)), list(struct.unpack_from(">4h", data, at + 16 + 16 * c))) for c in range(channels)]
        for n in range((here + 19) // 20 * channels):
            bits, (past, weight) = int.from_bytes(data[at + 8 + 16 * channels + 8 * n:][:8], "big"), state[n % channels]
            for i in range(20):
                step = nearest[bits >> 60][bits >> (57 - 3 * i) & 7]
                sample = max(-32768, min(32767, (sum(p * w for p, w in zip(past, weight)) >> 13) + step))
                weight[:] = [w + (-(step >> 4) if p < 0 else step >> 4) for p, w in zip(past, weight)]
                past[:] = past[1:] + [sample]
                out[n % channels].append(sample)
        at += whole
    return [channel[:count] for channel in out]


def parts(blob):
    """Header fields, CPU part, GPU part."""
    magic, kind, version, total, _, cpu, gpu_at, gpu, pad = struct.unpack_from("<IIIIQIIII", blob)
    assert (magic, version, total, pad) == (0x42454751, 4, len(blob), 0) and gpu_at == (40 + cpu + 15) // 16 * 16 and gpu_at + gpu == total
    return kind, blob[40:40 + cpu], blob[gpu_at:]


def opened(data, w, h):
    """The texels of one level of BC7, for the two modes that cook writes. The parts of mode 1 are the format's own table, one bit a texel."""
    table = bytes.fromhex("CCCC8888EEEEECC8C880FEECFEC8EC80C800FFECFE80E800FFE8FF00FFF0F000F710008E710008CE008C731031008CCE088C31106666366C17E80FF0718E399C"
                          "AAAAF0F05A5A33CC3C3C55AA9696A55A73CE13C8324C3BDC6996C33C99660660027204E44E402720C936936C39C6639C93369CC6817EE718CCF00FCC7744EE22")
    last = [15] * 17 + [2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2, 15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15]
    across, out = (w + 3) // 4, bytearray(w * h * 4)
    for n in range(across * ((h + 3) // 4)):
        bits, at = int.from_bytes(data[n * 16:n * 16 + 16], "little"), 0

        def take(count):
            nonlocal at
            at += count
            return bits >> (at - count) & (1 << count) - 1

        if bits & 1:
            raise AssertionError("mode 0")
        if bits & 2:
            take(2)
            part = take(6)
            ends = [[take(6) for _ in range(4)] for _ in range(3)]
            ones = [take(1), take(1)]
            lines = [[[(e := (ends[c][2 * k + side] << 1 | ones[k]) << 1) | e >> 7 for c in range(3)] + [255] for side in (0, 1)] for k in (0, 1)]
            of = [table[2 * part] << 8 | table[2 * part + 1]] * 16
            short, count, weights = (0, last[part]), 3, (0, 9, 18, 27, 37, 46, 55, 64)
        else:
            assert take(7) == 64, "neither mode 1 nor 6"
            ends = [[take(7), take(7)] for _ in range(4)]
            ones = [take(1), take(1)]
            lines = [[[ends[c][side] << 1 | ones[side] for c in range(4)] for side in (0, 1)]]
            of, short, count, weights = [0] * 16, (0,), 4, (0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64)
        for t in range(16):
            weight = weights[take(count - (t in short))]
            x, y = n % across * 4 + t % 4, n // across * 4 + t // 4
            if x < w and y < h:
                a, b = lines[of[t] >> t & 1]
                out[(y * w + x) * 4:(y * w + x) * 4 + 4] = bytes((i * (64 - weight) + j * weight + 32) >> 6 for i, j in zip(a, b))
        assert at == 128
    return bytes(out)


def noise_of(one, other):
    return sum((a - b) ** 2 for a, b in zip(one, other)) / len(one)


def light(byte):
    v = byte / 255
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def shown(value):
    return round((value * 12.92 if value <= 0.0031308 else 1.055 * value ** (1 / 2.4) - 0.055) * 255)


def try_packing(folder):
    """What is large and painted lies in the blob twice: exact for papers, packed for the 3D room."""
    source, output = folder / "packing in", folder / "packing out"
    (source / "images").mkdir(parents=True)
    w, h, noisy = 150, 131, random.Random(5)

    def painted(x, y):                                     # soft colours, and the ink lines of a drawing across them
        ink = abs((x * 3 + y * 2) % 47 - 20) < 3 or (x - 90) ** 2 + (y - 60) ** 2 in range(1500, 1800)
        return (24, 18, 30) if ink else (60 + x, 200 - y, 90 + (x + y) // 4)

    solid = b"".join(bytes((*painted(x, y), 255)) for y in range(h) for x in range(w))
    soft = b"".join(bytes((240, 120 + x // 2, 40, max(0, 255 - (x - 75) ** 2 // 24 - (y - 65) ** 2 // 20))) for y in range(h) for x in range(w))
    for name, pixels, size in (("painted", solid, (w, h)), ("smoke", soft, (w, h)), ("noise", noisy.randbytes(w * h * 4), (w, h)), ("small", solid[:100 * 100 * 4], (100, 100))):
        (source / f"images/{name}.png").write_bytes(png(*size, pixels, 4))
    cook(source, output)
    told = []
    for name, pixels in (("painted", solid), ("smoke", soft)):
        _, cpu, gpu = parts((output / f"images/{name}.blob").read_bytes())
        assert cpu == struct.pack("<5I", w, h, 1, 1, 1) and gpu[:len(pixels)] == pixels and len(gpu) == len(pixels) + model_reference.packed_bytes(w, h), name
        lights = [[light(pixels[i + c]) * pixels[i + 3] / 255 for c in range(3)] + [pixels[i + 3]] for i in range(0, len(pixels), 4)]
        at = len(pixels)
        for number, (a, b) in enumerate(model_reference.packed_sizes(w, h)):
            if number:
                lights = [[sum(lights[min(2 * y + j, high - 1) * wide + min(2 * x + i, wide - 1)][c] for j in (0, 1) for i in (0, 1)) / 4 for c in range(4)] for y in range(b) for x in range(a)]
            wide, high = a, b
            wanted = bytes(v for texel in lights for v in (*(shown(c) for c in texel[:3]), round(texel[3])))
            lost = noise_of(opened(gpu[at:], a, b), wanted)
            assert lost < (4 if number == 0 else 24 if min(a, b) > 8 else 99), (name, a, b, lost)
            if number == 0:
                told.append(f"{name} {10 * math.log10(65025 / lost):.0f} dB")
            at += (a + 3) // 4 * ((b + 3) // 4) * 16
        assert at == len(gpu)
    for name in ("noise", "small"):
        _, cpu, gpu = parts((output / f"images/{name}.blob").read_bytes())
        assert struct.unpack("<5I", cpu)[4] == 0 and len(gpu) == struct.unpack("<5I", cpu)[0] * struct.unpack("<5I", cpu)[1] * 4, name
    print("  large painted pictures are packed as well, " + ", ".join(told) + "; what would suffer stays exact")


def ogg_page(packet, flags=0, serial=1):
    """One page of an Ogg file with one packet and a right checksum."""
    table = bytes([255] * (len(packet) // 255) + [len(packet) % 255])
    page = b"OggS" + struct.pack("<BBqIII", 0, flags, 0, serial, 0, 0) + bytes([len(table)]) + table + packet
    crc = 0
    for byte in page:
        crc ^= byte << 24
        for _ in range(8):
            crc = (crc << 1 ^ (0x04C11DB7 if crc >> 31 else 0)) & 0xFFFFFFFF
    return page[:22] + struct.pack("<I", crc) + page[26:]


def try_pictures(folder):
    """Sheets, JPEG, endings in capitals, and what does not belong into the folder."""
    source, output = folder / "pictures in", folder / "a project/.qge/cooked"   # made with everything above it
    (source / "images/old").mkdir(parents=True)
    pixels = random.Random(2).randbytes(24 * 8 * 4)
    images = {"hero@6x2.png": ("hero", 6, 2), "plain.PNG": ("plain", 1, 1), "at@home.png": ("at@home", 1, 1), "\u00fcber \u65e5@24x8.png": ("\u00fcber \u65e5", 24, 8)}
    for file in images:
        (source / "images" / file).write_bytes(png(24, 8, pixels, 4))
    (source / "images/slope.JPeG").write_bytes((CORPUS / "slope.jpg").read_bytes())
    for file, data in {"odd@5x1.png": png(24, 8, pixels, 4), "hero@9x9.jpg": b"any", "hero.psd": b"any", "notes.txt": b"any", ".hidden": b"any"}.items():
        (source / "images" / file).write_bytes(data)
    (source / "images/big@4X2.png").write_bytes(png(24, 8, pixels, 4))
    photo = (CORPUS / "slope.jpg").read_bytes()            # as a telephone writes it: the orientation is 6 of 1 to 8
    for order, head in (("<", b"II"), (">", b"MM")):
        for name, turn in (("upright", 6), ("fine", 1)):
            exif = b"Exif\0\0" + head + struct.pack(order + "HI", 42, 8) + struct.pack(order + "HHHIHHHHIHHI", 2, 0x10F, 3, 1, 9, 0, 0x112, 3, 1, turn, 0, 0)
            (source / f"images/{name}{ord(order)}.jpg").write_bytes(photo[:2] + b"\xff\xe1" + struct.pack(">H", len(exif) + 2) + exif + photo[2:])
    report = cook(source, output, code=1)
    for name, columns, rows in images.values():
        kind, cpu, gpu = parts((output / f"images/{name}.blob").read_bytes())
        assert kind == 2 and cpu == struct.pack("<5I", 24, 8, columns, rows, 0) and gpu == pixels, name
    _, cpu, gpu = parts((output / "images/slope.blob").read_bytes())
    assert cpu == struct.pack("<5I", 24, 16, 1, 1, 0)
    worst = max(abs(gpu[(y * 24 + x) * 4 + c] - (x * 10, y * 15, 128)[c]) for y in range(16) for x in range(24) for c in range(3))
    assert worst < 24, worst                               # JPEG is close, not equal
    lines = report.splitlines()
    assert "ERROR images/odd@5x1.png: is 24 by 8 pixels, which cannot be cut into 5 by 1 pictures of the same size" in lines, report
    assert "ERROR images/hero@9x9.jpg: has the same name as hero@6x2.png, only that one is used" in lines, report
    assert any(line.startswith("WARNING images/hero.psd: is not used") for line in lines) and any(line.startswith("WARNING images/old/:") for line in lines), report
    assert "notes" not in report and "hidden" not in report, report
    assert 'WARNING images/big@4X2.png: is called "big@4X2" in the game, for "@4X2" is no grid. A sheet of 4 pictures beside each other in 2 rows is big@4x2.png' in lines, report
    assert "at@home" not in report.replace("cooked images/at@home", ""), report
    assert [line for line in lines if "lies on its side" in line] == [f"WARNING images/upright{n}.jpg: lies on its side: the camera only noted how to turn it. Open it, turn it and save it" for n in (60, 62)], report
    # Another grid, the same file: the name alone changes what comes out.
    (source / "images/hero@6x2.png").rename(source / "images/hero@3x4.png")
    (source / "images/odd@5x1.png").unlink()
    (source / "images/hero@9x9.jpg").unlink()
    assert "cooked 1, reused 9" in cook(source, output)
    assert parts((output / "images/hero.blob").read_bytes())[1] == struct.pack("<5I", 24, 8, 3, 4, 0)
    print("  sheets, JPEG and strange names, into a project folder")

    # Windows writes Hero.blob and hero.blob into the same file, so they are one name everywhere.
    source, output = folder / "case in", folder / "case out"
    (source / "images").mkdir(parents=True)
    red, green = png(1, 1, b"\xff\0\0\xff", 4), png(1, 1, b"\0\xff\0\xff", 4)
    pairs = {"Hero.png": "hero@1x1.png", "\u00dcber.png": "\u00fcber@1x1.png", "\u0416\u0410.png": "\u0436\u0430@1x1.png", "\u0141.png": "\u0142@1x1.png", "same.png": "same@1x1.png"}
    for one, other in pairs.items():
        (source / "images" / one).write_bytes(red)
        (source / "images" / other).write_bytes(green)
    lines = cook(source, output, code=1).splitlines()
    for one, other in pairs.items():
        first, second = sorted((one, other), key=lambda name: name.encode())
        assert f"ERROR images/{second}: has the same name as {first}, only that one is used" in lines, (one, lines)
        used = parts((output / f"images/{first.split('.')[0].split('@')[0]}.blob").read_bytes())[2]
        assert used == (b"\xff\0\0\xff" if first == one else b"\0\xff\0\xff"), first
    for other in pairs.values():
        (source / "images" / other).unlink()
    (source / "images/Hero.png").rename(source / "images/hero.png")     # only the case changes
    cook(source, output)
    assert "hero.blob" in [path.name for path in (output / "images").iterdir()] and len(list((output / "images").iterdir())) == len(pairs)
    print("  names that differ in upper and lower case only are the same name")


def try_sounds(folder):
    source, output = folder / "ogg in", folder / "ogg out"
    (source / "sounds").mkdir(parents=True)
    tone = (CORPUS / "tone.ogg").read_bytes()
    (source / "sounds/tone.ogg").write_bytes(tone)
    cook(source, output)
    kind, cpu, gpu = parts((output / "sounds/tone.blob").read_bytes())
    frames, hz, channels, packed = struct.unpack("<IIII", cpu)
    assert kind == 3 and (hz, channels, packed) == (48000, 2, 0) and abs(frames - 12000) <= 1, frames      # a quarter of a second
    samples = struct.unpack(f"<{2 * frames}h", gpu)
    # 440 Hz, half as loud as possible on the left and a quarter on the right.
    off = max(abs(samples[2 * i + ear] - 32768 * loud * math.sin(2 * math.pi * 440 * i / 48000)) for ear, loud in ((0, 0.5), (1, 0.25)) for i in range(480, frames - 480))
    assert off < 32768 * 0.02, off
    # What is longer than ten seconds is packed. The same in both channels is one channel.
    long = [(int(9000 * math.sin(i / 21)), int(7000 * math.sin(i / 33))) for i in range(81000)]           # ten seconds and an eighth
    (source / "sounds/long.wav").write_bytes(wav(8000, 2, long))
    (source / "sounds/twice.wav").write_bytes(wav(48000, 2, [(5, 5), (-7, -7)]))
    (source / "sounds/tone.ogg").unlink()
    cook(source, output)
    kind, cpu, gpu = parts((output / "sounds/long.blob").read_bytes())
    count = len(long) * 6
    assert struct.unpack("<IIII", cpu) == (count, 48000, 2, 1) and len(gpu) < count * 4 / 4.9
    wanted = resample(8000, 2, long[:8000])[:2 * 40000]    # the first seconds are enough: exact fractions take their time
    both = unpacked(gpu[:8] + gpu[8:8 + 8 * (8 + 32 + 16 * 256)], count, 2)
    noise = sum((both[i % 2][i // 2] - v) ** 2 for i, v in enumerate(wanted)) / len(wanted)
    assert noise < 60 ** 2, noise                          # 43 decibels below this music
    kind, cpu, gpu = parts((output / "sounds/twice.blob").read_bytes())
    assert struct.unpack("<IIII", cpu) == (2, 48000, 1, 0) and struct.unpack("<2h", gpu) == (5, -7)
    (source / "sounds/long.wav").unlink()
    (source / "sounds/twice.wav").unlink()
    print(f"  music is packed to a fifth and read by the specification, {math.sqrt(noise):.0f} steps of 32,768 beside what went in")
    bad = {"is an Opus sound": (CORPUS / "opus.ogg").read_bytes(), "is not an Ogg file": b"RIFF and more", "is cut off": tone[:-1], "is damaged": tone[:3000] + b"?" + tone[3001:],
           "more than one stream": tone + ogg_page(b"\x01vorbis", 2, 7), "is not an Ogg Vorbis sound": ogg_page(b"\x80theora", 2), "kind of Vorbis": ogg_page(b"\x01vorbis and nothing else", 6)}
    for why, data in bad.items():
        (source / "sounds/tone.ogg").write_bytes(data)
        report = cook(source, output, code=1)
        assert "ERROR sounds/tone.ogg: " in report and why in report, (why, report)
    print(f"  Ogg Vorbis: a tone within {off / 327.68:.1f}% of its formula, and seven bad files with their reasons")


def changed(glb, change):
    """The same .glb after change(its description)."""
    length, = struct.unpack_from("<I", glb, 12)
    j = json.loads(glb[20:20 + length])
    change(j)
    raw = json.dumps(j).encode()
    raw += b" " * (-len(raw) % 4)
    rest = glb[20 + length:]
    return struct.pack("<4sII", b"glTF", 2, 20 + len(raw) + len(rest)) + struct.pack("<I4s", len(raw), b"JSON") + raw + rest


def try_shapes(folder):
    """What stands mirrored, stretched, tiny or hidden in the scene has to look the same at rest and in every animation."""
    source, output = folder / "shapes in", folder / "shapes out"
    (source / "models").mkdir(parents=True)
    glb = make_test_model.make()
    figure, spine, arm, hand, holder, wheel = 0, 2, 3, 4, 8, 9

    def scaled(node, *scale):
        return lambda j: j["nodes"][node].update(scale=scale)

    def grow_the_wheel(j):                                 # the hand grows in Strike, by keys without a mirror. Now the wheel does
        j["nodes"][wheel].update(scale=(-1, 1, 1))
        j["animations"][1]["channels"][1]["target"]["node"] = wheel

    def show_the_wheel(j):
        grow_the_wheel(j)
        j["nodes"][wheel].update(scale=(0, 0, 0))

    def stretch_the_wheel(j):                              # by the keys that moved the figure
        j["animations"][1]["channels"][2]["target"] = {"node": wheel, "path": "scale"}

    exact = {
        "mirrored wheel": scaled(wheel, -0.5, 0.5, 0.5), "stretched wheel": scaled(wheel, 0.5, 0.2, -0.7), "wheel below a mirror": scaled(holder, 2, -2, 2),
        "mirrored armature": scaled(figure, -0.5, 0.5, 0.5), "inside out": scaled(figure, -0.5, -0.5, -0.5), "tiny armature": scaled(figure, 0.005, 0.005, 0.005),
        "mirrored bone": scaled(arm, 1, 1, -1), "stretched bone": scaled(arm, 1, 2, 1), "hidden hand": scaled(hand, 0, 0, 0),
        "wheel that appears": show_the_wheel,
    }
    named = {
        "Walk: arm.L turns below something that is stretched": scaled(spine, 1, 2, 1), "Strike: mirrors wheel": grow_the_wheel, "Strike: stretches wheel": stretch_the_wheel,
    }
    everything = {**exact, **{f"odd {i}": change for i, change in enumerate(named.values())}}
    for name, change in everything.items():
        (source / f"models/{name}.glb").write_bytes(changed(glb, change))
    report = cook(source, output)
    worst = 0
    for name, change in exact.items():
        assert f"models/{name}.glb" not in report, (name, report)
        moments, far, bent = model_reference.check(changed(glb, change), (output / f"models/{name}.blob").read_bytes())
        assert moments == 11 and far < 0.001 and bent < 0.01, (name, moments, far, bent)
        worst = max(worst, far)
    for i, why in enumerate(named):
        assert f"WARNING models/odd {i}.glb: {why}" in report, (why, report)
    for name in everything:
        scales = {s for joint in model_reference.Blob((output / f"models/{name}.blob").read_bytes()).joints for s in joint["scale"]}
        assert scales <= {0, 1}, (name, scales)
    print(f"  {len(exact)} mirrored, stretched, tiny and hidden things: at most {worst * 1000:.2f} mm away, at rest and while they move. {len(named)} more with a warning")


def try_names(folder):
    """Names arrive as they stand in Blender, whatever the exporter made of them, and are cut between letters."""
    source, output = folder / "names in", folder / "names out"
    (source / "models").mkdir(parents=True)
    glb = make_test_model.make()

    def rename(j):
        j["animations"][0]["name"], j["animations"][1]["name"] = "n" * 40 + "a", "n" * 40 + "b"
        for node, name in enumerate(("L\u00e4ufer \u65e5\u672c \U0001f600", "a\"b\\\\c/d\n\te\0", "\u00e4" * 20, "x" + "\U0001f600" * 9, "\ud800 alone")):
            j["nodes"][node]["name"] = name
        for material, name in enumerate(("Haut", "Haut")):
            j["materials"][material]["name"] = name

    escaped = changed(glb, rename)                         # json.dumps writes \u00e4, as Blender does not but others do
    (source / "models/escaped.glb").write_bytes(escaped)
    raw = changed(glb, lambda j: j["nodes"][1].update(name="Kn@chel @@ @@@"))
    (source / "models/raw.glb").write_bytes(raw.replace(b"Kn@chel @@ @@@", b"Kn\xffchel \xc3\xa4 \xed\xa0\x80"))   # one letter, and two that are none
    lines = cook(source, output).splitlines()
    blob = model_reference.Blob((output / "models/escaped.blob").read_bytes())
    assert [c["name"] for c in blob.clips] == ["n" * 31] * 2
    names = [j["name"] for j in blob.joints]
    for name in ("L\u00e4ufer \u65e5\u672c \U0001f600", "a\"b\\\\c/d  e ", "\u00e4" * 15, "x" + "\U0001f600" * 7, "? alone"):
        assert name in names, (name, names)
    assert "Kn?chel \u00e4 ???" in [j["name"] for j in model_reference.Blob((output / "models/raw.blob").read_bytes()).joints]
    for line in ("two clips are called \"" + "n" * 31 + "\" after cutting, only the first can be found by its name", "two materials are called \"Haut\", only the first can be found by its name",
                 "the name \"" + "\u00e4" * 20 + "\" is cut to \"" + "\u00e4" * 15 + "\", 31 bytes are the most"):
        assert "WARNING models/escaped.glb: " + line in lines, (line, lines)
    print("  names with letters of every length, cut between letters, and a warning when two become one")


def try_models(folder):
    source, output = folder / "models in", folder / "models out"
    (source / "models").mkdir(parents=True)
    glb = make_test_model.make()
    assert glb == make_test_model.make()
    (source / "models/robot.glb").write_bytes(glb)
    report = cook(source, output)
    assert "WARNING" not in report, report
    data = (output / "models/robot.blob").read_bytes()
    moments, far, bent = model_reference.check(glb, data)
    assert moments == 11 and far < 0.001 and bent < 0.01, (moments, far, bent)
    print(f"  a model at rest and at 5 times of 2 animations: corners within {far * 1000:.2f} mm of the ones worked out from the .glb")

    # What Blender itself wrote, with nothing set. And the figure stands where Blender showed it.
    drawn = (CORPUS / "blender.glb").read_bytes()
    (source / "models/blender.glb").write_bytes(drawn)
    report = cook(source, output)
    assert "WARNING" not in report and "ERROR" not in report, report
    data_b = (output / "models/blender.blob").read_bytes()
    figure = model_reference.Blob(data_b)
    moments, far, _ = model_reference.check(drawn, data_b)
    assert moments == 21 and far < 0.002, (moments, far)
    assert [(c["name"], c["frames"]) for c in figure.clips] == [("Idle", 60), ("Strike", 21), ("Walk", 31), ("Swing", 48)], figure.clips
    assert [(p["name"], p["image"]) for p in figure.parts] == [("cloth", 0), ("skin", -1), ("steel", -1), ("ember", -1)] and max(figure.parts[3]["glow"]) > 1, figure.parts
    assert {"hips", "hand.R", "Lamp"} <= {j["name"] for j in figure.joints}, figure.joints
    far = 0
    for frame, corners in json.loads((CORPUS / "blender.json").read_text()).items():
        shown = {tuple(round(v, 6) for v in place) for part in figure.corners(figure.clips[1], int(frame)).values() for places, _ in part for place in places}
        far = max(far, max(min(model_reference.distance(corner, place) for place in shown) for corner in corners))
    assert far < 0.002, far
    (source / "models/blender.glb").unlink()
    print(f"  a figure from Blender 5.3 with a skeleton, a sword in its hand, a swinging lamp and four animations: corners within {far * 1000:.2f} mm of Blender's own")

    # Light that was baked in Blender: a picture of its own, on a UV map of its own, as strong as the material says.
    drawn = (CORPUS / "baked.glb").read_bytes()
    (source / "models/baked.glb").write_bytes(drawn)
    report = cook(source, output)
    assert "WARNING" not in report and "ERROR" not in report, report
    room = model_reference.Blob((output / "models/baked.blob").read_bytes())
    assert [(p["name"], p["image"] >= 0, p["light"] >= 0, p["glow"]) for p in room.parts] == [("stone", True, True, (2, 2, 2))] and room.parts[0]["image"] != room.parts[0]["light"], room.parts
    assert [room.images[room.parts[0][k]][:2] for k in ("image", "light")] == [(4, 4), (64, 64)]
    ends = [(min(v["light_uv"][k] for v in room.vertices), max(v["light_uv"][k] for v in room.vertices)) for k in (0, 1)]
    assert all(abs(a - 0.02) < 1e-4 and abs(b - 0.98) < 1e-4 for a, b in ends) and max(v["uv"][0] for v in room.vertices) == 6, ends
    (source / "models/baked.glb").write_bytes(changed(drawn, lambda j: j["materials"][0]["emissiveTexture"].update(texCoord=0)))
    assert "a picture of what glows is not used" in cook(source, output)          # on the UV map of the colours it is no baked light
    (source / "models/baked.glb").unlink()
    print("  a room from Blender 5.3 with its baked light")

    blob = model_reference.Blob(data)
    assert [(p["name"], p["flags"], p["image"]) for p in blob.parts] == [("steel", 3, -1), ("skin", 0, 0), ("ember", 0, -1), ("light", 4, -1)], blob.parts
    assert blob.parts[2]["glow"] == (4, 2, 1) and all(abs(a - b) < 1e-6 for a, b in zip(blob.parts[1]["color"], (1, 0.8, 0.6, 1)))
    assert [(w, h, packed) for w, h, _, packed in blob.images] == [(4, 4, 0)] and blob.images[0][2][:8] == bytes((40, 0, 0, 255, 255, 60, 0, 255))
    assert [(c["name"], c["frames"]) for c in blob.clips] == [("Walk", 31), ("Strike", 16)], blob.clips
    assert [j["name"] for j in blob.joints if j["parent"] == -1] == ["Armature", "wheel", "still"], blob.joints
    assert all(j["parent"] < i for i, j in enumerate(blob.joints))
    assert {v["color"] for v in blob.vertices} == {0xFFFFFFFF, 0xFF0080FF}
    lowest = [min(p[k] for t in blob.corners().values() for three, _ in t for p in three) for k in range(3)]
    assert all(abs(a - b) < 1e-4 for a, b in zip(lowest, blob.low)), (lowest, blob.low)
    print("  materials, pictures, colours, names, joints and the box around it")

    # What an artist can do about it stands in the line.
    def many_bones(j):
        first = len(j["nodes"])
        j["nodes"] += [{"name": f"extra {i}"} for i in range(70)]
        j["nodes"][1]["children"] += range(first, first + 70)
        j["skins"][0]["joints"] += range(first, first + 70)
        del j["skins"][0]["inverseBindMatrices"]

    refused = {
        "is not a .glb file": b"glxF" + glb[4:], "is cut off": glb[:-1], "is a glTF 1 file": glb[:4] + b"\1" + glb[5:], "is damaged": glb[:40] + b"}" + glb[41:],
        "Switch Compression off": changed(glb, lambda j: j.update(extensionsRequired=["KHR_draco_mesh_compression"])),
        "needs XYZ_magic": changed(glb, lambda j: j.update(extensionsRequired=["XYZ_magic"])),
        "keeps its data in another file": changed(glb, lambda j: j["buffers"][0].update(uri="robot.bin")),
        "lies outside": changed(glb, lambda j: j["bufferViews"][3].update(byteOffset=10 ** 9)),
        "has no mesh": changed(glb, lambda j: j["scenes"][0].update(nodes=[])),
        "its picture checks lies in another file": changed(glb, lambda j: j["images"][0].update(uri="checks.png") or j["images"][0].pop("bufferView")),
        "33 materials": changed(glb, lambda j: (j["materials"].extend({"name": str(i)} for i in range(29)),
                                           j["meshes"][3].update(primitives=[dict(j["meshes"][3]["primitives"][0], material=4 + i) for i in range(29)]))),
    }
    warned = {
        "shape keys": lambda j: j["meshes"][3]["primitives"][0].update(targets=[{"POSITION": j["meshes"][3]["primitives"][0]["attributes"]["POSITION"]}]),
        "is cut to \"" + "n" * 31 + "\"": lambda j: j["animations"][0].update(name="n" * 40),
        "has 66 animations, only the first 64 are used, not \"64\"": lambda j: j.update(animations=[dict(j["animations"][0], name=str(i)) for i in range(66)]),
        "is see-through": lambda j: j["materials"][0].update(alphaMode="BLEND"),
        "loose points": lambda j: j["meshes"][3]["primitives"].append(dict(j["meshes"][3]["primitives"][0], mode=0)),
        "that move nothing are left out": many_bones,
        "is 500 m large": lambda j: j["nodes"][8].update(scale=[1000, 1000, 1000]),
    }
    for i, data in enumerate(refused.values()):
        (source / f"models/bad {i:02}.glb").write_bytes(data)
    for i, change in enumerate(warned.values()):
        (source / f"models/odd {i:02}.glb").write_bytes(changed(glb, change))
    lines = cook(source, output, code=1).splitlines()
    for i, why in enumerate(refused):
        found = [line for line in lines if line.startswith(f"ERROR models/bad {i:02}.glb: ")]
        assert len(found) == 1 and why in found[0], (why, found)
    for i, why in enumerate(warned):
        found = [line for line in lines if line.startswith(f"WARNING models/odd {i:02}.glb: ")]
        assert any(why in line for line in found) and (output / f"models/odd {i:02}.blob").is_file(), (why, found, lines)
    print(f"  {len(refused)} models refused and {len(warned)} taken with a warning, each with its reason")


def try_damage(folder):
    """Hundreds of damaged files: the cook tool always comes to its last line, and names what it refused."""
    source, output = folder / "damaged in", folder / "damaged out"
    r = random.Random(3)
    good = {"models/{}.glb": make_test_model.make(), "images/{}.png": png(9, 7, r.randbytes(9 * 7 * 4), 4), "images/{}.jpg": (CORPUS / "slope.jpg").read_bytes(),
            "sounds/{}.ogg": (CORPUS / "tone.ogg").read_bytes(), "sounds/{}.wav": wav(22050, 2, [(i, -i) for i in range(400)])}
    names = []
    for name, data in good.items():
        (source / name).parent.mkdir(parents=True, exist_ok=True)
        for i in range(120):
            bad = bytearray(data)
            if i % 4 == 0:
                bad = bad[:r.randrange(len(bad))]
            for _ in range(0 if i % 4 == 0 else r.choice((1, 2, 8))):
                at = r.randrange(len(bad))
                if name.startswith("models") and i % 4 == 1:   # its text is short, but everything hangs on it
                    at = r.choice([k for k in range(20, 9000) if 48 <= bad[k] < 58])
                    bad[at] = r.randrange(48, 58)
                else:
                    bad[at] = (bad[at] + r.randrange(1, 256)) % 256
            names.append(name.format(f"{name[-3:]}{i}"))
            (source / names[-1]).write_bytes(bad)
    lines = cook(source, output, code=1).splitlines()
    refused = {line.split(": ")[0][6:] for line in lines if line.startswith("ERROR ")}
    cooked = {line.split(",")[0][7:] for line in lines if line.startswith("cooked ") and "/" in line}
    for name in names:
        assert (name in refused) != (name[:-4] in cooked), name
        assert name in refused or name[-3:] not in ("png", "ogg"), name        # these have checksums
    assert lines[-1].startswith(f"cooked {len(cooked)}, reused 0, removed 0, FAILED {len(refused)}"), lines[-1]
    print(f"  {len(names)} damaged files: {len(refused)} refused by name, {len(cooked)} still usable")


def main():
    r = random.Random(1)
    with tempfile.TemporaryDirectory(prefix="qge-cook-test-") as folder:
        folder = Path(folder)
        source, output = folder / "in", folder / "out"
        for name in ("images", "sounds", "fonts"):
            (source / name).mkdir(parents=True)
        (source / "fonts/OFL.txt").write_text("a licence is no font")
        images = {"rgba": (7, 5, 4), "rgb": (3, 9, 3), "dot": (1, 1, 4)}
        pixels = {name: r.randbytes(w * h * c) for name, (w, h, c) in images.items()}
        for name, (w, h, c) in images.items():
            (source / f"images/{name}.png").write_bytes(png(w, h, pixels[name], c))
        sounds = {"same": (48000, 1, 500), "low": (8000, 1, 90), "cd": (44100, 2, 700), "high": (96000, 1, 901), "odd": (50000, 3, 333), "one": (384000, 2, 1)}
        frames = {name: [[r.randint(-32768, 32767) for _ in range(c)] for _ in range(n)] for name, (_, c, n) in sounds.items()}
        for name, (rate, channels, _) in sounds.items():
            (source / f"sounds/{name}.wav").write_bytes(wav(rate, channels, frames[name], extensible=name == "cd"))

        assert "cooked 9, reused 0, removed 0" in cook(source, output)
        for name, (w, h, c) in images.items():
            kind, cpu, gpu = parts((output / f"images/{name}.blob").read_bytes())
            data = pixels[name]
            expected = data if c == 4 else b"".join(data[i:i + 3] + b"\xff" for i in range(0, len(data), 3))
            assert kind == 2 and cpu == struct.pack("<5I", w, h, 1, 1, 0) and gpu == expected, name
        for name, (rate, channels, _) in sounds.items():
            kind, cpu, gpu = parts((output / f"sounds/{name}.blob").read_bytes())
            expected = resample(rate, channels, frames[name])
            ears = 2 if channels == 2 else 1
            assert kind == 3 and cpu == struct.pack("<IIII", len(expected) // ears, 48000, ears, 0) and list(struct.unpack(f"<{len(expected)}h", gpu)) == expected, name
        print("  images and sounds match the slow reference")

        def written():
            return {path: path.stat().st_mtime_ns for path in output.rglob("*") if path.is_file()}

        before = written()
        for path in source.rglob("*.*"):
            path.touch()
        assert "cooked 0, reused 9, removed 0" in cook(source, output) and written() == before
        print("  touching every file cooks nothing and writes nothing")

        (source / "images/dot.png").write_bytes(png(1, 1, b"\1\2\3\4", 4))
        (source / "sounds/one.wav").unlink()
        (output / "sounds/low.blob").write_bytes(b"damaged")
        (output / "images/rgb.blob").unlink()
        (output / "images/mine.txt").write_text("not a blob, so it stays")
        assert "cooked 3, reused 5, removed 1" in cook(source, output)
        assert not (output / "sounds/one.blob").exists() and (output / "images/mine.txt").exists()
        assert parts((output / "images/dot.blob").read_bytes())[2] == b"\1\2\3\4"
        (output / "images/mine.txt").unlink()
        fresh = folder / "fresh"
        cook(source, fresh)
        assert {p.relative_to(output): p.read_bytes() for p in output.rglob("*") if p.is_file()} == {p.relative_to(fresh): p.read_bytes() for p in fresh.rglob("*") if p.is_file()}
        print("  changes, damage and deletions end in the same bytes as a clean cook")

        good, old = (source / "sounds/same.wav").read_bytes(), (output / "sounds/same.blob").read_bytes()
        bad = {"cut off": good[:-1], "not a WAV file": b"RIFF", "has no samples": good[:12], "16-bit PCM": good.replace(struct.pack("<HH", 2, 16), struct.pack("<HH", 1, 8), 1)}
        for why, data in bad.items():
            (source / "sounds/same.wav").write_bytes(data)
            report = cook(source, output, code=1)
            assert "ERROR sounds/same.wav: " in report and why in report, report
            assert (output / "sounds/same.blob").read_bytes() == old
        (source / "sounds/same.wav").write_bytes(good)
        (source / "images/rgb.png").write_bytes(b"\x89PNG\r\n\x1a\n and no more")
        assert "ERROR images/rgb.png: is cut off" in cook(source, output, code=1)
        assert "there is no such folder" in cook(folder / "nowhere", output, code=1)
        print("  a broken file is reported and its last good blob stays")

        try_pictures(folder)
        try_packing(folder)
        try_sounds(folder)
        try_models(folder)
        try_shapes(folder)
        try_names(folder)
        try_damage(folder)


if __name__ == "__main__":
    main()
