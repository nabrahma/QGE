"""Needs numpy and ffmpeg. python film.py <qge> <out.mp4>: the scene as a film. Every tick is a picture of `qge shot`; the sounds are put where the game plays them."""
import re
import shutil
import subprocess
import sys
import tempfile
import wave
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent.parent
QGE, OUT = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
PLAY = "tests/film.play"
RATE, TICKS = 48000, 900


def heard(work):
    """The game itself says which sound comes when: a copy of it writes them down."""
    copy = work / "copy"
    shutil.copytree(HERE, copy, ignore=shutil.ignore_patterns("make", "__pycache__"))
    code = (copy / "main.lua").read_text()
    code = code.replace("over = false }", 'over = false, log = "", logs = {} }')
    code = code.replace("function game.on_tick(state, input)\n", "function game.on_tick(state, input)\n  LOG = state\n").replace("local function sound(name, volume, pitch)\n", 'local LOG\nlocal function sound(name, volume, pitch)\n  LOG.log = LOG.log .. LOG.clock .. " " .. name .. " " .. (volume or 1) .. " " .. (pitch or 1) .. ";"\n')
    code = re.sub(r'qge\.music\((nil|"\w+"), \{ fade = (\d+)(?:, volume = ([\d.]+))? \}\)', lambda m: m.group(0) + f'; state.log = state.log .. state.clock .. " music:{m.group(1).strip(chr(34))} {m.group(3) or 0} {m.group(2)};"', code)
    code = code.replace("  LOG = state\n", "  LOG = state\n  if state.log ~= '' then state.logs[#state.logs + 1] = state.log; state.log = '' end\n")
    (copy / "main.lua").write_text(code)
    said = ""
    for first in range(1, 80, 8):                           # what it shows of one value is short, and of many
        show = ",".join(f"state.logs[{k}]" for k in range(first, first + 8))
        said += subprocess.run([QGE, "play", copy, "--input", copy / PLAY, "--show", show], capture_output=True, text=True).stdout
    return [(int(a), b, float(c), float(d)) for a, b, c, d in re.findall(r"(\d+) ([\w:]+) ([\d.]+) ([\d.]+);", said)]


def load(name):
    file = next((HERE / "assets/sounds").glob(f"{name}.*"))
    if file.suffix == ".ogg":                               # those have two sides
        raw = subprocess.run(["ffmpeg", "-v", "error", "-i", file, "-f", "s16le", "-ar", str(RATE), "-"], capture_output=True, check=True).stdout
        return np.frombuffer(raw, "<i2").reshape(-1, 2).T / 32768
    with wave.open(str(file)) as f:
        x = np.frombuffer(f.readframes(f.getnframes()), "<i2").reshape(-1, f.getnchannels()).T / 32768
    return np.repeat(x, 2, 0) if len(x) == 1 else x


def mix(cues):
    n = int((TICKS / 60 + 1.2) * RATE)
    out = np.zeros((2, n))
    songs = []
    for tick, name, volume, pitch in cues:
        i = tick * RATE // 60
        if name.startswith("music:"):
            songs.append((i, name[6:], volume, int(pitch * RATE / 60)))
            continue
        x = load(name)
        at = np.arange(0, x.shape[1] - 1, pitch)
        x = np.stack([np.interp(at, np.arange(x.shape[1]), side) for side in x]) * volume
        m = min(x.shape[1], n - i)
        out[:, i:i + m] += x[:, :m]
    for k, (i, name, volume, fade) in enumerate(songs):
        if name == "nil":
            continue
        x = load(name)
        end, quiet = (songs[k + 1][0], songs[k + 1][3]) if k + 1 < len(songs) else (n, 1)
        long = min(n, end + quiet) - i
        x = np.take(x, np.arange(long), axis=1, mode="wrap") * volume
        x *= np.clip(np.arange(long) / max(1, fade), 0, 1) * np.clip((end + quiet - i - np.arange(long)) / quiet, 0, 1)
        out[:, i:i + long] += x
    total = TICKS * RATE // 60
    out = out[:, :total]
    out[:, -RATE // 4:] *= np.linspace(1, 0, RATE // 4) ** 0.7
    return np.tanh(out * 0.95)


def picture(job):
    tick, work = job
    out = work / f"{tick:04}.png"
    done = subprocess.run([QGE, "shot", work / "clean", "--input", work / "clean" / PLAY, "--at", str(tick), "--size", "1920x1080", "--out", out], capture_output=True, text=True)
    if not out.exists():
        raise SystemExit(done.stdout + done.stderr)


def main():
    with tempfile.TemporaryDirectory(prefix="film") as name:
        work = Path(name)
        cues = heard(work)
        sound = mix(cues)
        with wave.open(str(work / "sound.wav"), "wb") as f:
            f.setnchannels(2), f.setsampwidth(2), f.setframerate(RATE)
            f.writeframes((sound.T * 32767).round().astype("<i2").tobytes())
        shutil.copy(work / "sound.wav", OUT.with_suffix(".wav"))
        print(" ".join(f"{c[0]}:{c[1]}" for c in cues))
        print(len(cues), "sounds, loudest", round(float(np.abs(sound).max()), 2), flush=True)
        if "--sound" in sys.argv:
            return
        shutil.copytree(HERE, work / "clean", ignore=shutil.ignore_patterns("make", "__pycache__"))   # nobody changes this one meanwhile
        with ThreadPoolExecutor(4) as pool:
            list(pool.map(picture, [(k, work) for k in range(1, TICKS + 1)]))
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-framerate", "60", "-start_number", "1", "-i", work / "%04d.png", "-i", work / "sound.wav", "-c:v", "libx264", "-preset", "slow", "-crf", "15",
                        "-pix_fmt", "yuv420p", "-color_primaries", "bt709", "-color_trc", "bt709", "-colorspace", "bt709", "-vf", "scale=out_color_matrix=bt709:out_range=tv", "-c:a", "aac", "-b:a", "256k", "-movflags", "+faststart", "-shortest", OUT], check=True)
    print(OUT, OUT.stat().st_size // 1024, "KB")


main()
