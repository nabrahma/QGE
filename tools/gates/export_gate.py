"""./check export: a finished game as one file, taken to where nothing else is, and played there."""
import getpass
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

WINDOWS = sys.platform == "win32"
EXE = ".exe" if WINDOWS else ""
TIMEOUT_S = 180
TICKS = 600
TITLE, MAKER, VERSION = "Gr\u00fc\u00dfe: 9\u00bd Lampen", "B\u00fcro & S\u00f6hne", "2.10.3 beta"
FILE_NAME = "Gr\u00fc\u00dfe 9\u00bd Lampen"
SIDES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
INPUT = """5 mouse 300 300
10 click 960 540
40 drag 700 400 1200 700 30
80 key space down
95 key space up
120 key 1
130 key 2
150 wheel -2
200 click 400 800 right
240 drag 1200 700 300 900 20
300 key space
350 click 1500 300
420 key 3
599 mouse 900 900
"""


class Wrong(Exception):
    pass


def expect(ok, what):
    if not ok:
        raise Wrong(what)


def run(words, folder, code=0):
    done = subprocess.run([str(word) for word in words], cwd=folder, stdin=subprocess.DEVNULL, capture_output=True, timeout=TIMEOUT_S)
    text = done.stdout.decode("utf-8", "replace")
    said = done.stderr.decode("utf-8", "replace")
    expect(done.returncode == code, f"{' '.join(map(str, words[1:]))}: exit code {done.returncode}, not {code}\n{text}{said}")
    return text if code == 0 else text + said


