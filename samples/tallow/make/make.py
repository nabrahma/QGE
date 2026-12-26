"""Paints everything in samples/tallow/assets/images again: python samples/tallow/make/make.py [name ...]. With --check it only compares, pixel by pixel.
Python 3.10 with its own library is enough."""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import brush
import figures
import places

IMAGES = Path(__file__).resolve().parent.parent / "assets/images"
WICKS = IMAGES.parent.parent / "wicks.lua"
NAMES = [*figures.ALL, *places.ALL]


def paint(name):
    if name in figures.ALL:
        frames, columns = figures.ALL[name]
        return figures.sheet(frames(), columns)
    return places.ALL[name]().bleed()


def wicks():
    """Where his flame burns in each picture: metres from his feet. His picture is 2.4 metres high, and his feet are 16 of 256 above its edge."""
    rows = ["  { %.3f, %.3f }," % ((f.wick[0] - 128) * 2.4 / 256, (240 - f.wick[1]) * 2.4 / 256) for f in figures.tallow_frames()]
    return "-- made by make/make.py: where the flame burns in each picture of tallow@8x5.png, in metres from his feet\nreturn {\n" + "\n".join(rows) + "\n}\n"


def write(name):
    data = paint(name).png()
    (IMAGES / f"{name}.png").write_bytes(data)
    return f"{name}: {len(data)} bytes"


def differs(name):
    path = IMAGES / f"{name}.png"
    return [] if path.is_file() and brush.pixels(path.read_bytes()) == paint(name).raw() else [f"assets/images/{name}.png is not what make.py paints: run it"]


def main(names):
    IMAGES.mkdir(parents=True, exist_ok=True)
    with ProcessPoolExecutor() as pool:
        if names == ["--check"]:
            wrong = [line for lines in pool.map(differs, NAMES) for line in lines]
            wrong += [] if WICKS.is_file() and WICKS.read_text(encoding="utf-8") == wicks() else ["wicks.lua is not what make.py writes: run it"]
            print("\n".join(wrong) or "the images are up to date")
            return 1 if wrong else 0
        print("\n".join(pool.map(write, names or NAMES)))
    WICKS.write_text(wicks(), encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
