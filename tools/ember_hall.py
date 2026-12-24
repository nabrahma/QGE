"""The gate of samples/ember-hall: its tests, every boon alone, five seeds from the first room to the end, and ten minutes that
replay the same. Called by `./check slice`."""
import re
import shutil
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def copy_with(hall, to, *changes):
    """A copy of the game in which one line of a file is another. That the line is there is part of the test."""
    shutil.rmtree(to, ignore_errors=True)
    shutil.copytree(hall, to, ignore=shutil.ignore_patterns(".qge"))
    for name, old, new in changes:
        text = (to / name).read_text(encoding="utf-8")
        if text.count(old) != 1:
            raise SystemExit(f"tools/ember_hall.py: {name} does not say once: {old}")
        (to / name).write_text(text.replace(old, new), encoding="utf-8", newline="\n")
    return to


def start(pool, run, program, hall, work):
    """Gives everything to the pool at once, the longest first. What comes back is waited for line by line.
    `run(command, what is wrong if it fails)` gives back what the command printed."""
    run([program, "check", hall], "it has a mistake")
    boons = re.findall(r'\{ id = "(\w+)"', (Path(hall) / "boons.lua").read_text(encoding="utf-8"))
    if len(boons) != 9:
        raise SystemExit(f"tools/ember_hall.py: {len(boons)} boons and not nine")
    work.mkdir(parents=True, exist_ok=True)

    def ticks(text):
        return int(re.search(r"win\.lua: (\d+) ticks", text)[1])

    def ten_minutes():
        game = copy_with(hall, work / "again", ("tests/win.lua", "local AGAIN = false", "local AGAIN = true"))
        replay = work / "ten_minutes.replay"
        n = ticks(run([program, "play", game, "--bot", game / "tests/win.lua", "--out", replay], "ten minutes of the bot failed"))
        run([program, "replay", game, replay], "ten minutes of the bot do not replay")
        return n

    def seed(n):
        return ticks(run([program, "play", hall, "--bot", hall / "tests/win.lua", "--seed", str(n), "--out", work / f"seed{n}.replay"], f"the bot does not come to the end with seed {n}"))

    def last_fight():
        game = copy_with(hall, work / "last_fight", ("feel.lua", 'room = "porch"', 'room = "hearth"'), ("feel.lua", "  life = 5,", "  life = 99,"))
        run([program, "play", game, "--bot", game / "tests/elder.lua"], "the last fight breaks one of its rules")

    def boon(name):
        game = copy_with(hall, work / name, ("feel.lua", "boons = {} }", f'boons = {{ "{name}" }} }}'))
        run([program, "play", game, "--bot", game / "tests/boons.lua"], f"the boon {name} does not do what it says")

    long = pool.submit(ten_minutes)
    tests = pool.submit(run, [program, "play", hall], "a test failed")               # win.lua is one of them, with seed 1
    seeds = [pool.submit(seed, n) for n in range(2, 6)]
    small = [pool.submit(last_fight)] + [pool.submit(boon, name) for name in boons]

    def lines():
        text = tests.result()
        yield "tests: " + text.splitlines()[-1]
        for one in small:
            one.result()
        yield f"the last fight keeps its rules, and {len(boons)} boons do what they say"
        yield f"five seeds from the first room to the end: {', '.join(map(str, [ticks(text)] + [one.result() for one in seeds]))} ticks"
        yield f"{long.result()} ticks of a bot replay the same in another process"
    return lines()
