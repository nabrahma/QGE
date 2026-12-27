"""Makes everything in samples/ember-hall/assets again, byte for byte: python samples/ember-hall/make/make.py [name ...]
Python 3.10 with its own library is enough. Run it after a change here, or of the ticks in feel.lua, for the clips are as long as those."""
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import figures
import glb
import hall
import paint
import sounds


ASSETS = Path(__file__).resolve().parent.parent / "assets"


def models(names=()):
    """name -> the bytes of its file, and a line about it."""
    for name, make in {**figures.ALL, **hall.ALL}.items():
        if names and name not in names:
            continue
        joints, pieces, clips = make() if name in figures.ALL else (None, make(), ())
        data = glb.made(name, pieces, joints, clips)
        moves = f", {len(joints)} joints, {len(clips)} clips" if joints else ""
        yield name, data, f"{name}: {len(data)} bytes, {sum(len(p) - 2 for piece, _, _ in pieces for p, _ in piece)} triangles{moves}"


def differs(kind, name, ending, data):
    path = ASSETS / kind / f"{name}.{ending}"
    return [] if path.is_file() and path.read_bytes() == data else [f"assets/{kind}/{name}.{ending} is not what make.py makes: run it"]


def check():
    """What tools/gates/ember_hall.py asks: the models and images are those of this folder and of today's feel.lua, and a blow is where the rules say
    that it is. The sounds take a minute to make and are not made again here."""
    with ProcessPoolExecutor() as pool:
        painted = pool.map(paint.one, paint.ALL)
        wrong = [line for name, data, _ in models() for line in differs("models", name, "glb", data)]
        wrong += [line for name, data in painted for line in differs("images", name, "png", data)]
    wrong += [f"{what}: {', '.join(f'{n:.2f}' for n in at)}" for what, at, true in figures.promises() if not true]
    print("\n".join(wrong) or "the models and images are up to date, and every blow is seen where it hits")
    return 1 if wrong else 0


def main(names):
    if names == ["--check"]:
        return check()
    for folder in ("models", "images", "sounds"):
        (ASSETS / folder).mkdir(parents=True, exist_ok=True)
    for name, data, line in models(names):
        (ASSETS / "models" / f"{name}.glb").write_bytes(data)
        print(line)
    wanted = [name for name in (*sounds.MUSIC, *sounds.SHORT) if not names or name in names]                 # the long ones first
    with ProcessPoolExecutor() as pool:
        for name, data in pool.map(paint.one, [name for name in paint.ALL if not names or name in names]):
            (ASSETS / "images" / f"{name}.png").write_bytes(data)
            print(f"{name}: {len(data)} bytes")
        for line in pool.map(sounds.one, [ASSETS / "sounds"] * len(wanted), wanted):
            print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
