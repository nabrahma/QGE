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


def check(run, program, hall, work):
    """`run(command, what is wrong if it fails)` gives back what the command printed."""
    run([program, "check", hall], "samples/ember-hall has a mistake")
    boons = re.findall(r'\{ id = "(\w+)"', (Path(hall) / "boons.lua").read_text(encoding="utf-8"))
    if len(boons) != 9:
        raise SystemExit(f"tools/ember_hall.py: {len(boons)} boons and not nine")

    def tests():
        return "tests: " + run([program, "play", hall], "a test failed").splitlines()[-1]

    def boon(name):
        game = copy_with(hall, work / name, ("feel.lua", "boons = {} }", f'boons = {{ "{name}" }} }}'))
        run([program, "play", game, "--bot", game / "tests/boons.lua"], f"the boon {name} does not do what it says")
        return None

    def last_fight():
        game = copy_with(hall, work / "last_fight", ("feel.lua", 'room = "porch"', 'room = "hearth"'), ("feel.lua", "  life = 5,", "  life = 99,"))
        run([program, "play", game, "--bot", game / "tests/elder.lua"], "the last fight breaks one of its rules")
        return "the last fight keeps its rules"

    def seed(n):
        text = run([program, "play", hall, "--bot", hall / "tests/win.lua", "--seed", str(n), "--out", work / f"seed{n}.replay"], f"the bot does not come to the end with seed {n}")
        return int(re.search(r"(\d+) ticks", text)[1])

    def ten_minutes():
        game = copy_with(hall, work / "again", ("tests/win.lua", "local AGAIN = false", "local AGAIN = true"))
        replay = work / "ten_minutes.replay"
        text = run([program, "play", game, "--bot", game / "tests/win.lua", "--out", replay], "ten minutes of the bot failed")
        run([program, "replay", game, replay], "ten minutes of the bot do not replay")
        return f"{re.search(r'(\d+) ticks', text)[1]} ticks of a bot replay the same in another process"

    work.mkdir(parents=True, exist_ok=True)
    with ThreadPoolExecutor(4) as pool:
        long, first, last = pool.submit(ten_minutes), pool.submit(tests), pool.submit(last_fight)
        alone, seeds = list(pool.map(boon, boons)), list(pool.map(seed, range(1, 6)))
        return [first.result(), f"{len(alone)} boons do what they say", last.result(), f"five seeds from the first room to the end: {', '.join(map(str, seeds))} ticks", long.result()]
