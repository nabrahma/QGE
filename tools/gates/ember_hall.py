"""The gate of samples/ember-hall: its models against the numbers in feel.lua, its tests, every boon alone, five seeds
from the first room to the end, and ten minutes that replay the same. Called by `./check slice`."""
import re
import shutil
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


def copy_with(hall, to, *changes):
    """A copy of the game in which one line of a file is another. That the line is there is part of the test."""
    shutil.rmtree(to, ignore_errors=True)
    shutil.copytree(hall, to, ignore=shutil.ignore_patterns(".qge", "make", "__pycache__"))
    for name, old, new in changes:
        text = (to / name).read_text(encoding="utf-8")
        if text.count(old) != 1:
            raise SystemExit(f"tools/gates/ember_hall.py: {name} does not say once: {old}")
        (to / name).write_text(text.replace(old, new), encoding="utf-8", newline="\n")
    return to


def start(pool, run, program, hall, work):
    """Gives everything to the pool at once, the longest first. What comes back is waited for line by line.
    `run(command, what is wrong if it fails)` gives back what the command printed."""
    run([program, "check", hall], "it has a mistake")
    boons = re.findall(r'\{ id = "(\w+)"', (Path(hall) / "boons.lua").read_text(encoding="utf-8"))
    if len(boons) != 9:
        raise SystemExit(f"tools/gates/ember_hall.py: {len(boons)} boons and not nine")
    work.mkdir(parents=True, exist_ok=True)

    def ticks(text):
        return int(re.search(r"win\.lua: (\d+) ticks", text)[1])

    def plays(command, wrong):
        """A bot in the wrong room says end at once, and nothing would be tested."""
        text = run(command, wrong)
        n = int(re.search(r"\.lua: (\d+) ticks", text)[1])
        if n < 500:
            raise SystemExit(f"tools/gates/ember_hall.py: {command[4]} was over after {n} ticks, so it has tested nothing")

    def ten_minutes():
        game = copy_with(hall, work / "again", ("tests/win.lua", "local AGAIN = false", "local AGAIN = true"))
        replay = work / "ten_minutes.replay"
        n = ticks(run([program, "play", game, "--bot", game / "tests/win.lua", "--out", replay, "--all"], "ten minutes of the bot failed"))
        run([program, "replay", game, replay], "ten minutes of the bot do not replay")
        return n

    def seed(n):
        return ticks(run([program, "play", hall, "--bot", hall / "tests/win.lua", "--seed", str(n), "--out", work / f"seed{n}.replay"], f"the bot does not come to the end with seed {n}"))

    def last_fight():
        game = copy_with(hall, work / "last_fight", ("feel.lua", "  life = 5,", "  life = 99,"))
        plays([program, "play", game, "--bot", game / "tests/elder.lua", "--set", "room=hearth"], "the last fight breaks one of its rules")

    def one_wave(name, foes, bot, wrong, *changes, room="porch"):
        """Every room with one small wave, so that a bot sees doors, boons and pits soon. The game has run for a year already."""
        game = copy_with(hall, work / name, *changes)
        text = (game / "waves.lua").read_text(encoding="utf-8")
        text, rooms = re.subn(r"waves = \{ .+ \},", f"waves = {{ {{ {foes} }} }},", text)
        if rooms != 5:
            raise SystemExit(f"tools/gates/ember_hall.py: waves.lua has {rooms} rooms and not five")
        (game / "waves.lua").write_text(text, encoding="utf-8", newline="\n")
        plays([program, "play", game, "--bot", game / "tests" / bot, "--set", "ticks=1900000000", "--set", f"room={room}"], wrong)

    def boon(name):
        game = copy_with(hall, work / name, ("feel.lua", "boons = {} }", f'boons = {{ "{name}" }} }}'))
        run([program, "play", game, "--bot", game / "tests/boons.lua"], f"the boon {name} does not do what it says")

    long = pool.submit(ten_minutes)
    tests = pool.submit(run, [program, "play", hall], "a test failed")               # win.lua is one of them, with seed 1
    seeds = [pool.submit(seed, n) for n in range(2, 6)]
    everything = "boons = { " + ", ".join(f'"{name}"' for name in boons) + " } }"
    small = [pool.submit(last_fight),
             pool.submit(one_wave, "way", "H, S", "way.lua", "from one room to the next something is wrong"),
             pool.submit(one_wave, "all_boons", "H, S", "way.lua", "with all nine boons the way is closed", ("feel.lua", "boons = {} }", everything)),
             *(pool.submit(one_wave, room, "H", "pit.lua", f"something throws him about in the {room}", ("feel.lua", "  life = 5,", "  life = 99,"), room=room)
               for room in ("cistern", "chapel"))]
    small += [pool.submit(boon, name) for name in boons]
    looks = pool.submit(run, [sys.executable, hall / "make/make.py", "--check"], "what one sees does not fit the rules")

    def lines():
        yield "looks: " + looks.result().strip()
        text = tests.result()
        yield "tests: " + text.splitlines()[-1]
        for one in small:
            one.result()
        yield f"the way from room to room, the pits and the last fight keep their rules, and {len(boons)} boons do what they say"
        yield f"five seeds from the first room to the end: {', '.join(map(str, [ticks(text)] + [one.result() for one in seeds]))} ticks"
        yield f"{long.result()} ticks of a bot replay the same in another process"
    return lines()
