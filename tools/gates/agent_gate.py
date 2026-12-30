"""./check agent: the commands for coding agents, called as an agent calls them. What they print is compared, letter by letter."""
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import wave
import zlib
from pathlib import Path

LINES_MAX = 50           # without --all, see src/agent/agent.c
TIMEOUT_S = 120


class Wrong(Exception):
    pass


def expect(ok, what):
    if not ok:
        raise Wrong(what)


class Shell:
    """Runs the program in one folder. Every answer has to keep the promises that all commands make."""

    def __init__(self, program, folder):
        self.program, self.folder, self.count, self.env = program, folder, 0, dict(os.environ)

    def __call__(self, words, code=0, folder=None):
        arguments = words if isinstance(words, list) else words.split()
        done = subprocess.run([self.program, *arguments], cwd=folder or self.folder, stdin=subprocess.DEVNULL, capture_output=True, timeout=TIMEOUT_S, env=self.env)
        text = done.stdout.decode("utf-8")
        self.count += 1
        name = "qge " + " ".join(map(str, arguments))
        lines = text.splitlines()
        expect(done.returncode == code, f"{name}: exit code {done.returncode}, not {code}\n{text}{done.stderr.decode(errors='replace')}")
        expect(not done.stderr, f"{name} wrote to stderr: {done.stderr!r}")
        expect(text.endswith("\n") and "\r" not in text, f"{name}: the lines do not end with \\n")
        expect(re.match(r"(OK|FAIL) ", lines[-1]) and lines[-1].startswith("OK") == (code == 0), f"{name}: the last line is {lines[-1]!r} with exit code {code}")
        expect(not any(re.match(r"(OK|FAIL) ", line) for line in lines[:-1]), f"{name}: OK or FAIL before the end\n{text}")
        expect(any(line.startswith("ERROR ") for line in lines) <= (code != 0), f"{name}: an ERROR, and still OK\n{text}")
        expect("--all" in arguments or len(lines) <= LINES_MAX, f"{name}: {len(lines)} lines")
        for word in (str(self.folder), self.folder.as_posix(), "0x0000"):
            expect(word.lower() not in text.lower(), f"{name}: a path or an address of this computer: {word}")
        return text


def same(got, wanted, what):
    expect(got == wanted, f"{what}\nexpected:\n{wanted}but:\n{got}")


# One line more at the start of on_tick (at {n}), and what `qge check` says then. {files}: "1 .lua file and 1 test".
MISTAKES = [
    ("if then", "ERROR main.lua:{n}: unexpected symbol near 'then'\nFAIL 1 mistake in {files}\n"),
    ("score = 1", "ERROR main.lua:{n}: variable 'score' not declared. Write `local` in front of it where it is first used, or keep it in state\nFAIL 1 mistake in {files}\n"),
    ("state.nothing = state.nothing + 1", "ERROR main.lua:{n}: attempt to perform arithmetic on a nil value (field 'nothing'). Does new_state() give it a first value?\nFAIL it stopped in tick 1\n"),
    ("state.a = nil state.x = state.a.b", "ERROR main.lua:{n}: attempt to index a nil value (field 'a')\nFAIL it stopped in tick 1\n"),
    ('qge.add_papr("card", 1, 2)', "ERROR main.lua:{n}: qge.add_papr does not exist. Did you mean qge.add_paper?\nFAIL 1 mistake in {files}\n"),
    ('qge.add_paper("no such card", 1, 2)', 'ERROR main.lua:{n}: game.docs has no "no such card". There is {docs}\nFAIL 1 mistake in {files}\n'),
    ("qge.remove_paper(999)", "ERROR main.lua:{n}: qge.remove_paper: there is no paper with this id on the desk\nFAIL it stopped in tick 1\n"),
    ("state.half = 1 / 0", "ERROR state.half is endless: something was divided by 0. It is set in main.lua:{n}\nFAIL it stopped in tick 1\n"),
    ("state.f = function() end", "ERROR state.f is a function: only numbers, texts, booleans, things and tables can be saved. It is set in main.lua:{n}\nFAIL it stopped in tick 1\n"),
    ("state.luck = math.random(5)", "ERROR main.lua:{n}: math.random is not there. Use qge.random(n), which is saved and replayed with the game\nFAIL 1 mistake in {files}\n"),
    ("while true do end", "ERROR main.lua:{n}: script ran too long: is there an endless loop?\nFAIL it stopped in tick 1\n"),
    ("print(1)", "ERROR main.lua:{n}: variable 'print' not declared. Use qge.log(text)\nFAIL 1 mistake in {files}\n"),
]
HIDDEN = """ERROR the game is not the same after saving and loading: script state differs at tick 11 after 1 reloads: the script keeps data outside state, for example a counter in a file-level local
WARNING main.lua:{n}: `lost` is a local of the file (line 1) and changes during the game, so it is lost when the game is saved or a script is loaded again. Keep it in state
FAIL 1 mistake in {files}
"""


def break_it(qge, name, docs):
    """Each mistake alone in a game that was right before."""
    main = qge.folder / name / "main.lua"
    whole = main.read_text(encoding="utf-8")
    lines = whole.split("\n")
    at = next(i for i, line in enumerate(lines) if line.startswith("function game.on_tick(")) + 1
    count = len(list(main.parent.glob("*.lua")))
    papers = len(list(main.parent.rglob("*.doc")))
    files = f"{count} .lua file{'s' if count > 1 else ''}{f', {papers} document' + 's' * (papers > 1) if papers else ''} and 1 test"

    def with_line(line, wanted, before=()):
        main.write_text("\n".join([*before, *lines[:at], "  " + line, *lines[at:]]), encoding="utf-8", newline="\n")
        same(qge(f"check {name}", 1), wanted.format(n=at + 1 + len(before), files=files, docs=docs), f"{name} with {line}")

    for line, wanted in MISTAKES:
        with_line(line, wanted)
    with_line("lost = lost + 1 state.seen = lost", HIDDEN, ["local lost = 0"])
    main.write_text(whole, encoding="utf-8", newline="\n")
    expect(qge(f"check {name}").startswith("OK "), "it is not whole again")

    start = main.parent / "tests/start.play"                # a script, too
    script = start.read_text(encoding="utf-8")
    start.write_text(script + "900 clik 1 1\n", encoding="utf-8", newline="\n")
    line = script.count("\n") + 1
    same(qge(f"check {name}", 1), f'ERROR {name}/tests/start.play:{line}: "clik" is unknown. Did you mean click?\nFAIL 1 mistake in {files}\n', "a wrong script")
    start.write_text(script + '900 expect state.nobody == 3\n', encoding="utf-8", newline="\n")
    text = qge(f"play {name}", 1)
    expect(f"ERROR {name}/tests/start.play:{line}: tick 900: expect state.nobody == 3: state.nobody does not exist in this tick" in text, text)
    expect(text.endswith("FAIL 1 of 1 test did not pass\n"), text)
    start.write_text(script, encoding="utf-8", newline="\n")

    pictures = main.parent / "assets/images"                # and a picture
    pictures.mkdir(parents=True)
    (pictures / "face.png").write_bytes(b"this is no picture")
    text = qge(f"check {name}", 1)
    expect(text.startswith("ERROR assets/images/face.png") and text.count("\n") == 2, text)
    shutil.rmtree(main.parent / "assets")
    return len(MISTAKES) + 4


def png(width, height, colour):
    """An image of one colour, made by a library that has nothing to do with ours."""
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    rows = (b"\0" + bytes(colour) * width) * height
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


def pixels(path):
    """Width, height and the rows of a PNG, read by a library that has nothing to do with ours."""
    data = path.read_bytes()
    expect(data[:8] == b"\x89PNG\r\n\x1a\n", f"{path} is no PNG")
    chunks, at = {}, 8
    while at < len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        expect(struct.unpack(">I", data[at + 8 + size:at + 12 + size])[0] == zlib.crc32(kind + body), f"{path}: {kind} is damaged")
        chunks[kind] = chunks.get(kind, b"") + body
        at += 12 + size
    width, height, depth, colours = struct.unpack(">IIBB", chunks[b"IHDR"][:10])
    expect((depth, colours) == (8, 2), f"{path}: depth {depth}, kind {colours}")
    raw, stride, rows, above = zlib.decompress(chunks[b"IDAT"]), width * 3 + 1, [], bytes(width * 3)
    expect(len(raw) == stride * height, f"{path}: {len(raw)} bytes")
    for y in range(height):
        row = raw[y * stride + 1:(y + 1) * stride]
        above = bytes((a + b) & 255 for a, b in zip(row, above)) if raw[y * stride] == 2 else row
        rows.append(above)
    return width, height, rows


