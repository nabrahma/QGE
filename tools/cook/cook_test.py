"""Tests the cook tool with small made-up files. ./check cook_twice runs it.

usage: python cook_test.py <cook program>
"""
import random
import struct
import subprocess
import sys
import tempfile
import zlib
from fractions import Fraction
from math import floor
from pathlib import Path

COOK = sys.argv[1]


def cook(source, output, code=0):
    done = subprocess.run([COOK, str(source), str(output)], capture_output=True, text=True, errors="replace")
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
    """The slow reference for sound.cpp, with exact fractions."""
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


def parts(blob):
    """Header fields, CPU part, GPU part."""
    magic, kind, version, total, _, cpu, gpu_at, gpu, pad = struct.unpack_from("<IIIIQIIII", blob)
    assert (magic, version, total, pad) == (0x42454751, 1, len(blob), 0) and gpu_at == (40 + cpu + 15) // 16 * 16 and gpu_at + gpu == total
    return kind, blob[40:40 + cpu], blob[gpu_at:]


def main():
    r = random.Random(1)
    with tempfile.TemporaryDirectory(prefix="qge-cook-test-") as folder:
        source, output = Path(folder) / "in", Path(folder) / "out"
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
            assert kind == 2 and cpu == struct.pack("<II", w, h) and gpu == expected, name
        for name, (rate, channels, _) in sounds.items():
            kind, cpu, gpu = parts((output / f"sounds/{name}.blob").read_bytes())
            expected = resample(rate, channels, frames[name])
            assert kind == 3 and cpu == struct.pack("<II", len(expected), 48000) and list(struct.unpack(f"<{len(expected)}h", gpu)) == expected, name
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
        fresh = Path(folder) / "fresh"
        cook(source, fresh)
        assert {p.relative_to(output): p.read_bytes() for p in output.rglob("*") if p.is_file()} == {p.relative_to(fresh): p.read_bytes() for p in fresh.rglob("*") if p.is_file()}
        print("  changes, damage and deletions end in the same bytes as a clean cook")

        game = Path(folder) / "game"
        game.mkdir()
        (game / "main.lua").write_bytes(b"return 1\r\n")
        (game / "old.lua").write_bytes(b"return 2")
        (game / "notes.txt").write_bytes(b"not a script")

        def scripts():
            subprocess.run([COOK, source, output, game], check=True, stdout=subprocess.DEVNULL)
            return {p.name: p.read_bytes() for p in (output / "game").iterdir()}

        assert scripts() == {"main.lua": b"return 1\r\n", "old.lua": b"return 2"}
        (game / "old.lua").unlink()
        (game / "main.lua").write_bytes(b"return 3")
        assert scripts() == {"main.lua": b"return 3"}
        print("  scripts are copied byte for byte, and removed with their source")

        good, old = (source / "sounds/same.wav").read_bytes(), (output / "sounds/same.blob").read_bytes()
        bad = {"cut off": good[:-1], "not a WAV file": b"RIFF", "has no samples": good[:12], "16-bit PCM": good.replace(struct.pack("<HH", 2, 16), struct.pack("<HH", 1, 8), 1)}
        for why, data in bad.items():
            (source / "sounds/same.wav").write_bytes(data)
            report = cook(source, output, code=1)
            assert "FAILED sounds/same.wav" in report and why in report, report
            assert (output / "sounds/same.blob").read_bytes() == old
        (source / "sounds/same.wav").write_bytes(good)
        (source / "images/rgb.png").write_bytes(b"\x89PNG\r\n\x1a\n and no more")
        assert "FAILED images/rgb.png: is not a PNG image" in cook(source, output, code=1)
        cook(Path(folder) / "nowhere", output, code=1)
        print("  a broken file is reported and its last good blob stays")


if __name__ == "__main__":
    main()