def png(side, height=0):
    height = height or side
    rows = b"".join(b"\0" + b"".join(bytes((x * 255 // side, y * 255 // height, 90, 255 if (x - side / 2) ** 2 + (y - height / 2) ** 2 < side * side / 4 else 0))
                                     for x in range(side)) for y in range(height))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", side, height, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b"")


# ---- what Windows reads of a program ----
class Program:
    """A Windows program, read as Windows does it: with nothing but the file."""

    def __init__(self, data):
        self.data = data
        self.pe, = struct.unpack_from("<I", data, 60)
        expect(data[:2] == b"MZ" and data[self.pe:self.pe + 4] == b"PE\0\0", "this is no Windows program")
        self.count, optional = struct.unpack_from("<H", data, self.pe + 6)[0], struct.unpack_from("<H", data, self.pe + 20)[0]
        self.table = self.pe + 24 + optional
        self.memory_step, self.file_step = struct.unpack_from("<II", data, self.pe + 24 + 32)
        self.image, self.headers, _, self.subsystem = struct.unpack_from("<IIIH", data, self.pe + 24 + 56)
        self.sections = [(data[at:at + 8].rstrip(b"\0").decode(), *struct.unpack_from("<4I", data, at + 8)) for at in range(self.table, self.table + self.count * 40, 40)]

    def directory(self, number):
        return struct.unpack_from("<II", self.data, self.pe + 24 + 112 + number * 8)

    def check_sections(self):
        """They lie behind each other in the file and in memory, and the last one ends where the header says."""
        memory, file = 0, self.headers
        for name, size, address, raw_size, raw in self.sections:
            expect(address % self.memory_step == 0 and address >= memory, f"section {name} lies on another one in memory")
            expect(raw % self.file_step == 0 and raw_size % self.file_step == 0 and (raw_size == 0 or raw >= file) and raw + raw_size <= len(self.data), f"section {name} lies on another one in the file")
            memory, file = address + max(size, 1), max(file, raw + raw_size)
        expect(self.image == -(-memory // self.memory_step) * self.memory_step, "the size in memory is wrong")
        return file

    def resources(self):
        start_address, bytes_ = self.directory(2)
        name, size, address, raw_size, raw = next(section for section in self.sections if section[2] == start_address)
        found = {}

        def folder(at, ids):
            named, count = struct.unpack_from("<HH", self.data, raw + at + 12)
            expect(named == 0, "a resource with a name in letters")
            last = -1
            for i in range(count):
                number, to = struct.unpack_from("<II", self.data, raw + at + 16 + i * 8)
                expect(number > last, "Windows searches these numbers by halves, so they have to be in order")
                last = number
                if to >> 31:
                    folder(to & 0x7FFFFFFF, (*ids, number))
                else:
                    place, length, _, _ = struct.unpack_from("<4I", self.data, raw + to)
                    expect(len(ids) == 2 and address <= place and place + length <= address + bytes_, "a resource outside of its section")
                    found[(*ids, number)] = self.data[raw + place - address:raw + place - address + length]
        folder(0, ())
        return found


def version_texts(data):
    """StringFileInfo as a dictionary, walked by the lengths in it."""
    out = {}

    def node(at):
        length, value, is_text = struct.unpack_from("<HHH", data, at)
        end = at + 6
        while data[end:end + 2] != b"\0\0":
            end += 2
        name = data[at + 6:end].decode("utf-16-le")
        inside = -(-(end + 2) // 4) * 4
        if name == "VS_VERSION_INFO":
            out[""] = struct.unpack_from("<13I", data, inside)
            inside += 52
        elif name == "Translation":
            out[name] = struct.unpack_from("<HH", data, inside)
            return at + length
        elif value and is_text:
            out[name] = data[inside:inside + value * 2].decode("utf-16-le").rstrip("\0")
            return at + length
        while inside < at + length:
            inside = -(-node(inside) // 4) * 4
        return at + length
    node(0)
    return out


def check_dress(data, title, maker, version, file, what):
    program = Program(data)
    end = program.check_sections()
    expect(program.subsystem == 2, f"{what}: a console would open with it")
    found = program.resources()
    kinds = {key[0] for key in found}
    expect(kinds == {3, 14, 16, 24}, f"{what}: resources of the kinds {kinds}")
    expect(b"activeCodePage" in next(value for key, value in found.items() if key[0] == 24), f"{what}: the manifest is gone")
    group = found[14, 1, 1033]
    icons = [struct.unpack_from("<BBBBHHIH", group, 6 + i * 14) for i in range(struct.unpack_from("<H", group, 4)[0])]
    expect([icon[0] or 256 for icon in icons] == SIDES, f"{what}: icons of {[icon[0] for icon in icons]}")
    for width, _, _, _, _, bits, size, number in icons:
        icon, side = found[3, number, 1033], width or 256
        expect(len(icon) == size == 40 + side * side * 4 + side * ((side + 31) // 32 * 4) and struct.unpack_from("<IIIHH", icon) == (40, side, side * 2, 1, 32) and bits == 32, f"{what}: the icon of {side}")
    texts = version_texts(found[16, 1, 1033])
    wanted = {"FileDescription": title, "ProductName": title, "InternalName": title, "ProductVersion": version, "FileVersion": version, "OriginalFilename": file}
    if maker:
        wanted["CompanyName"] = maker
    got = {name: text for name, text in texts.items() if name not in ("", "Translation")}
    expect(got == wanted, f"{what}: the version says {got}, not {wanted}")
    numbers = [int(part) if part.isdigit() else 0 for part in (re.match(r"[\d.]*", version)[0].split(".") + ["0"] * 4)[:4]]
    expect(texts[""][0] == 0xFEEF04BD and texts[""][2:4] == (numbers[0] << 16 | numbers[1], numbers[2] << 16 | numbers[3]), f"{what}: the numbers of the version are {texts['']}")
    return end


def ask_windows(path, title, version):
    """The same once more, with the functions of Windows that Explorer uses."""
    import ctypes
    from ctypes import wintypes
    kernel, user, reader = ctypes.WinDLL("kernel32", use_last_error=True), ctypes.WinDLL("user32"), ctypes.WinDLL("version")
    size = reader.GetFileVersionInfoSizeW(str(path), None)
    block, value, length = ctypes.create_string_buffer(max(size, 1)), ctypes.c_void_p(), wintypes.UINT()
    expect(size and reader.GetFileVersionInfoW(str(path), 0, size, block), "Windows finds no version")
    for name, wanted in (("ProductName", title), ("FileDescription", title), ("ProductVersion", version)):
        expect(reader.VerQueryValueW(block, f"\\StringFileInfo\\040904b0\\{name}", ctypes.byref(value), ctypes.byref(length)), f"Windows finds no {name}")
        expect(ctypes.wstring_at(value) == wanted, f"Windows reads {name} = {ctypes.wstring_at(value)!r}")
    kernel.LoadLibraryExW.restype = kernel.FindResourceW.restype = kernel.LoadResource.restype = kernel.LockResource.restype = ctypes.c_void_p
    kernel.LoadLibraryExW.argtypes = [wintypes.LPCWSTR, ctypes.c_void_p, wintypes.DWORD]
    kernel.FindResourceW.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p]
    kernel.LoadResource.argtypes = kernel.SizeofResource.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
    kernel.LockResource.argtypes = kernel.FreeLibrary.argtypes = [ctypes.c_void_p]
    user.CreateIconFromResourceEx.restype = ctypes.c_void_p
    user.CreateIconFromResourceEx.argtypes = [ctypes.c_void_p, wintypes.DWORD, wintypes.BOOL, wintypes.DWORD, ctypes.c_int, ctypes.c_int, wintypes.UINT]
    module = kernel.LoadLibraryExW(str(path), None, 2)
    expect(module, "Windows cannot open the program as data")
    for number, side in enumerate(SIDES, 1):
        place = kernel.FindResourceW(module, number, 3)
        expect(place, f"Windows finds no icon {number}")
        icon = user.CreateIconFromResourceEx(kernel.LockResource(kernel.LoadResource(module, place)), kernel.SizeofResource(module, place), True, 0x30000, side, side, 0)
        expect(icon, f"Windows cannot make an icon of the one with {side} pixels")
    kernel.FreeLibrary(module)
    large = (ctypes.c_void_p * 1)()
    expect(ctypes.WinDLL("shell32").ExtractIconExW(str(path), 0, large, None, 1) == 1 and large[0], "Explorer would show no icon")


def small_windows_program(manifest):
    """Enough of one for the writer of resources, on systems that have none: two sections, and a manifest in the second."""
    data = struct.pack("<IIHHHH", 0, 0, 0, 0, 0, 1) + struct.pack("<II", 24, 0x80000018)
    data += struct.pack("<IIHHHH", 0, 0, 0, 0, 0, 1) + struct.pack("<II", 1, 0x80000030)
    data += struct.pack("<IIHHHH", 0, 0, 0, 0, 0, 1) + struct.pack("<II", 1033, 0x48)
    data += struct.pack("<4I", 0x2000 + 0x58, len(manifest), 0, 0) + manifest
    raw = -(-len(data) // 512) * 512
    head = bytearray(1024)
    head[0:2] = b"MZ"
    struct.pack_into("<I", head, 60, 128)
    struct.pack_into("<4sHHIIIHH", head, 128, b"PE\0\0", 0x8664, 2, 0, 0, 0, 240, 0x22)
    struct.pack_into("<HBBIIIII", head, 152, 0x20B, 14, 0, 512, raw, 0, 0x1000, 0x1000)
    struct.pack_into("<QIIHHHHHHIIIIHH", head, 152 + 24, 0x140000000, 0x1000, 512, 6, 0, 0, 0, 6, 0, 0, 0x3000, 1024, 0, 3, 0x8160)
    struct.pack_into("<I", head, 152 + 108, 16)
    struct.pack_into("<II", head, 152 + 112 + 16, 0x2000, len(data))
    struct.pack_into("<8s4IIIHHI", head, 392, b".text", 16, 0x1000, 512, 1024, 0, 0, 0, 0, 0x60000020)
    struct.pack_into("<8s4IIIHHI", head, 432, b".rsrc", len(data), 0x2000, raw, 1536, 0, 0, 0, 0, 0x40000040)
    return bytes(head) + b"\xC3" + bytes(511) + data + bytes(raw - len(data))


def signed(data):
    """As if somebody had signed it: zeros up to the next 8 bytes, then the signature, and the header says where."""
    program = Program(data)
    out = bytearray(data + bytes(-len(data) % 8))
    signature = struct.pack("<IHH", 1032, 0x200, 2) + os.urandom(1024)
    struct.pack_into("<II", out, program.pe + 24 + 112 + 4 * 8, len(out), len(signature))
    return bytes(out + signature)


# ---- the gate ----
def make_project(source, to, icon):
    shutil.copytree(source, to, ignore=shutil.ignore_patterns(".qge", "export", "__pycache__"))
    about = f"# A QGE project\nname = other\ntitle = {TITLE}\nmaker = {MAKER}\nversion = {VERSION}\n"
    if icon:
        (to / "art").mkdir()
        (to / "art/icon.png").write_bytes(png(300))
        about += "icon = art/icon.png\n"
    if (to / "project.qge").exists():                      # a template with settings of its own
        about += (to / "project.qge").read_text(encoding="utf-8")
    (to / "project.qge").write_text(about, encoding="utf-8")
    (to / "tests").mkdir(exist_ok=True)
    (to / "tests/only for us.play").write_text("1 end\n")
    (to / ".secret").write_text("nobody reads this")
    (to / "AGENTS.md").write_text("nobody reads this")


def traces():
    """What would say who made this and where."""
    home = str(Path.home())
    return [word for word in {home, home.replace("\\", "/"), f"/{getpass.getuser()}/", f"\\{getpass.getuser()}\\"} if len(word) > 3]


def check(program, cook, root, folder):
    script = folder / "input.play"
    script.write_text(INPUT)
    projects = {"empty": root / "kit/templates/empty", "room": root / "kit/templates/room", "side": root / "kit/templates/side", "pixel": root / "kit/templates/pixel", "desk": root / "samples/switchboard", "border": root / "tests/projects/border", "large room": root / "tests/projects/room"}
    for number, (name, source) in enumerate(projects.items()):
        project = folder / "made here by somebody" / name
        make_project(source, project, name in ("empty", "desk"))
        if name == "large room":                           # pixel art, and it has to stay so
            (project / "assets/images").mkdir(parents=True, exist_ok=True)
            (project / "assets/images/dots.png").write_bytes(png(16))
            with open(project / "project.qge", "a", encoding="utf-8") as file:
                file.write("images = square\n")
            with open(project / "scenes/arena.scene", "a", encoding="utf-8") as file:
                file.write("\n[thing]\nat = 0 0 1\nsprite = dots\n")
        else:                                              # what somebody keeps there stays as it is
            (project / "export").mkdir()
            (project / "export/.gitignore").write_text("*.zip\n")
            (project / "export" / (FILE_NAME + EXE + ".new")).write_text("mine")
        if name == "empty":                                # a game without a folder of assets needs its Chinese and Japanese all the same
            (project / "languages").mkdir()
            (project / "languages/ja.txt").write_text("qge language 1 \u65e5\u672c\u8a9e\nMY ANSWER = \u7b54\u3048\n", encoding="utf-8")
        before = sorted(path.relative_to(project).as_posix() for path in project.rglob("*"))
        text = run([program, "export", project], folder)
        target = project / "export" / (FILE_NAME + EXE)
        expect(target.is_file() and re.search(r"\nOK .*, \d+\.\d MB\. What is in it: \.qge/export\.txt\n$", text), f"{name}: {text}")
        said = (project / "export/.gitignore").read_text()
        expect(said == ("*\n" if name == "large room" else "*.zip\n"), f"{name}: export/.gitignore says {said}")
        after = sorted(path.relative_to(project).as_posix() for path in project.rglob("*") if not path.relative_to(project).as_posix().startswith(".qge"))
        expect(after == sorted([*(path for path in before if path != "clips.txt"), *(["clips.txt"] if (project / "clips.txt").exists() else []), *(["export", "export/.gitignore"] if name == "large room" else []), f"export/{target.name}"]),
               f"{name}: it left something behind: {after}")
        again = folder / "again" / name / target.name
        run([program, "export", ".", "--to", again], project)
        expect(again.read_bytes() == target.read_bytes(), f"{name}: the same game gave another file")

        data = target.read_bytes()
        inside = folder / "inside" / name
        run([cook, "unpack", target, inside], folder)
        names = sorted(path.relative_to(inside).as_posix() for path in inside.rglob("*") if path.is_file())
        listed = [line[22:] for line in (project / ".qge/export.txt").read_text(encoding="utf-8").splitlines()[1:]]
        expect(sorted(listed) == names, f"{name}: export.txt does not say what is inside")
        strange = [one for one in names if re.search(r"tests/|game/art/|style\.txt|^kit/|AGENTS|CLAUDE|\.png|\.glb|\.wav|\.ogg|lucide|semibold|/\.(?!qge/cooked/)|test_", one)]
        expect(not strange and "game/main.lua" in names and "assets/fonts/noto-sans.blob" in names, f"{name}: this does not belong into a game: {strange}")
        expect(("game/.qge/cooked/letters.blob" in names) == (name == "empty") and "assets/letters/cjk.ttc" not in names, f"{name}: the letters of a game are in it, and only those")
        expect((inside / "licences.txt").read_bytes() == (root / "assets/licences.txt").read_bytes(), f"{name}: the notices of others are missing")
        expect(("images = square" in (inside / "game/project.qge").read_text(encoding="utf-8")) == (name in ("large room", "pixel")), f"{name}: the game is not told how to draw its images")
        whole = data + b"".join((inside / one).read_bytes() for one in names)
        for word in (*traces(), str(project), project.as_posix(), "made here by somebody", "nobody reads this", "only for us"):
            for code in ("utf-8", "utf-16-le"):
                expect(word.encode(code) not in whole, f"{name}: the file says {word}")
        if WINDOWS:
            end = check_dress(data, TITLE, MAKER, VERSION, target.name, name)
            expect(end < len(data), f"{name}: there is no pack behind it")
            ask_windows(target, TITLE, VERSION)

        alone = folder / f"alone \u00fc {number}"
        alone.mkdir()
        copy = alone / target.name
        shutil.copy2(target, copy)
        expect(run([copy, "--version"], alone) == f"{TITLE} {VERSION}\n", f"{name}: --version")
        # What lies next to a game is the player's, also when it has the name of something that the game carries.
        (alone / "game").mkdir()
        (alone / "game/main.lua").write_text("nonsense")
        (alone / "assets/fonts").mkdir(parents=True)
        (alone / "assets/fonts/noto-sans.blob").write_text("nonsense")
        words = ["--input", script, "--ticks", TICKS, "--out", folder / f"{number}.replay"]
        hashes = [re.search(r"%d ticks, .*hash (\w{16})" % TICKS, run(line, where))
                  for line, where in (([program, "play", project, *words], folder), ([copy, "--try", "play", *words], alone))]
        expect(all(hashes) and hashes[0][1] == hashes[1][1], f"{name}: alone it is another game")
        pictures = [re.search(r"the game is at .*", subprocess.run([str(word) for word in line], cwd=alone, stdin=subprocess.DEVNULL, capture_output=True, timeout=TIMEOUT_S).stderr.decode())
                    for line in ([program, "run", project, "--ticks", 60], [copy, "--try", "run", "--ticks", 60])]
        expect(all(pictures) and pictures[0][0] == pictures[1][0], f"{name}: alone it looks different: {pictures}")
        expect(sorted(path.name for path in alone.iterdir()) == sorted([copy.name, "game", "assets"]), f"{name}: it left something behind")
        print(f"  {name}: {len(data) / 1e6:.1f} MB, {len(names)} files. Alone, after {TICKS} ticks, it is at {hashes[1][1]}, as in the project; {pictures[1][0].split(", ")[1]}")

        if not WINDOWS:
            in_a_window(copy, folder / f"home {number}", TITLE)
    if not WINDOWS:
        print("  each opens its window, is there once however often one starts it, keeps the game when it is told to end, and comes back to it")
        crash(copy, cook.parent, folder / "home of a crash")
        if os.environ.get("QGE_EXPORT_WITHOUT_WINDOW"):
            env = {key: value for key, value in os.environ.items() if key != "QGE_EXPORT_WITHOUT_WINDOW"}
            said = subprocess.run([program, "export", project, "--to", folder / "no window"], env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=TIMEOUT_S).stdout
            expect("could not open a window" in said and not (folder / "no window").exists(), f"a game that can open no window: {said}")
    refusals(program, folder, project)
    what_is_gone(program, root, folder)
    if not WINDOWS:                                        # there the folder of this test counts, too
        far_away(copy, folder)
        full_disk(program, folder, project)
    damage(program, cook, folder, copy)
    if not WINDOWS:
        dress_on_other_systems(program, cook, root, folder, project)


def in_a_window(copy, home, title):
    """With a window that nobody sees, which needs a graphics card or lavapipe, and no speakers: what a double click does."""
    home.mkdir()
    env = dict(os.environ, XDG_DATA_HOME=str(home), SDL_VIDEO_DRIVER="offscreen")
    saves = home / MAKER / FILE_NAME

    def start(**more):
        return subprocess.Popen([copy], cwd=copy.parent, env=dict(env, **more), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE)

    def until(what, ok):
        end = time.monotonic() + 60
        while not ok():
            expect(time.monotonic() < end and first.poll() is None, f"{copy.name}: {what}: {first.poll()}\n{first.stderr.read().decode() if first.poll() is not None else ''}")
            time.sleep(0.05)
    for turn in range(2):
        first = start()
        try:
            until("it writes no log", lambda: (saves / "log.txt").exists() and title in (saves / "log.txt").read_text(encoding="utf-8"))
            time.sleep(0.5)
            second = start()
            expect(second.wait(20) == 0 and first.poll() is None, f"{copy.name}: a second start does not make way for the first")
            until("the first one does not hear of the second", lambda: not (saves / "front").exists())
            first.terminate()
            expect(first.wait(20) == 0, f"{copy.name}: it does not end well: {first.returncode}\n{first.stderr.read().decode()}")
        finally:
            first.kill()
            first.communicate()
        left = sorted(path.name for path in saves.iterdir())
        expect(left == ["log.txt", "running", "save.qgs", "settings.txt"], f"{copy.name}: in its folder there is {left}")
        log = (saves / "log.txt").read_text(encoding="utf-8")
        expect(len(log.splitlines()) == 2 * (turn + 1) and log.count(f"{title} {VERSION}, made with QGE ") == turn + 1 and log.count("graphics card: ") == turn + 1, f"{copy.name}: the log says\n{log}")
    broken = start(VK_DRIVER_FILES="/nowhere.json", VK_ICD_FILENAMES="/nowhere.json")
    said = broken.communicate(timeout=60)[1].decode()
    expect(broken.returncode == 1 and "cannot start on this computer" in said and "Install the driver for Vulkan" in said, f"{copy.name}: without a graphics card it says {said}")


def crash(copy, build, home):
    """A finished game that crashes says where, and the program of the build folder knows which line that is. With Steam's library beside it, it also starts Steam, though it has no achievements."""
    home.mkdir()
    fake, steam = build / "libfake_steam.so", copy.parent / "libsteam_api.so"
    if fake.exists():
        shutil.copy2(fake, steam)
    log = home / MAKER / FILE_NAME / "log.txt"
    game = subprocess.Popen([copy], cwd=copy.parent, env=dict(os.environ, XDG_DATA_HOME=str(home), SDL_VIDEO_DRIVER="offscreen"), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        end = time.monotonic() + 60
        while not (log.exists() and "graphics card: " in log.read_text(encoding="utf-8")):
            expect(time.monotonic() < end and game.poll() is None, f"it does not start: {game.poll()}")
            time.sleep(0.05)
        game.send_signal(signal.SIGSEGV)
        code = game.wait(20)
    finally:
        game.kill()
        game.communicate()
        steam.unlink(missing_ok=True)
    text = log.read_text(encoding="utf-8")
    expect(code == -signal.SIGSEGV, f"a crash ends with {code}")
    places = re.findall(r" qge\+(0x[0-9a-f]+)", text)
    expect("crashed: it touched memory" in text and len(places) >= 3, f"a crash is not in the log:\n{text}")
    expect("Steam is there" in text or not fake.exists(), f"Steam's library is not used:\n{text}")
    if not shutil.which("addr2line"):
        return
    lines = run(["addr2line", "-i", "-f", "-e", build / "bare/qge", *places], copy.parent).splitlines()                 # a name, then file:line
    names = [name for name, where in zip(lines[::2], lines[1::2]) if "/src/" in where]
    expect(any("src/ship/ship.c" in line for line in lines), f"the addresses lead to {lines}")
    print(f"  when it crashes, its log says so, and its addresses lead to {', '.join(dict.fromkeys(names))}")


def refusals(program, folder, project):
    """What cannot be exported changes nothing, and says why."""
    target = folder / "refused" / ("game" + EXE)

    def refused(what, words=()):
        text = run([program, "export", project, "--to", target, *words], folder, 1)
        expect(what in text and text.splitlines()[-1].startswith("FAIL nothing was exported"), f"expected {what}, but:\n{text}")
    about = (project / "project.qge").read_text(encoding="utf-8")
    for icon, what in ((None, "there is no such file"), (png(300, 200), "is 300 by 200 pixels"), (png(128), "at least 256 wide"), (b"nonsense", "is not a PNG")):
        if icon:
            (project / "icon.png").write_bytes(icon)
        (project / "project.qge").write_text(about + "icon = icon.png\n", encoding="utf-8")
        refused(what)
        expect(not target.exists(), "a file was made of a game with a mistake")
    (project / "project.qge").write_text(about, encoding="utf-8")
    target.write_bytes(b"somebody's work")
    refused("is there already")
    expect(target.read_bytes() == b"somebody's work", "a file of somebody else is gone")
    target.unlink()
    main = project / "main.lua"
    text = main.read_text(encoding="utf-8")
    main.write_text(text + "\nif then\n", encoding="utf-8")
    refused("ERROR main.lua:")
    main.write_text(text, encoding="utf-8")
    expect(not target.exists() and not list(target.parent.iterdir()), "something was left behind")

    # A game that runs is exported again, and goes on.
    run([program, "export", project, "--to", target], folder)
    running = subprocess.Popen([target, "--try", "run", "--ticks", "9999999"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        run([program, "export", project, "--to", target], folder)
        expect(running.poll() is None, "the game ended when it was exported again")
    finally:
        running.kill()
        running.wait()
    print("  a game with a mistake or a wrong icon is not exported, no other file is overwritten, and a game that runs can be exported again")


def full_disk(program, folder, project):
    """There is no room for the game. It says so, the one before is still whole, and the half of the new one is gone again."""
    import resource
    target = folder / "full disk" / "game"
    run([program, "export", project, "--to", target], folder)
    before = target.read_bytes()

    def small():
        signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
        resource.setrlimit(resource.RLIMIT_FSIZE, (len(before) // 2, len(before) // 2))
    done = subprocess.run([str(program), "export", str(project), "--to", str(target)], cwd=folder, preexec_fn=small, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=TIMEOUT_S)
    expect(done.returncode == 1 and "cannot be written" in done.stdout, f"without room on the disk it says {done.stdout}")
    left = [path.name for path in target.parent.iterdir()]
    expect(target.read_bytes() == before and left == ["game"], f"without room on the disk there is {left}")
    print("  without room on the disk the game before stays, and nothing else")


def far_away(copy, folder):
    """A path that Windows allows, 200 letters, has 600 bytes when they are Japanese."""
    place = folder / ("\u65e5\u672c" * 30) / ("\u8a9e" * 70) / ("\u5834\u6240" * 35)
    place.mkdir(parents=True)
    far = place / copy.name
    shutil.copy2(copy, far)
    run([far, "--try", "run", "--ticks", "3"], place)
    print(f"  it starts from a folder whose path has {len(os.fsencode(place))} bytes")


def what_is_gone(program, root, folder):
    """What the maker has thrown away is in no later file, also when it was the last picture and its folder went with it."""
    project = folder / "gone"
    shutil.copytree(root / "kit/templates/empty", project, ignore=shutil.ignore_patterns(".qge", "export", "__pycache__"))
    images, listed = project / "assets/images", project / ".qge/export.txt"
    images.mkdir(parents=True)
    for name in ("first", "last"):
        (images / f"{name}.png").write_bytes(png(16))
    run([program, "export", project], folder)
    expect("images/first.blob" in listed.read_text() and "images/last.blob" in listed.read_text(), "the pictures are not in the game")
    (images / "first.png").unlink()
    run([program, "export", project], folder)
    expect("images/first.blob" not in listed.read_text() and "images/last.blob" in listed.read_text(), "a picture that was deleted is still in the game")
    shutil.rmtree(project / "assets")
    run([program, "export", project], folder)
    expect("images/last.blob" not in listed.read_text(), "the last picture was deleted with its folder and is still in the game")
    print("  what was deleted is in no later file")


def write_again(path, data):
    """Windows holds a program for a moment after it has ended, while the virus scanner looks at it. Only the writing waits, nothing is asked twice."""
    for wait in range(40):
        try:
            path.write_bytes(data)
            return
        except OSError:
            if not WINDOWS or wait == 39:
                raise
            time.sleep(0.25)


def damage(program, cook, folder, copy):
    data = copy.read_bytes()
    trailer = struct.unpack_from("<QQIII4s", data, len(data) - 32)
    pack = len(data) - trailer[0]
    broken = folder / "broken" / copy.name
    broken.parent.mkdir()
    cases = {"cut": data[:pack + 1000], "without its last byte": data[:-1], "without the pack": data[:pack], "with something behind it": data + b"x" * 100,
             "with another list": data[:-60] + bytes([data[-60] ^ 1]) + data[-59:], "with another trailer": data[:-20] + bytes([data[-20] ^ 1]) + data[-19:]}
    for what, changed in cases.items():
        write_again(broken, changed)
        broken.chmod(0o755)
        for words in ([], ["--version"], ["--try", "run", "--ticks", "10"]):
            expect("not complete" in run([broken, *words], broken.parent, 1), f"a game {what} does not say so")
    middle = bytearray(data)
    for at in range(pack + 5000, len(data) - 40000, 1500):    # some of everything that is packed
        middle[at] ^= 0x55
    write_again(broken, middle)
    expect("not complete" in run([broken], broken.parent, 1), "a game with damaged files does not say so")
    if WINDOWS:
        write_again(broken, signed(data))
        expect(run([broken, "--version"], broken.parent) == run([copy, "--version"], copy.parent), "a signed game does not find its files")
    print(f"  a file that is cut, changed or longer says so and ends: {len(cases) + 1} ways")


def dress_on_other_systems(program, cook, root, folder, project):
    """Linux cannot run a Windows program, but it can write one and read it back. Windows does it with real ones."""
    bare, windows, target = folder / "bare.exe", folder / "windows.exe", folder / "dressed" / "Name.exe"
    target.parent.mkdir()
    bare.write_bytes(small_windows_program((root / "tools/cook/qge.manifest").read_bytes()))
    run([cook, "join", bare, root / "build/qge.pack", windows], folder)
    words = [program, "cook", "export", windows, project, target, TITLE, MAKER, VERSION, "", folder / "list.txt"]
    run(words, folder)
    first = target.read_bytes()
    end = check_dress(first, TITLE, MAKER, VERSION, "Name.exe", "a Windows program")
    expect(end == len(first) - struct.unpack_from("<Q", first, len(first) - 32)[0], "the pack does not begin where the program ends")
    for data in (first, signed(first), signed(first + b"\0" * 3)):
        windows.write_bytes(data)
        run([cook, "unpack", windows, folder / "of windows"], folder)
        expect((folder / "of windows/game/main.lua").read_bytes() == (project / "main.lua").read_bytes(), "the pack is not found in it")
    windows.write_bytes(signed(first))
    run([*words[:3], windows, project, target, "Z", "", "x", "", folder / "list.txt"], folder)          # from one that is dressed and signed already
    check_dress(target.read_bytes(), "Z", "", "x", "Name.exe", "a Windows program that was dressed before")
    expect(Program(target.read_bytes()).directory(4) == (0, 0), "it still points at the signature of another program")
    print(f"  a Windows program gets its icon in {len(SIDES)} sizes, its name, maker and version, and a signature behind the pack hides nothing")