def colours(rows):
    return len({row[x:x + 3] for row in rows[::4] for x in range(0, len(row), 12)})


def play_it(qge, name):
    """Plays, draws and reads a game that is right."""
    text = qge(f"play {name}")
    played = re.fullmatch(rf"passed {name}/tests/start\.play: (\d+) ticks, (\d+) expectations, hash (\w+), replay {name}/\.qge/replays/start\.play\.replay\nOK 1 test\n", text)
    expect(played and int(played[2]) >= 3, text)
    ticks, hash_ = int(played[1]), played[3]
    same(qge(f"play {name}"), text, "played twice")
    again = qge(f"play {name} --input .qge/replays/start.play.replay")
    expect(f"{ticks} ticks, 0 expectations, hash {hash_}\n" in again, "the recording ends in another way: " + again)
    replayed = subprocess.run([qge.program, "replay", name, f"{name}/.qge/replays/start.play.replay"], cwd=qge.folder, capture_output=True, timeout=TIMEOUT_S)
    expect(replayed.returncode == 0, "the program for people does not replay it: " + replayed.stdout.decode(errors="replace"))
    other = qge(f"play {name} --ticks {ticks} --seed 2")
    expect(f"{ticks} ticks" in other, other)

    same(qge(f"shot {name} --cpu --input start.play --at 60"), f"played by {name}/tests/start.play\n{name}/.qge/shots/start-60.png\nOK tick 60, 960x540, about 700 tokens\n", "a picture")
    width, height, rows = pixels(qge.folder / name / ".qge/shots/start-60.png")
    expect((width, height) == (960, 540) and colours(rows) > 20, f"the picture is {width} x {height} with {colours(rows)} colours")
    qge(f"shot {name} --cpu --sheet 0:120:10 --out sheet.png")
    width, height, rows = pixels(qge.folder / "sheet.png")
    expect(width <= 1536 and height <= 1536 and colours(rows) > 20, f"the sheet is {width} x {height}")
    for cell in range(12):                                  # 4 beside each other, 3 above each other, and a picture in each
        x, y = cell % 4 * width // 4, cell // 4 * height // 3
        part = [row[x * 3 + 30:(x + width // 4) * 3 - 30] for row in rows[y + 40:y + height // 3 - 10]]
        expect(colours(part) > 10, f"picture {cell} of the sheet is empty")
    qge(f"shot {name} --cpu --crop 600,200,320,180 --size 640x360 --out part.png")
    expect(pixels(qge.folder / "part.png")[:2] == (640, 360), "the part has another size")
    qge(f"shot {name} --cpu --input start.play --at {ticks + 1}", 2)

    values = qge(f"state {name} --at 1 --all")
    expect("state." in values and "desk.papers[1].doc = " in values, values)
    changed = qge(f"state {name} --input start.play --diff 1")
    expect(re.search(r"^desk\.papers\[\d\]\.\w+ = .*, (was .*|is new)$", changed, re.M), changed)

    bot = qge.folder / name / "tests/idle.lua"
    bot.write_text("return function(state, tick) end\n", encoding="utf-8", newline="\n")
    text = qge(f"play {name} --bot tests/idle.lua", 1)       # ten minutes of nothing
    expect(f'ERROR {name}/tests/idle.lua: the bot did not say "end" within 36000 ticks, which are ten minutes\n' in text, text)
    bot.unlink()


def try_guide(qge, name):
    """Everything that the guide names has to work as it stands there."""
    folder = qge.folder / name
    expect((folder / "CLAUDE.md").read_text(encoding="utf-8") == "@AGENTS.md\n", "CLAUDE.md does not lead to the guide")
    guide = (folder / "AGENTS.md").read_text(encoding="utf-8")
    expect(guide.count("\n") <= 60, f"the guide has {guide.count(chr(10))} lines")
    commands = [words for words in dict.fromkeys(re.findall(r"`qge ([^`<]+)`", guide))]
    expect(len(commands) >= 8, f"the guide names only {commands}")
    for words in commands:
        if not words.endswith(" room"):                      # those are tried where there is one
            qge(words + (" --cpu" if words.startswith("shot") else ""), folder=folder)
    return commands, guide


def try_shells(qge, name, guide):
    """The two ways to call it that the guide shows, each in its shell and through a pipe."""
    folder = qge.folder / name
    ways = []
    bash, powershell = '"$(cat .qge/program)" check', "& (Get-Content .qge/program -Encoding utf8) check"
    expect(f"`{bash}`" in guide and f"`{powershell}`" in guide, "the guide shows other lines")
    git_bash = Path(os.environ.get("ProgramFiles", "")) / "Git/bin/bash.exe"
    if os.name != "nt" or git_bash.exists():
        ways.append(["bash" if os.name != "nt" else str(git_bash), "-c", bash + " | cat"])
    if os.name == "nt":
        ways.append(["powershell", "-NoProfile", "-Command", powershell + " | Select-Object -Last 1; exit $LASTEXITCODE"])
        ways.append(f'cmd /s /c ""{qge.program}" check > out.txt & type out.txt & del out.txt"')    # one text: cmd has its own idea of quotes
    for way in ways:
        done = subprocess.run(way, cwd=folder, stdin=subprocess.DEVNULL, capture_output=True, timeout=TIMEOUT_S)
        expect(done.returncode == 0 and re.search(rb"^OK \d+ \.lua files?, ", done.stdout, re.M), f"{way} shows {done.stdout!r} {done.stderr!r}")
    return ["cmd" if isinstance(way, str) else Path(way[0]).stem for way in ways]


def play_fight(qge):
    """The template with a room: its bot wins, whoever does nothing falls, and a fight that was recorded ends in the same way again."""
    name = "fight"
    text = qge(f"new {name} --template room")
    folder = qge.folder / name
    made = {path.relative_to(folder).as_posix() for path in folder.rglob("*") if path.is_file()}
    wanted = {".qge/.gitignore", ".qge/program", "AGENTS.md", "CLAUDE.md", "project.qge", "main.lua", "scenes/hall.scene", "tests/start.play", "tests/dash.play", "tests/idle.play", "tests/win.lua"}
    expect(wanted <= made and all(f"  {file}" in text for file in made if not file.startswith(".qge/")), f"it made {sorted(made)}")
    guide = try_guide(qge, name)[1]
    empty = (qge.folder / "empty/AGENTS.md").read_text(encoding="utf-8").splitlines()
    lines = set(guide.splitlines())
    for start in ("Its full path", "2. ", "3. ", "4. ", "5. ", "The last line", "- `tests/", "- Everything that", "- `qge.random", "- `on_draw`", "- `qge check` and"):
        same_lines = [line for line in empty if line.startswith(start)]
        expect(len(same_lines) == 1 and same_lines[0] in lines, f"the guide for a room says it in other words: {start}")
    text = qge(f"play {name}")
    played = dict(re.findall(rf"^passed {name}/tests/([\w.]+): (\d+ ticks), .*", text, re.M))
    expect(played.keys() == {"start.play", "dash.play", "idle.play", "win.lua"} and text.endswith("OK 4 tests\n"), text)
    hash_ = re.search(r"win\.lua: .*, hash (\w+)", text)[1]
    same(qge(f"play {name}"), text, "the fight played twice")
    again = qge(f"play {name} --input .qge/replays/win.lua.replay")
    expect(f"{played['win.lua']}, 0 expectations, hash {hash_}\n" in again, "the recorded fight ends in another way: " + again)
    end = qge(f"state {name} --input tests/win.lua --path state")
    expect("state.over = true\n" in end and "state.falls = 0\n" in end, "the bot does not win: " + end)
    script = folder / "tests/idle.play"                      # and would it notice a hero who cannot fall?
    imp = folder / "things/imp.lua"
    whole = imp.read_text(encoding="utf-8")
    expect("  windup = " in whole, "things/imp.lua has no windup")
    imp.write_text(re.sub(r"\bspeed = [\d.]+", "speed = 0", whole, count=1), encoding="utf-8", newline="\n")
    expect("tick 1500: expect state.falls >= 1" in qge(f"play {name} --input {script.relative_to(folder).as_posix()}", 1), "enemies that do not walk are not noticed")
    imp.write_text(whole, encoding="utf-8", newline="\n")
    expect(qge(f"check {name}").startswith("OK "), "it is not whole again")
    return played["win.lua"]


def play_room(qge, sample, commands):
    shutil.copytree(sample, qge.folder / "room", ignore=shutil.ignore_patterns(".qge"))
    expect(re.match(r"OK \d+ \.lua files, 2 scenes, 0 tests written, 60 ticks without input\n", qge("check room")), "tests/projects/room is not right")
    (qge.folder / "room/tests").mkdir()
    (qge.folder / "room/tests/walk.play").write_text("1 move 0 1\n1 aim 0 9\n21 expect room.Zoe.y > -2\n30 press attack\n40 move 0 0\n60 down special\n61 up special\n61 expect count room.arrow == 1\n",
                                                     encoding="utf-8", newline="\n")
    text = qge("play room")
    expect("passed room/tests/walk.play: 61 ticks, 2 expectations, hash " in text, text)
    expect("room.Zoe = { x = " in qge("state room --at 5 --path room.hero"), "Zoe is not there")
    models = qge.folder / "room/assets/models"               # a figure with two animations
    models.mkdir(parents=True)
    subprocess.run([sys.executable, Path(__file__).resolve().parents[1] / "cook/check/make_test_model.py", models / "doll.glb"], check=True, stdout=subprocess.DEVNULL, timeout=TIMEOUT_S)
    text = qge("check room")
    expect("clips.txt was written: how long each animation of assets/models is\n" in text and
           "\n[doll]\nStrike = 0.5\nWalk = 1\n" in (qge.folder / "room/clips.txt").read_text(encoding="utf-8"), "nobody knows how long the animations are: " + text)
    expect("clips.txt" not in qge("check room"), "clips.txt was written twice")
    shutil.rmtree(models)                                    # only what came just now: the room has sounds of its own
    commands = [words for words in sorted(commands) if words.endswith(" room")]
    expect(commands == ["state --path room"], f"the guides name {commands} for a room")
    for words in commands:
        qge(words, folder=qge.folder / "room")
    seen = look_at_room(qge)
    scene = qge.folder / "room/scenes/cellar.scene"          # the game opens it late, and the mistake is found now
    whole = scene.read_text(encoding="utf-8")
    line = whole.split("\n").index("camera_turn = 45") + 1
    scene.write_text(whole.replace("camera_turn = 45", "camera_tunr = 45"), encoding="utf-8", newline="\n")
    expect(f"ERROR scenes/cellar.scene:{line}: " in qge("check room", 1), "nobody sees a wrong line in a scene")
    return seen


def play_climb(qge):
    """The template that is seen from the side: its bot gets to the end through three rooms, and would not if nobody could jump."""
    name = "climb"
    text = qge(f"new {name} --template side")
    folder = qge.folder / name
    made = {path.relative_to(folder).as_posix() for path in folder.rglob("*") if path.is_file()}
    wanted = {"AGENTS.md", "main.lua", "runner.lua", "rooms.lua", "map.lua", "scenes/cave.scene", "scenes/shaft.scene", "scenes/hall.scene", "tests/win.lua"}
    expect(wanted <= made and all(f"  {file}" in text for file in made if not file.startswith(".qge/")), f"it made {sorted(made)}")
    try_guide(qge, name)
    text = qge(f"play {name}")
    played = dict(re.findall(rf"^passed {name}/tests/([\w.]+): (\d+ ticks), .*", text, re.M))
    expect(played.keys() == {"start.play", "fall.play", "win.lua"} and text.endswith("OK 3 tests\n"), text)
    runner = folder / "runner.lua"
    whole = runner.read_text(encoding="utf-8")
    expect("leap(me, S.jump)" in whole, "runner.lua has no jump")
    runner.write_text(whole.replace("leap(me, S.jump)", "leap(me, 0.3)"), encoding="utf-8", newline="\n")
    expect("FAIL" in qge(f"play {name} --bot {name}/tests/win.lua", 1), "a hero who cannot jump is not noticed")
    runner.write_text(whole, encoding="utf-8", newline="\n")
    return played["win.lua"]


def play_pixels(qge):
    """The template in pixel art: its scripts draw exactly the images that lie in it, by hand and by script do not disturb each other, and style.txt is kept."""
    name = "pixel"
    qge(f"new {name} --template pixel")
    folder = qge.folder / name
    expect("images = square\n" in (folder / "project.qge").read_text(encoding="utf-8"), "its pixels are not square")
    try_guide(qge, name)
    expect(qge(f"play {name}").endswith("OK 3 tests\n"), "its tests")
    expect("WARNING" not in qge(f"check {name}"), "it does not keep to its own style.txt")
    text = qge(f"art {name} --check")
    count = re.fullmatch(r"OK all (\d+) images are what art/ draws\n", text)
    expect(count and int(count[1]) == len(list((folder / "assets/images").glob("*.png"))), text)

    qge(f"look {name} --out look/all.png")
    qge(f"look hero_strike {name} --out look/hero.png")
    for image in ("all", "hero"):
        expect(colours(pixels(qge.folder / f"look/{image}.png")[2]) > 60, f"look/{image}.png shows nothing")

    image, whole = folder / "assets/images/crawler@6x1.png", (folder / "assets/images/crawler@6x1.png").read_bytes()
    image.write_bytes((folder / "assets/images/gift@8x1.png").read_bytes())        # somebody has painted another one
    expect("crawler@6x1.png" in qge(f"art {name} --check", 1), "a changed image is not noticed")
    text = qge(f"art {name}")
    expect("--again" in text and image.read_bytes() != whole, "what somebody painted is gone: " + text)
    qge(f"art {name} --again")
    expect(image.read_bytes() == whole, "--again does not draw it again")
    beside = folder / "assets/images/crawler.sketch.png"                            # an image of its own, whose name only begins like that of the other
    beside.write_bytes(whole)
    text = qge(f"art {name} --only crawler --again")
    expect(beside.is_file() and "sketch" not in text, "it took another image away: " + text)
    beside.rename(folder / "assets/images/crawler@3x2.png")                         # and this one is the same image
    text = qge(f"art {name}", 1)
    expect("assets/images/crawler@3x2.png is there too, and would be the same image as crawler@6x1.png" in text, text)
    (folder / "assets/images/crawler@3x2.png").unlink()

    script = folder / "art/foes.lua"
    lua = script.read_text(encoding="utf-8")
    script.write_text(lua.replace('"slime2"', '"slime9"'), encoding="utf-8", newline="\n")
    text = qge(f"art {name}", 1)
    expect(re.search(r"ERROR art/foes\.lua:\d+: there is no colour slime9: slime goes from slime1, the darkest, to slime4\n", text) and image.read_bytes() == whole, text)
    script.write_text(lua, encoding="utf-8", newline="\n")

    style = folder / "style.txt"
    rules = style.read_text(encoding="utf-8")
    style.write_text(rules.replace("slime = #4a1d3e", "slime = #4a1d3f") + "size = 32x26\n", encoding="utf-8", newline="\n")
    text = qge(f"check {name}", 1)
    expect(re.search(r"ERROR assets/images/crawler: \d+ pixels have a colour that is not in the palette, .* The nearest is slime1\n", text) and "ERROR assets/images/hero_run: a picture is 52 x 44, and style.txt wants 32 x 26\n" in text, text)
    style.write_text(rules, encoding="utf-8", newline="\n")

    (folder / "art/thing.py").write_text("import qge\n", encoding="utf-8")
    qge.env["QGE_BLENDER"] = "/nowhere/blender"
    text = qge("blender art/thing.py pixel", 1)
    del qge.env["QGE_BLENDER"]
    expect("QGE_BLENDER is /nowhere/blender, and that is no Blender" in text, text)
    (folder / "art/thing.js").write_text("import { Figure } from 'qge';\n", encoding="utf-8")
    qge.env["QGE_BAKU"] = "/nowhere/ba"
    text = qge("blender art/thing.js pixel", 1)
    del qge.env["QGE_BAKU"]
    expect("QGE_BAKU is /nowhere/ba, and that is no Baku" in text, text)
    kit = Path(__file__).resolve().parents[2] / "kit/blender"           # the checks have neither program, so at least the two helpers offer the same
    python = re.findall(r"^    def ([a-z]\w*)\(", (kit / "qge.py").read_text(encoding="utf-8"), re.M)
    script = [one for one in re.findall(r"^  ([a-z]\w*)\(.*\) \{", (kit / "qge.js").read_text(encoding="utf-8"), re.M) if one not in ("constructor", "animate", "for", "if")]
    same(script, python, "qge.js and qge.py do not have the same functions")
    return int(count[1])


GUARD = """import { Figure } from 'qge';
import bpy from 'bpy';

const f = new Figure('guard', { steel: '#6d7a94', cloth: '#3f5aa6' });
f.bone('hips', [0, 0, 0.9]);
f.bone('chest', [0, 0, 1.1], 'hips');
f.pair('arm', [0.25, 0, 1.4], 'chest');
f.limb('chest', [0, 0, 1.0], [0, 0, 1.4], 0.16, 0.2, 'steel');
f.pair_limb('arm', [0.25, 0, 1.4], [0.3, 0, 1.0], 0.06, 0.05, 'cloth');
f.box('hips', [0, 0, 0.8], [0.3, 0.2, 0.3], 'cloth', { taper: 1.2 });
f.clip('wave', 1.0, { 0: { 'arm.l': 0 }, 0.5: { 'arm.l': [160, 0, 20] }, 1: { 'arm.l': 0 } });
f.clip('nod', 0.5, { 0: {}, 0.5: { chest: 10 }, 1: {} });
console.log('arms', 2);
"""
NICHE = """import bpy from 'bpy';
import { material } from 'qge';

bpy.ops.mesh.primitive_cube_add({ size: 1 });
const wall = bpy.context.object;
wall.data.materials.append(material('stone', '#6d7a94'));
bpy.ops.mesh.primitive_cube_add({ size: 0.5, location: [0, -0.5, 0] });
const hole = bpy.context.object;
hole.hide_render = true;
const cut = wall.modifiers.new('cut', 'BOOLEAN');
cut.object = hole;
cut.operation = 'DIFFERENCE';
await ba.session.save({ path: 'niche.blend' });
"""


def glb(path):
    data = path.read_bytes()
    return json.loads(data[20:20 + struct.unpack_from("<I", data, 12)[0]])


def triangles(model):
    return sum(model["accessors"][part["indices"]]["count"] // 3 for mesh in model["meshes"] for part in mesh["primitives"])


def baku(program, folder, version):
    """Models by `qge blender` with the Baku that `./check baku` fetched: a figure, a wall with a niche, the same wall as a .blend, and two mistakes."""
    qge = Shell(program, folder)
    for name in ("QGE_BAKU", "QGE_BLENDER"):
        qge.env.pop(name, None)
    qge("new game --template pixel")
    game = folder / "game"
    (game / "art/guard.js").write_text(GUARD, encoding="utf-8", newline="\n")
    text = qge("blender art/guard.js game")
    expect(text.startswith(f"arms 2\nbaku {version}, 1 object\nOK art/models/guard.glb, "), text)
    model = glb(game / "art/models/guard.glb")
    lengths = {one["name"]: round(max(model["accessors"][part["input"]]["max"][0] for part in one["samplers"]), 3) for one in model["animations"]}
    same((triangles(model), len(model["skins"][0]["joints"]), lengths), (372, 4, {"wave": 1.0, "nod": 0.5}), "the figure: triangles, joints and animations")
    expect("model guard: " in qge("look guard game --clip wave"), "qge cannot look at the figure")

    (game / "niche.js").write_text(NICHE, encoding="utf-8", newline="\n")
    qge("blender niche.js game")
    model = glb(game / "assets/models/niche.glb")
    same((len(model["meshes"]), triangles(model)), (1, 28), "a wall with a niche: what cuts it out is no part of it")
    shutil.move(folder / "niche.blend", game / "again.blend")       # Baku saves from where it was started
    expect(f"baku {version}, 1 object" in qge("blender again.blend game"), "a .blend does not go to Baku")
    same(triangles(glb(game / "assets/models/again.glb")), 28, "the .blend has another shape than its script")

    (game / "art/guard.js").write_text(GUARD.replace("'arm', [0.25, 0, 1.4], [0.3", "'leg', [0.25, 0, 1.4], [0.3"), encoding="utf-8", newline="\n")
    text = qge("blender art/guard.js game", 1)
    expect("ERROR art/guard.js:9: Error: there is no bone leg.l. There are hips, chest, arm.l, arm.r\n" in text, text)
    (game / "niche.js").write_text("const a = ;\n", encoding="utf-8", newline="\n")
    expect("ERROR niche.js:1: SyntaxError: " in qge("blender niche.js game", 1), "a mistake in the language has no line")
    print(f"  a figure with bones and animations, a cut-out and a .blend became models, in {qge.count} calls")


def play_border(qge, sample):
    """The second desk: a passport with a photo and two pages, papers that are small on a counter, a stamp that is an image. A bot judges three visitors."""
    shutil.copytree(sample, qge.folder / "border", ignore=shutil.ignore_patterns(".qge"))
    border = qge.folder / "border"
    text = qge("check border")
    same(text, "OK 3 .lua files, 2 documents, 2 tests written, 60 ticks without input\n", "tests/projects/border is not right")
    text = qge("play border")
    expect("passed border/tests/shift.lua: " in text and "passed border/tests/mistake.play: " in text, text)
    same(qge("state border --input tests/shift.lua --path state.right"), "played by border/tests/shift.lua\nstate.right = 3\nOK tick 871, 1 value\n", "how the shift ends")

    # The visitor in the window, the small passport on the counter with its photo, and the lens over it.
    pink = lambda rows: sum(row[x] > 200 and row[x + 1] < 90 and row[x + 2] > 180 for row in rows for x in range(0, len(row), 3))
    (border / "lens.play").write_text("80 mouse 808 420\n81 key space down\n85 end\n")
    for number, words in enumerate(("--at 80", "--input lens.play", "--input tests/shift.lua --at 463")):
        text = qge(f"shot border {words} --size 1920x1080 --out look/border{number}.png")
        rows = pixels(qge.folder / f"look/border{number}.png")[2]
        expect("WARNING" not in text and pink(rows) == 0 and colours(rows) > 300, f"border {words}: {colours(rows)} colours, {pink(rows)} pink pixels\n{text}")

    # The passport alone on the desk: its first side, the second one stamped, and the first again, without the stamp.
    (border / "turn.play").write_text("100 drag 860 422 860 780 15\n130 mouse 1700 1000\n150 click 860 780\n165 click 860 780 right\n170 mouse 1700 1000\n180 click 860 780\n185 mouse 1700 1000\n200 end\n")
    def part(at, x, y, w, h):
        qge(f"shot border --input turn.play --at {at} --size 1920x1080 --out look/side.png")
        return [row[x * 3:(x + w) * 3] for row in pixels(qge.folder / "look/side.png")[2][y:y + h]]
    red = lambda rows: sum(row[x] > 80 and row[x + 1] < 70 and row[x + 2] < 70 for row in rows for x in range(0, len(row), 3))
    green = lambda rows: sum(row[x + 1] > row[x] + 25 and row[x + 1] > row[x + 2] + 5 for row in rows for x in range(250 * 3, len(row), 3))       # beside the photo
    first, second, again = (part(at, 560, 570, 600, 420) for at in (145, 175, 195))
    expect(red(first) > 20000 and red(second) < 100, f"turned pages: {red(first)} and {red(second)} pixels of the red bar")
    expect(green(second) > 1000 and green(first) < 100, f"a stamp on its page: {green(first)} and {green(second)} green pixels")
    expect(again == first, "the first side is not the same after the second was stamped")
    text = qge("state border --input turn.play --at 175 --path desk.papers[2]")
    expect("desk.papers[2].page = 2\n" in text and 'desk.papers[2].stamps[1].art = "admitted"\n' in text, text)

    passport = border / "documents/passport.doc"             # another picture of a sheet, and a photo that looks the other way
    whole = passport.read_text(encoding="utf-8")
    other = lambda a, b: sum(abs(p - q) for one, two in zip(a, b) for p, q in zip(one, two)) / sum(len(row) for row in a)
    arms, photo = part(145, 578, 574, 56, 56), part(145, 598, 668, 184, 230)
    passport.write_text(whole.replace("frame = 0", "frame = 1").replace("name = photo\n", "name = photo\nflip = yes\n"), encoding="utf-8", newline="\n")
    plain = part(145, 598, 668, 184, 230)
    turned = [b"".join(bytes(row[x:x + 3]) for x in range(len(row) - 3, -1, -3)) for row in plain]
    expect(other(arms, part(145, 578, 574, 56, 56)) > 3, "every picture of a sheet looks the same")
    expect(other(photo, turned) < 0.2 and other(photo, plain) > 0.5, f"flip = yes does not turn a photo around: {other(photo, turned):.2f} and {other(photo, plain):.2f}")
    passport.write_text(whole, encoding="utf-8", newline="\n")

    (border / "assets/images/arms@2x1.png").unlink()        # both documents have it
    text = qge("check border")
    expect('WARNING documents/passport.doc:21: there is no image "arms" in assets/images' in text, text)
    qge("shot border --at 80 --size 1920x1080 --out look/border.png")
    expect(pink(pixels(qge.folder / "look/border.png")[2]) > 300, "an image that nobody has is not to be seen")
    return "a bot judges three visitors at the border, whose photos, pages and stamps are to be seen"


def look_at_room(qge):
    """The picture of a room: the same at every size and in every part, with models and images of its own."""
    room = qge.folder / "room"
    shot = "shot room --input walk.play --at 40"
    text = qge(f"{shot} --size 1920x1080 --out look/room.png")
    if "there is no graphics card" in text:
        return "no picture of it was looked at, for there is no graphics card here"
    same(text, "played by room/tests/walk.play\nlook/room.png\nOK tick 40, 1920x1080, about 2691 tokens\n", "a picture of a room")
    whole = pixels(qge.folder / "look/room.png")[2]
    expect(colours(whole) > 500, f"the room has only {colours(whole)} colours")
    qge(f"{shot} --crop 0,540,960,540 --out look/part.png")  # with the bar that on_draw makes
    part = pixels(qge.folder / "look/part.png")[2]
    expect(part == [row[:960 * 3] for row in whole[540:]], "a part of a room is not what the whole picture shows there")
    text = qge(f"{shot} --crop 912,492,96,96 --out look/small.png")
    expect("at most 2 times" in text and pixels(qge.folder / "look/small.png")[:2] == (192, 192), text)
    text = qge(f"{shot} --cpu --out look/slow.png")
    expect("\nWARNING --cpu draws only papers" in text and colours(pixels(qge.folder / "look/slow.png")[2]) < 200, text)

    def much_of(is_it):                                      # what part of the picture around Zoe, whom the camera follows
        qge(f"{shot} --crop 480,270,960,540 --size 320x180 --out look/near.png")
        rows = pixels(qge.folder / "look/near.png")[2]
        return sum(is_it(row[x], row[x + 1], row[x + 2]) for row in rows for x in range(0, len(row), 3)) / (320 * 180)

    pink = lambda r, g, b: r > 200 and g < 90 and b > 180
    green = lambda r, g, b: g > 60 and g > 2 * r and g > 2 * b
    arena = room / "scenes/arena.scene"
    text = arena.read_text(encoding="utf-8")
    expect(much_of(pink) < 0.0001 and much_of(green) < 0.0001, "the room had these colours before")
    arena.write_text(text + "\n[thing]\nsprite = leaf\nsprite_way = lies\nsprite_height = 3\nat = 0 0 0.05\n", encoding="utf-8", newline="\n")
    expect(much_of(pink) > 0.01, "an image that nobody has is not to be seen")
    (room / "assets/images").mkdir(parents=True)
    (room / "assets/images/leaf.png").write_bytes(png(16, 16, (40, 220, 60)))
    expect("WARNING" not in qge("check room"), "the image was not cooked")
    expect(much_of(pink) < 0.0001 and much_of(green) > 0.01, "an image of the project is not to be seen")
    arena.write_text(text, encoding="utf-8", newline="\n")
    return "its picture shows the same at every size, and an image of its own"


# ---- the faults that the review of order 009 found, by their number there (docs/work/009-review.md) ----
SMALL = """local game = {}
game.docs = { card = { w = 400, h = 300, items = { { text = "HERE", x = 20, y = 20, size = 30 } } } }
function game.new_state() return { ticks = 0, clicks = 0 } end
function game.on_start(state) end
function game.on_tick(state, input)
  state.ticks = state.ticks + 1
  if input.pressed then state.clicks = state.clicks + 1 end
end
function game.on_draw(state) qge.draw_text("ticks " .. state.ticks, 100, 100, 40) end
return game
"""


ROOM = """local Hero = { hp = 5, reach = 1.5, mood = "calm", blow = { push = 9, names = { "a", "b" } }, speed = 3, model = "capsule" }
Hero.__index = Hero
function Hero.hurt(me) me.hp = me.hp - 1 end
function Hero.on_tick(me, state)
  if state.ticks == 10 then me:hurt() end
  if state.ticks == 12 then me.hp, me.blow = nil, { push = 1 } end
end
local game = { kinds = { hero = Hero } }
function game.new_state() return { ticks = 0, long = string.rep("x", 200) .. " the end", clear = "" } end
function game.on_start(state) qge.spawn("hero", 0, 0, { name = "Zoe" }) end
function game.on_tick(state) state.ticks = state.ticks + 1 end
return game
"""


def small_game(qge, name, **files):
    """A game with nothing in it but what the test needs. main_lua="..." and tests_a_play="..." are its files."""
    folder = qge.folder / name
    for file, text in {"main_lua": SMALL, **files}.items():
        parts = file.rsplit("_", 1)
        path = folder / (parts[0].replace("_", "/") + "." + parts[1])
        path.parent.mkdir(parents=True, exist_ok=True)
        if isinstance(text, str):
            text = text.encode("utf-8")
        path.write_bytes(text)
    return folder


def fault_1(qge):
    """The tests of the project, whatever lies in the folder where somebody stands."""
    here = small_game(qge, "here", tests_start_play="5 expect state.ticks == 5\n")
    small_game(qge, "there", tests_start_play="5 expect state.ticks == 6\n")
    text = qge("play ../there", 1, folder=here)
    expect(text.startswith("ERROR ../there/tests/start.play:1: tick 5: expect state.ticks == 6: it is 5\n"), text)
    (qge.folder / "there/tests/start.play").write_text("5 clik 1 1\n")
    expect("ERROR ../there/tests/start.play:1: " in qge("check ../there", 1, folder=here), "check reads the test of another game")
    (qge.folder / "there/tests/start.play").write_text("7 end\n")
    text = qge("state ../there --input tests/start.play --path state.ticks", folder=here)      # from here comes first, and it says so
    same(text, "played by tests/start.play\nstate.ticks = 5\nOK tick 5, 1 value\n", "state says who played")
    text = qge("state ../there --input start.play --path state.ticks", folder=here)
    same(text, "played by ../there/tests/start.play\nstate.ticks = 7\nOK tick 7, 1 value\n", "state says who played")


def fault_2(qge):
    """Saving and loading is tried with everything that was played, also with a recording."""
    late = SMALL.replace("local game = {}", "local game = {}\nlocal lost = 0").replace("  if input.pressed", "  lost = lost + 1\n  if state.ticks > 4000 then state.seen = lost end\n  if input.pressed")
    small_game(qge, "late", main_lua=late, tests_long_play="4100 end\n")
    expect(", drawing, saving and loading tried with the first 3600, --all tries every one, " in qge("play late"), "play does not say what it left out")
    text = qge("play late --all", 1)
    expect("ERROR the game is not the same after saving and loading: script state differs at tick 4001 " in text, text)
    clicked = SMALL.replace("local game = {}", "local game = {}\nlocal lost = 0").replace("state.clicks = state.clicks + 1", "state.clicks = state.clicks + 1 lost = lost + 1 state.seen = lost")
    folder = small_game(qge, "clicked", main_lua=clicked, tests_click_play="20 click 5 5\n40 click 5 5\n60 end\n")
    qge("play clicked", 1)
    recording = next(folder.rglob("*.replay")).relative_to(folder).as_posix()
    text = qge(f"play clicked --input {recording}", 1)
    expect("ERROR the game is not the same after saving and loading: script state differs at tick 40 " in text, "a recording is not tried: " + text)


def fault_3(qge):
    """Every test is played, or somebody says that they are too many."""
    folder = small_game(qge, "many", tests_first_play="2 expect state.ticks == 3\n")
    for i in range(110):                                     # more than 16 KB of names
        (folder / f"tests/{'x' * 190}{i}.play").write_text("1 end\n")
    (folder / "tests/bot.lua").write_text('return function() return "end" end\n')
    text = qge("play many --all", 1)
    expect(text.endswith("FAIL 1 of 112 tests did not pass\n"), text[-300:])
    for i in range(110, 330):
        (folder / f"tests/{'x' * 190}{i}.play").write_text("1 end\n")
    wrong = "ERROR many/tests: there are more .play files than QGE can list: their names together may have 65535 bytes. Move some of them away, or make the names shorter\n"
    same(qge("play many", 1), wrong + "FAIL nothing was played\n", "too many tests")
    expect(qge("check many", 1).startswith(wrong), "check says nothing about too many tests")
    folder = small_game(qge, "rooms")
    (folder / "scenes").mkdir()
    for i in range(513):
        (folder / f"scenes/r{i}.scene").write_text("qge scene 2\n")
    wrong = "ERROR scenes has 513 files, with 5533 bytes of names, and the game does not see all of them: 512 files and 32767 bytes are the most\n"
    same(qge("state rooms", 1), wrong + "FAIL the game does not load\n", "too many scenes")
    expect(qge("check rooms", 1).startswith(wrong), "check says nothing about too many scenes")
    (folder / "scenes/r512.scene").rename(folder / f"scenes/{'y' * 60}.scene")
    (folder / "scenes/r511.scene").unlink()
    expect(f"ERROR scenes/{'y' * 60}.scene: this name is too long. 57 letters are the most\n" in qge("check rooms", 1), "a long name is not seen")
    shutil.rmtree(folder / "scenes")
    cooked = folder / ".qge/cooked/models"
    cooked.mkdir(parents=True)
    for i in range(513):
        (cooked / f"m{i}.blob").write_bytes(b"")
    expect("ERROR assets/models has 513 files, " in qge("play rooms --ticks 2", 1), "too many models")
    folder = small_game(qge, "crowd")
    (folder / "assets/images").mkdir(parents=True)
    for i in range(1025):
        (folder / f"assets/images/i{i}.png").write_bytes(png(4, 4, (i % 256, i // 256, 3)))
    expect(qge("check crowd", 1).startswith("ERROR assets/images has 1025 files, "), "the first check says nothing about too many images")


def fault_4(qge):
    """--out writes over nothing that qge has not made itself."""
    folder = small_game(qge, "out", tests_start_play="5 end\n", assets_images_face_png=png(16, 16, (1, 2, 3)), notes_replay="not a recording")
    before = {path: path.read_bytes() for path in folder.rglob("*") if path.is_file()}
    for words in ("play out --ticks 5 --out out/main.lua", "play out --ticks 5 --out out/tests/start.play", "play out --ticks 5 --out out/notes.replay", "play out --ticks 5 --out out/assets",
                  "shot out --cpu --out out/main.lua", "shot out --cpu --out out/assets/images/face.png", "shot out --cpu --out out/.png"):
        text = qge(words, 2)
        expect(text.startswith("ERROR --out ") and text.count("\n") == 2, text)
    expect({path: path.read_bytes() for path in before} == before, "a file was replaced")
    for words, file in (("play out --ticks {} --out out/mine/a.replay", "a.replay"), ("shot out --cpu --at {} --out out/mine/a.png", "a.png")):
        qge(words.format(5))
        first = (folder / "mine" / file).read_bytes()
        qge(words.format(9))                                 # its own it may replace
        expect((folder / "mine" / file).read_bytes() != first, f"{file} was not replaced")


def fault_5(qge):
    """A text that nobody can see is not drawn."""
    shows = 'qge.draw_text("ticks " .. state.ticks, 100, 100, 40)'
    lines = "".join(f"qge.draw_text({words}) " for words in (
        '"clear", 100, 100, 40, 0xFFFFFF0F', '"faint", 100, 200, 40, 0xFFFFFF10', '"right", 1920, 100, 40', '"below", 100, 1080, 40', '"left", -900, 100, 40', '"above", 100, -900, 40',
        '"edge", -20, -10, 40'))
    seen = "3 expect drawn \"faint\"\n3 expect drawn \"edge\"\n" + "".join(f'3 expect not drawn "{word}"\n' for word in ("clear", "right", "below", "left", "above"))
    small_game(qge, "hidden", main_lua=SMALL.replace(shows, lines), tests_seen_play=seen)
    expect(", 7 expectations, " in qge("play hidden"), "not all were looked at")
    wrong = "local PALE <const> = 0xFFCC00\n" + SMALL.replace(shows, 'qge.draw_text("a", 1, 1, 40, 0xFFCC00) qge.draw_rect(1, 1, 5, 5, PALE) qge.draw_rect(1, 1, 5, 5, 0) qge.draw_rect(1, 1, 5, 5, 0xFFCC00FF)')
    small_game(qge, "clear", main_lua=wrong)
    text = qge("check clear")
    clear = "this colour cannot be seen. Colours are 0xRRGGBBAA, and the last two digits, 00, are how solid it is: write 0xFFCC00FF"
    expect(f"WARNING main.lua:1: PALE = 0xFFCC00: {clear}\nWARNING main.lua:10: 0xFFCC00: {clear}\nOK " in text, text)


def fault_6(qge):
    """nil is nothing, and a long text is compared whole."""
    small_game(qge, "nil", main_lua=ROOM, tests_nil_play="3 expect room.Zoe.parent == nil\n3 expect room.Zoe.nothing == nil\n3 expect state.long has \"the end\"\n"
               f'3 expect state.long == "{"x" * 200} the end"\n3 expect state.long ~= "{"x" * 200} the End"\n')
    qge("play nil")
    (qge.folder / "nil/tests/nil.play").write_text("3 expect room.Zoe.parent ~= nil\n3 expect state.long == \"x\"\n")
    text = qge("play nil", 1)
    expect(text.startswith("ERROR nil/tests/nil.play:1: tick 3: expect room.Zoe.parent ~= nil: it is nil\n"), text)
    expect(f'expect state.long == "x": it is "{"x" * 150}"...\n' in text and "2 of 2 expectations were wrong" in text, text)
    expect(f'state.long = "{"x" * 150}"...\n' in qge("state nil"), "a short text does not say so")


def fault_14(qge):
    """A thing has what its kind has, as in Lua, for state, for expect and for a bot."""
    small_game(qge, "kinds", main_lua=ROOM, tests_kind_play="3 expect room.Zoe.hp == 5\n3 expect room.Zoe.blow.push == 9\n3 expect count room.Zoe.blow.names == 2\n3 expect room.Zoe.hurt == nil\n"
               "11 expect room.Zoe.hp == 4\n13 expect room.Zoe.hp == 5\n13 expect room.Zoe.blow.push == 1\n13 expect room.Zoe.blow.names == nil\n",
               tests_bot_lua='return function(state, tick)\n  local zoe = qge.find("Zoe")\n  if tick == 5 and zoe.hp == 5 and zoe.blow.push == 9 then return "expect room.Zoe.hp == 5" end\n  if tick > 5 then return "end" end\nend\n')
    expect(", 1 expectation, " in qge("play kinds"), "the bot does not see the kind")
    text = qge("state kinds --at 3 --path room.Zoe")
    expect('room.Zoe.blow.names[1] = "a" (kind)\nroom.Zoe.blow.names[2] = "b" (kind)\nroom.Zoe.blow.push = 9 (kind)\nroom.Zoe.hp = 5 (kind)\n' in text, text)
    expect("hurt" not in text and "__index" not in text and "function" not in text and text.count("model") == 1, text)
    expect("count room.hero = 1 (kind: hp = 5, mood = \"calm\", reach = 1.5, speed = 3)\n" in qge("state kinds --at 3"), "the kind has no line")
    text = qge("state kinds --at 11 --path room.Zoe")
    expect("room.Zoe.hp = 4\n" in text and "room.Zoe.hp = 5" not in text, text)
    expect("room.Zoe.hp = 4, was 5\n" in qge("state kinds --at 11 --diff 3"), "a change of what the kind gave")
    expect("room.Zoe.hp = 5, was 4\n" in qge("state kinds --at 13 --diff 11"), "a change back to what the kind gives")
    same(qge("state kinds --at 3 --path room.Zoe.blow.pusch", 1), "ERROR room.Zoe.blow.pusch does not exist in this tick. Did you mean room.Zoe.blow.push?\nFAIL nothing to show in tick 3\n", "near")


def fault_7(qge):
    """What a scene says and nobody hears, also in a room that nobody has entered."""
    late = ("qge scene 2\n[scene]\ncamera_follow = Zeo\n[thing]\nname = Zoe\nkind = hero\nat = 0 0 0\nspeed = 4\n[things]\nat = 1 -1 1\n[thing]\nname = tree\nmodel = tree\nposition = 1 2 3\n"
            "[thing]\nmodel = face\nposition = 4 5 6\n[thing]\nsprite = face\nluck = 7\n[thing]\nkind = ghost\n[thing]\nmodel = boxx\n")
    room = ROOM.replace("kinds = { hero = Hero }", 'kinds = { hero = Hero, ghost = { model = "ghoul" } }')
    small_game(qge, "scenes", main_lua=room, scenes_late_scene=late, assets_images_face_png=png(16, 16, (1, 2, 3)))
    text = qge("check scenes")
    shapes = "Without a file there are box, sphere, cylinder, cone, capsule, plane and wedge"
    same(text[:text.index("OK ")], "".join(f"WARNING scenes/late.scene:{line}\n" for line in (
        "9: QGE does not know [things], so nothing under it does anything. Did you mean [thing]?",
        '3: the camera follows "Zeo", and nobody in this room has such a name or kind. Did you mean Zoe?',
        "14: no script reads the field position. The place is at = x y z",
        "20: no script reads the field luck, so it does nothing",
        f'13: there is no model "tree" in assets/models. A pink box stands there. {shapes}',
        f'16: there is no model "face" in assets/models. A pink box stands there. {shapes}',
        f'22: there is no model "ghoul" in assets/models. A pink box stands there. {shapes}',
        '24: there is no model "boxx" in assets/models. A pink box stands there. Did you mean "box"?')), "what a scene says in vain")
    small_game(qge, "scenes", main_lua=room.replace('"calm"', '"Zeo", luck = 1 --[[ me.position ]]'), scenes_late_scene=late.replace("tree\n", "box\n").replace("face\n", "box\n", 1).replace("ghost", "hero").replace("boxx", "box").replace("[things]", "[thing]"))
    same(qge("check scenes"), "OK 1 .lua file, 1 scene, 0 tests written, 60 ticks without input\n", "a scene without mistakes")


def fault_8(qge):
    """A field of state that is read and that nobody ever sets."""
    reads = SMALL.replace("  if input.pressed", "  if state.clics == 3 or state.debug then state.over = state.clics end\n  if input.pressed")
    small_game(qge, "reads", main_lua=reads)
    near = "WARNING main.lua:7: state.clics is read here, and nothing ever sets it. Did you mean state.clicks?\n"
    same(qge("check reads"), near + "WARNING main.lua:7: state.debug is read here, and nothing ever sets it\nOK 1 .lua file, 0 tests written, 60 ticks without input\n", "fields that nobody sets")
    small_game(qge, "reads", main_lua=reads.replace("  if state.clics", "  game.fill(state)\n  if state.clics").replace("return game", "function game.fill(all) for _, k in ipairs { \"debug\" } do all[k] = 1 end end\nreturn game"))
    same(qge("check reads"), near.replace(":7:", ":8:") + "OK 1 .lua file, 0 tests written, 60 ticks without input\n", "a function could have set the other one")


def fault_9(qge):
    """A script and a bot of the same name have a recording each."""
    folder = small_game(qge, "names", tests_start_play="5 end\n", tests_start_lua='return function(state, tick) if tick > 8 then return "end" end end\n')
    text = qge("play names")
    expect(", replay names/.qge/replays/start.play.replay\n" in text and ", replay names/.qge/replays/start.lua.replay\n" in text, text)
    for ending, ticks in ("play", 5), ("lua", 9):
        expect(f"{ticks} ticks, 0 expectations, hash " in qge(f"play names --input .qge/replays/start.{ending}.replay"), "the recording of another one")
    expect(len(list(folder.rglob("*.replay"))) == 2, "more recordings than games")


def fault_10(qge):
    """No warning hides an error, and errors come first."""
    folder = small_game(qge, "loud", main_lua="".join(f"local C{i} <const> = 0xFFCC00\n" for i in range(12))
                        + SMALL.replace("on_draw(state)", "on_draw(state) " + " ".join(f"qge.draw_rect(1, 1, 5, 5, C{i})" for i in range(12)) + ' if state.ticks > 100 then qge.play "bing" end'))
    lines = qge("check loud", 1).splitlines()
    expect(lines[0].startswith('ERROR main.lua:21: there is no sound "bing"') and all(line.startswith("WARNING main.lua:") for line in lines[1:9]) and lines[9:] == ["... 4 more, use --all", "FAIL 1 mistake in 1 .lua file and 0 tests"], "\n".join(lines))
    lines = qge("check loud --all", 1).splitlines()
    expect(len(lines) == 14 and lines[0].startswith("ERROR ") and lines[12].startswith("WARNING "), "\n".join(lines))
    (folder / "main.lua").write_text((folder / "main.lua").read_text().replace("return game", 'function game.more() ' + "qge.nothing() " * 9 + " end\nreturn game"))
    text = qge("check loud", 1)
    expect(text.count("\nWARNING ") == 8 and len(re.findall("^ERROR ", text, re.M)) == 8 and "\n... 6 more, use --all\nFAIL 10 mistakes " in text, text)


def fault_11(qge):
    """What a person on Windows writes is right."""
    folder = small_game(qge, "windows", tests_start_play="5 end\n", tests_b_lua='return function(state, tick) return "end" end\n', fix_lua="return { random = function(n) return n end }\n")
    for words in ("--input tests\\start.play", "--bot tests\\b.lua", "--bot windows\\tests\\b.lua", "--input .\\windows\\tests\\start.play --out windows\\kept\\a.replay"):
        qge(f"play windows {words}")
    expect((folder / "kept/a.replay").exists(), "--out went elsewhere")
    qge(".\\windows\\".join(["check ", ""]))
    for file, text in (("tests/start.play", "5 expect state.ticks == 5\n"), ("tests/b.lua", (folder / "tests/b.lua").read_text()), ("main.lua", SMALL)):
        (folder / file).write_bytes(b"\xef\xbb\xbf" + text.replace("\n", "\r\n").encode())      # Set-Content -Encoding utf8
    expect(", 1 expectation, " in qge("play windows"), "a mark in front of a file is no part of it")
    for file, text in (("tests/start.play", "5 end\n"), ("main.lua", SMALL), ("scenes/a.scene", "qge scene 2\n")):
        whole = (folder / file).read_bytes() if (folder / file).exists() else None
        (folder / file).parent.mkdir(exist_ok=True)
        (folder / file).write_bytes(b"\xff\xfe" + text.encode("utf-16-le"))               # what > and Out-File write
        shown = f"windows/{file}" if file.startswith("tests") else file
        text = qge("check windows", 1)
        expect(f"ERROR {shown}:1: this file is UTF-16, and QGE reads UTF-8. In PowerShell: (Get-Content \"{shown}\") | Set-Content \"{shown}\" -Encoding utf8\n" in text and text.count("ERROR") == 1, text)
        (folder / file).write_bytes(whole) if whole else (folder / file).unlink()
    (folder / "main.lua").write_text(SMALL.replace("local game = {}", 'local game = {}\nlocal math = require "fix"').replace("  if input.pressed", "  state.luck = math.random(5)\n  if input.pressed"))
    qge("check windows")
    if os.name == "nt":                                      # a program whose folder has letters that PowerShell 5 reads in another way unless one says how
        import _winapi
        strange = qge.folder / "Gr\u00f6\u00dfe \u00fc"
        _winapi.CreateJunction(str(Path(qge.program).parent), str(strange))
        try:
            small = Shell(str(strange / Path(qge.program).name), qge.folder)
            small("new umlaut")
            try_shells(small, "umlaut", (qge.folder / "umlaut/AGENTS.md").read_text(encoding="utf-8"))
        finally:
            os.rmdir(strange)                                # the link, not what it leads to


def fault_12(qge):
    """Six at once make the assets of one game ready one after the other. Who is killed holds nobody up."""
    folder = small_game(qge, "together")
    (folder / "assets/images").mkdir(parents=True)
    for i in range(40):
        (folder / f"assets/images/i{i}.png").write_bytes(png(400, 400, (i, 2, 3)))
    command = [qge.program, "check", "together"]
    with subprocess.Popen(command, cwd=qge.folder, stdout=subprocess.PIPE) as first:                    # it is killed while it cooks, as Ctrl+C does it
        time.sleep(0.3)
        first.kill()
    everybody = [subprocess.Popen(command, cwd=qge.folder, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE) for _ in range(6)]
    texts = [one.communicate(timeout=TIMEOUT_S)[0].decode() for one in everybody]
    for text in texts:
        same(text, "OK 1 .lua file, 0 tests written, 60 ticks without input\n", "six at once: " + str(texts))
    folder = small_game(qge, "loud", main_lua=SMALL.replace("state.clicks = state.clicks + 1", 'qge.play("bing")'))
    (folder / "assets/sounds").mkdir(parents=True)
    (folder / "assets/sounds/bing.wav").write_bytes(b"RIFF nonsense")
    for _ in range(2):                                       # a check that ends early gives the lock back, and says nothing false about the sound
        started = time.monotonic()
        same(qge("check loud", 1), "ERROR assets/sounds/bing.wav: is not a WAV file\nFAIL 1 mistake in 1 .lua file and 0 tests\n", "a sound that cannot be used")
        expect(time.monotonic() - started < 25, "the lock was not given back")
    with wave.open(str(folder / "assets/sounds/bing.wav"), "wb") as sound:
        sound.setparams((1, 2, 48000, 0, "NONE", ""))
        sound.writeframes(bytes(9600))
    same(qge("check loud"), "OK 1 .lua file, 0 tests written, 60 ticks without input\n", "a sound that is new")


def fault_13(qge):
    """A second of the game without input is without input."""
    small_game(qge, "touchy", main_lua=SMALL.replace("state.clicks = state.clicks + 1", "error(\"touched\")"), tests_z_play="3 click 5 5\n9 end\n")
    same(qge("check touchy"), "OK 1 .lua file, 1 test written, 60 ticks without input\n", "check plays a test")


def fault_15(qge):
    """Chinese and Japanese: the letters come from what the files say, also without a folder of assets, and go away again."""
    text = "\u65e5\u672c\u306e\u76f4\u3002"
    folder = small_game(qge, "letters")
    (folder / "main.lua").write_text(SMALL.replace("return game", f'function game.on_draw(state) qge.draw_text("{text}", 100, 100, 60) end\nreturn game'), encoding="utf-8")
    text = qge("shot letters --cpu --out letters/before.png")
    expect("WARNING there are letters in it that show as empty boxes" in text, text)
    same(qge("check letters"), "OK 1 .lua file, 0 tests written, 60 ticks without input\n", "Japanese in a script")
    blob = folder / ".qge/cooked/letters.blob"
    expect(0 < blob.stat().st_size < 100000, "the letters of five characters")
    text = qge("shot letters --cpu --out letters/ja.png")
    expect("WARNING" not in text, text)
    (folder / "languages").mkdir()
    (folder / "languages/zh-CN.txt").write_text(f"qge language 1 \u7b80\u4f53\u4e2d\u6587\n\u65e5\u672c\u306e\u76f4\u3002 = \u65e5\u672c\u306e\u76f4\u3002\n", encoding="utf-8")
    same(qge("check letters").splitlines()[-1], "OK 1 .lua file, 0 tests written, 60 ticks without input", "with a translation")
    qge("shot letters --cpu --language zh-CN --out letters/zh.png")
    pictures = [pixels(folder / name) for name in ("before.png", "ja.png", "zh.png")]
    expect(pictures[0] != pictures[1] and pictures[1] != pictures[2], "Chinese writes the third of these letters in another way")
    (folder / "main.lua").write_text(SMALL.replace("return game", "-- \U00020021\nreturn game"), encoding="utf-8")
    text = qge("check letters")
    expect("WARNING QGE has no letter \U00020021 (U+20021), it shows as an empty box" in text, text)
    shutil.rmtree(folder / "languages")
    (folder / "main.lua").write_text(SMALL, encoding="utf-8")
    qge("check letters")
    expect(not blob.exists(), "nobody needs these letters any more")


FAULTS = [fault_1, fault_2, fault_3, fault_4, fault_5, fault_6, fault_7, fault_8, fault_9, fault_10, fault_11, fault_12, fault_13, fault_14, fault_15]


def check(program, folder, sample_room, sample_border):
    qge = Shell(program, folder)
    named = set()
    for name, files, docs in (("empty", ["main.lua"], "card"), ("desk", ["docs.lua", "documents/slip.doc", "main.lua", "shift_data.lua"], "directory, slip")):
        text = qge(f"new {name} --template {name}")
        made = sorted(path.relative_to(folder / name).as_posix() for path in (folder / name).rglob("*") if path.is_file())
        expect(made == sorted([".qge/.gitignore", ".qge/program", "AGENTS.md", "CLAUDE.md", "project.qge", "tests/start.play", *files]), f"it made {made}")
        expect(all(f"  {file}" in text for file in made if not file.startswith(".qge/")), text)
        commands, guide = try_guide(qge, name)
        named.update(commands)
        play_it(qge, name)
        broken = break_it(qge, name, docs)
        shells = try_shells(qge, name, guide)
        print(f"  {name}: made, played, drawn and read; {broken} mistakes are named as they should be; the guide's {len(commands)} commands work, in {', '.join(shells)} too")
    guides = [set((folder / name / "AGENTS.md").read_text(encoding="utf-8").splitlines()) for name in ("empty", "desk")]
    expect(len(guides[0] ^ guides[1]) == 2, f"the guides differ in more than their own files: {guides[0] ^ guides[1]}")
    same(qge("new empty", 1).splitlines()[-1], "FAIL no game was made. Choose another name", "a folder that is full")
    print(f"  room: the bot wins in {play_fight(qge)}, whoever does nothing falls, and the recording ends in the same way")
    print(f"  side: the bot gets through its three rooms in {play_climb(qge)}, and nobody would without a jump")
    print(f"  pixel: scripts draw its {play_pixels(qge)} images again to the last byte, style.txt is kept, and what a hand has painted stays")
    print(f"  border: {play_border(qge, sample_border)}")
    seen = play_room(qge, sample_room, named)
    for fault in FAULTS:
        fault(qge)
    print(f"  {len(FAULTS)} faults of the review do not come back")
    qge("export empty")                                      # ./check export looks at what it makes
    listed = re.findall(r"\b(?:qge\.|input:|me:)(\w+)\(", qge("api"))
    expect(len(listed) > 30, f"qge api lists {listed}")
    for name in listed:
        expect("Example:\n" in qge(f"api {name}"), f"qge api {name} has no example")
    print(f"  a room is played and its files are checked, and {seen}")
    print(f"  {len(listed)} functions with an example")
    print(f"  {qge.count} commands: exit codes, one last line, at most {LINES_MAX} lines, no path and no address of this computer")
