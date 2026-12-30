"""The one entry point for building and testing QGE: ./check <command>, or check.cmd on Windows.

Every command prints a one-line verdict last and exits with 0 only on success.
PRD section 5 lists the commands.
"""
import sys

if sys.version_info < (3, 10):
    sys.exit("check: FAIL: Python 3.10 or newer is needed, this is " + sys.version.split()[0])

import hashlib
import json
import os
import re
import shlex
import shutil
import struct
import subprocess
import tempfile
import time
import urllib.request
import zipfile
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

for folder in ("gates", "lints"):                        # what ./check looks with, beside this file
    sys.path.insert(0, str(Path(__file__).resolve().parent / folder))

import agent_gate
import export_gate
import ember_hall
import lint_includes
import lint_links
import lint_random

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
GOLDENS = ROOT / "tests/goldens"
DEPS = Path(os.environ.get("QGE_DEPS") or ROOT / ".deps")  # QGE_DEPS: several checkouts can share one download
WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""
PROGRAM = BUILD / ("qge" + EXE)

FAST_LIMIT_S = 10       # PRD section 5, when there is nothing to compile
RULES_LIMIT_S = 5       # PRD section 5, for playing the shift
TEST_TIMEOUT_S = 300    # a hung test is a failure
FUZZ_S = 60             # per parser

# PRD section 4. Each is downloaded once to .deps/<name> and refused at any other commit.
DEPENDENCIES = {
    "lua": ("https://github.com/lua/lua", "7579fc9d7ed90240487251dfb69168f8e64e9294"),  # v5.5.1
    "SDL": ("https://github.com/libsdl-org/SDL", "4efb4a0d95e8187a77f2574d197e6843e483c5bf"),  # release-3.4.22
    "msdfgen": ("https://github.com/Chlumsky/msdfgen", "32bd963d1377f107805ca7ab2b729ca54e0285fb"),
}


WINDOW_HEADERS = ("x11", "xext", "wayland-client", "wayland-egl", "wayland-cursor", "egl", "xkbcommon")       # what SDL wants on Linux to open a window
WINDOW_PACKAGES = "sudo apt install libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev libxfixes-dev libxtst-dev libwayland-dev libegl-dev libxkbcommon-dev"        # src/agent/export.c says the same
# Blender without a window, for `qge blender`. A program of its own under the GPL: it is fetched from where its makers publish it, never stored in
# this repository and never packed into QGE or a game. The sums are from the SHA256SUMS of that release, whose signature was verified.
BAKU = "0.7.5"
BAKU_FILES = {
    "win32": ("windows-x64.zip", "5ba52a8a5041d400f8104ee8016b9dfbb62ca7b00f9590cdb21ac80a3394b6b0"),
    "linux": ("linux-x64.tar.zst", "6fb277ebde27c2454645a63e68ce93a7a7e7de82766e4c98cf35bc5a19a32ac5"),
}


class Fail(Exception):
    """An expected failure. The message becomes the verdict."""


def run(command, what, timeout=600, env=None, cwd=None):
    """Runs a program and returns its output. A failure prints that output and stops the check."""
    command = [str(part) for part in command]
    try:
        done = subprocess.run(command, cwd=cwd or ROOT, env=env, timeout=timeout, stdin=subprocess.DEVNULL,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
    except subprocess.TimeoutExpired as late:
        output = late.stdout or ""
        print(output if isinstance(output, str) else output.decode("utf-8", "replace"))
        raise Fail(f"{what}: still running after {timeout} s, stopped")
    if done.returncode != 0:
        print(done.stdout.rstrip())
        raise Fail(f"{what} (exit code {done.returncode})")
    return done.stdout


# ---- tools ----------------------------------------------------------------------------------------

def add_windows_tools_to_path():
    """The LLVM installer leaves its folder out of PATH, and CMake looks there for llvm-rc and llvm-mt too."""
    folders = [Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "LLVM/bin"]
    if os.environ.get("VULKAN_SDK"):
        folders.append(Path(os.environ["VULKAN_SDK"]) / "Bin")
    sdks = Path("C:/VulkanSDK").glob("*/Bin")
    folders += sorted(sdks, key=lambda p: [int(n) for n in re.findall(r"\d+", p.parent.name)], reverse=True)
    os.environ["PATH"] = os.pathsep.join([str(folder) for folder in folders if folder.is_dir()] + [os.environ["PATH"]])


def find(names, min_version=0):
    """The first of these programs that is new enough, as (path, version). (None, best version seen) if there is none."""
    seen = None
    for name in names:
        path = shutil.which(name)
        if not path:
            continue
        try:
            text = subprocess.run([path, "--version"], capture_output=True, text=True, errors="replace", timeout=30).stdout
        except (OSError, subprocess.TimeoutExpired):
            continue
        match = re.search(r"\d+(\.\d+)+", text)
        seen = match.group() if match else "unknown version"
        if min_version == 0 or (match and int(seen.split(".")[0]) >= min_version):
            return path, seen
    return None, seen


CLANG_NAMES = ["clang"] + [f"clang-{n}" for n in range(30, 17, -1)]
GCC_NAMES = ["gcc"] + [f"gcc-{n}" for n in range(20, 12, -1)]


def need(names, min_version=0):
    path, seen = find(names, min_version)
    if path:
        return path
    wanted = names[0] + (f" {min_version} or newer" if min_version else "")
    raise Fail(f"{wanted} not found" + (f", only {seen}" if seen else "") + ". Run ./check setup")


def symbolizer(clang):
    """The program that puts file names and lines into sanitizer reports. It sits next to the real clang."""
    return Path(os.path.realpath(clang)).with_name("llvm-symbolizer" + EXE)


def setup():
    """Verifies the tools and prints how to install what is missing."""
    clang, _ = find(CLANG_NAMES, 18)
    wanted = [  # name, program names, lowest major version, winget id
        ("clang 18+", CLANG_NAMES, 18, "LLVM.LLVM"),
        ("cmake", ["cmake"], 0, "Kitware.CMake"),
        ("ninja", ["ninja"], 0, "Ninja-build.Ninja"),
        ("git", ["git"], 0, "Git.Git"),
        ("glslc", ["glslc"], 0, "KhronosGroup.VulkanSDK"),
        ("spirv-val", ["spirv-val"], 0, "KhronosGroup.VulkanSDK"),
    ]
    if not WINDOWS:
        wanted.insert(1, ("gcc 13+", GCC_NAMES, 13, ""))
        wanted.insert(2, ("g++ 13+", [name.replace("gcc", "g++") for name in GCC_NAMES], 13, ""))  # the cook tool; clang uses its library
    missing = []
    print(f"  ok       {'python 3.10+':<14}{sys.version.split()[0]:<12}{sys.executable}")
    for label, names, version, package in wanted:
        path, seen = find(names, version)
        print(f"  {'ok' if path else 'MISSING':<9}{label:<14}{seen or '':<12}{path or ''}")
        if not path:
            missing.append((label, package))

    if clang:  # a compiler that cannot link is no use: on Windows that means no Visual Studio Build Tools
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "t.c"
            source.write_text("#include <stdio.h>\nint main(void) { puts(\"ok\"); return 0; }\n")
            built = subprocess.run([clang, "-fsanitize=address,undefined", source, "-o", Path(folder) / ("t" + EXE)],
                                   capture_output=True, text=True, errors="replace")
        print(f"  {'ok' if built.returncode == 0 else 'MISSING':<9}clang can link a program with sanitizers")
        if built.returncode != 0:
            print("    " + "\n    ".join(built.stderr.strip().splitlines()[-3:]))
            missing.append(("C libraries", "Microsoft.VisualStudio.2022.BuildTools"))
        if not symbolizer(clang).is_file():
            print("  MISSING  llvm-symbolizer, so crash reports would have no line numbers")
            missing.append(("llvm-symbolizer", "LLVM.LLVM"))
    if not WINDOWS:                                        # nothing else needs them, so without them only that is not possible
        windows = has_window_headers()
        print(f"  {'ok' if windows else 'not yet':<9}{'windows':<14}{'':<12}{'' if windows else f'to play here and for `qge export`: {WINDOW_PACKAGES}'}")
    there = (DEPS / f"baku-{BAKU}/done").is_file()         # only models need it, so nothing is missing without it
    print(f"  {'ok' if there else 'not yet':<9}{'baku':<14}{BAKU:<12}{'' if there else 'for models from .blend files and scripts. ./check baku fetches it'}")

    if missing:
        print("\nTo install what is missing:")
        if WINDOWS:
            for package in dict.fromkeys(package for _, package in missing):
                print(f"  winget install --id {package} --exact")
            print("  (Build Tools also need the \"Desktop development with C++\" workload)")
        else:
            print("  sudo apt install clang-18 libclang-rt-18-dev llvm-18 gcc g++ cmake ninja-build git glslc spirv-tools mesa-vulkan-drivers vulkan-validationlayers")
        raise Fail("missing: " + ", ".join(label for label, _ in missing))


# ---- dependencies ---------------------------------------------------------------------------------

def dependency(name):
    """Returns the folder of a pinned dependency, downloading it the first time."""
    url, commit = DEPENDENCIES[name]
    git, folder = need(["git"]), DEPS / name
    if not (folder / ".git/HEAD").is_file():
        print(f"  downloading {name}")
        folder.mkdir(parents=True, exist_ok=True)
        run([git, "init", "-q"], "git init failed", cwd=folder)
        run([git, "config", "core.autocrlf", "false"], "git config failed", cwd=folder)
        run([git, "fetch", "-q", "--depth=1", url, commit], f"{name} download failed", cwd=folder)
        run([git, "checkout", "-q", "FETCH_HEAD"], f"{name} checkout failed", cwd=folder)
    at = run([git, "rev-parse", "HEAD"], "git rev-parse failed", cwd=folder).strip()
    if at != commit:
        raise Fail(f"{folder} is at {at[:12]}, not at the pinned {commit[:12]}. Delete it and run this again")
    return folder


def has_window_headers():
    """Without pkg-config nobody knows, and SDL would look for them with it, too."""
    asks = shutil.which("pkg-config")
    return bool(asks) and subprocess.run([asks, "--exists", *WINDOW_HEADERS]).returncode == 0


def sdl(sanitize):
    """Builds SDL once and returns its install folder. Every compiler links the same one. On Windows there are two, because
    a program has one C runtime: the linked-in one, or the DLL that AddressSanitizer insists on. On Linux there are two as well: one for windows,
    and one without, for a computer that lacks the headers. Tests need no window, but a game does, so `qge export` refuses to make one with the second."""
    source = dependency("SDL")
    runtime = "MultiThreaded" + "DLL" * sanitize
    windows = WINDOWS or has_window_headers()
    kind = "-static" * (not sanitize) if WINDOWS else "-window" * windows          # whoever installs the headers later gets the other one by the next command
    folder = DEPS / f"SDL-{DEPENDENCIES['SDL'][1][:12]}-{sys.platform}{kind}"
    if not windows:
        os.environ["QGE_EXPORT_WITHOUT_WINDOW"] = "1"      # the checks of what is exported go on. A person who exports is told to install the headers
    if not (folder / "done").is_file():
        print(f"  building SDL, once: {folder.name}")
        options = []
        if not windows:
            print(f"  no X11 or Wayland headers: this SDL cannot open windows. Tests do not need any, `qge export` does: {WINDOW_PACKAGES}")
            options = ["-DSDL_UNIX_CONSOLE_BUILD=ON", "-DSDL_X11=OFF", "-DSDL_WAYLAND=OFF"]
        cmake, ninja = need(["cmake"]), need(["ninja"])
        run([cmake, "-S", source, "-B", folder / "build", "-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={ninja}", "-DCMAKE_BUILD_TYPE=Release",
             f"-DCMAKE_C_COMPILER={need(CLANG_NAMES, 18)}", f"-DCMAKE_MSVC_RUNTIME_LIBRARY={runtime}", "-DSDL_SHARED=OFF", "-DSDL_STATIC=ON",
             "-DSDL_TEST_LIBRARY=OFF", "-DCMAKE_INSTALL_LIBDIR=lib", f"-DCMAKE_INSTALL_PREFIX={folder}", *options], "SDL configure failed")
        run([cmake, "--build", folder / "build", "--target", "install"], "SDL build failed", 1800)
        shutil.rmtree(folder / "build")
        (folder / "done").touch()
    return folder


def baku_folder():
    """Fetches the pinned Baku once, about 330 MB, and returns its folder. qge finds it there: src/agent/blender.c."""
    folder = DEPS / f"baku-{BAKU}"
    if (folder / "done").is_file():
        return folder
    if sys.platform not in BAKU_FILES:
        raise Fail(f"there is no Baku for {sys.platform} here. If you have one, let QGE_BAKU say where its `ba` is")
    ending, wanted = BAKU_FILES[sys.platform]
    name = f"baku-{BAKU}-{ending}"
    print(f"  downloading {name}, once", flush=True)
    DEPS.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="unpacking-", dir=DEPS) as temporary:
        packed, seen = Path(temporary) / name, hashlib.sha256()
        try:
            with urllib.request.urlopen(f"https://github.com/anomalyco/baku/releases/download/v{BAKU}/{name}", timeout=60) as source, open(packed, "wb") as target:
                while block := source.read(1 << 20):
                    seen.update(block)
                    target.write(block)
        except OSError as error:
            raise Fail(f"{name} download failed: {error}")
        if seen.hexdigest() != wanted:
            raise Fail(f"{name} is not the file that was tested: its SHA-256 is {seen.hexdigest()}")
        inside = Path(temporary) / f"baku-{BAKU}-{ending.split('.')[0]}"
        if packed.suffix == ".zip":                # this one has no folder around everything
            with zipfile.ZipFile(packed) as archive:
                archive.extractall(inside)
        else:
            plain = packed.with_suffix("")
            run([need(["zstd"]), "-dq", packed, "-o", plain], "unpacking failed")
            run([need(["tar"]), "-xf", plain, "-C", temporary], "unpacking failed")
        if folder.exists():
            shutil.rmtree(folder)              # one that was not finished
        inside.rename(folder)
    (folder / "done").touch()
    return folder


# ---- steps ----------------------------------------------------------------------------------------

def lint():
    errors = lint_includes.lint(ROOT / "src")
    if errors:
        print("\n".join(errors))
        raise Fail(f"include rules broken in {len(errors)} place{'s' * (len(errors) > 1)}")
    print("  includes ok")
    errors = lint_random.lint(ROOT / "src") + lint_random.lint(ROOT / "tests")
    if errors:
        print("\n".join(errors))
        raise Fail("the order of random numbers is open")
    errors = lint_links.lint(ROOT) if (ROOT / "docs").is_dir() else []         # the copies of selftest have no docs
    if errors:
        print("\n".join(errors))
        raise Fail(f"{len(errors)} link{'s' * (len(errors) > 1)} in the .md files lead nowhere. docs/structure.md says where a file is now")


def build(folder, compiler, *options, target="all"):
    """Configures if needed, then builds. Returns False when everything was already up to date."""
    cmake = need(["cmake"])
    ninja = need(["ninja"])
    if (ROOT / "src/script").exists():
        options += (f"-DQGE_LUA={dependency('lua').as_posix()}",)
    if (ROOT / "src/platform").exists():
        options += (f"-DQGE_SDL={sdl('-DQGE_SANITIZE=ON' in options).as_posix()}",)
    if (ROOT / "tools/cook").exists():
        options += (f"-DQGE_MSDFGEN={dependency('msdfgen').as_posix()}",)
    options += ("-DCMAKE_BUILD_TYPE=RelWithDebInfo",)   # said outright, or a folder that was made as Debug stays Debug
    settings = json.dumps([str(ROOT), str(compiler), cmake, ninja, options])
    stamp = folder / "check-settings.json"
    if not stamp.is_file() or stamp.read_text(encoding="utf-8") != settings:
        if (folder / "CMakeCache.txt").is_file():  # made by another compiler, or by WSL in the same folder
            for path in folder.iterdir():
                if path.name != "ready":            # the logs of the command that may be calling
                    shutil.rmtree(path) if path.is_dir() else path.unlink()
            Path(tempfile.gettempdir()).mkdir(parents=True, exist_ok=True)  # it was in there
        run([cmake, "-S", ROOT, "-B", folder, "-G", "Ninja", f"-DCMAKE_MAKE_PROGRAM={ninja}",
             f"-DCMAKE_C_COMPILER={compiler}", *options], "cmake configure failed")
        stamp.write_text(settings, encoding="utf-8")
    if (ROOT / "shaders").exists() and not find(["glslc"])[0]:
        print("  glslc not found: shaders are not built and GPU tests skip themselves")
    output = run([cmake, "--build", folder, "--target", target], "build failed")
    return "no work to do" not in output


def tests(what, *arguments):
    """Runs some of the tests in build/ and shows what they print."""
    output = run([BUILD / ("engine_tests" + EXE), *arguments], f"{what} failed", TEST_TIMEOUT_S)
    print("\n".join("  " + line.strip() for line in output.splitlines() if line.startswith("  ") or " passed" in line))


def unit_tests(folder, env=None, quick=False):
    """Runs every test once, spread over several processes, and returns the digests they printed, as {name: digest}.
    quick: the longest tests do a quarter of their rounds, see test_rounds in src/base/test.h. The copies of `selftest` always do."""
    quick = quick or "QGE_QUICK" in os.environ
    where = folder.relative_to(ROOT).as_posix()
    program, notes = folder / ("engine_tests" + EXE), folder / "test-times.json"
    names = run([program, "--list"], f"the tests in {where} do not start", TEST_TIMEOUT_S, env).split()
    took = json.loads(notes.read_text(encoding="utf-8")) if notes.is_file() else {}
    workers = min(12, max(2, (os.cpu_count() or 2) * 3 // 4))
    groups = [[0, []] for _ in range(workers * 4)]      # small ones: whoever is done takes the next, and a slow machine has the whole time limit for each
    for name in sorted(names, key=lambda name: -took.get(name, 100)):   # the longest first, each to whoever has least to do
        least = min(groups, key=lambda group: group[0])
        least[0] += took.get(name, 100) + 1
        least[1].append(name)

    def one(group):
        return run([program, "--tests=" + ",".join(group[1]), f"--shard={groups.index(group)}", *(["--quick=1"] if quick else [])], f"unit tests failed in {where}", TEST_TIMEOUT_S, env)

    groups = [group for group in groups if group[1]]
    with ThreadPoolExecutor(workers) as pool:
        outputs = list(pool.map(one, groups))
    notes.write_text(json.dumps({name: int(ms) for name, ms in re.findall(r"^time (\S+) (\d+)$", "\n".join(outputs), re.M)}), encoding="utf-8")
    passed = [re.search(r"^(\d+) tests passed$", output.strip().splitlines()[-1]) for output in outputs]
    if not all(passed):
        raise Fail(f"unit tests in {where} ended without a verdict")
    if sum(int(match[1]) for match in passed) != len(names):
        raise Fail(f"{len(names)} tests in {where}, but not all of them ran")
    print(f"  {where}: {sum(int(match[1]) for match in passed)} tests passed")
    return dict(re.findall(r"^digest (\S+) (\w+)$", "\n".join(outputs), re.M))


def goldens():
    """Compares the pictures of the CPU raster with the ones a person approved. They are the same bytes on every machine."""
    approved = sorted(GOLDENS.glob("*.ppm"))
    wrong = [golden.name for golden in approved
             if not (BUILD / "images" / golden.name).is_file() or (BUILD / "images" / golden.name).read_bytes() != golden.read_bytes()]
    if wrong:
        raise Fail(f"{', '.join(wrong)} differ from tests/goldens. Compare them with build/images. If the change is wanted, a person runs ./check bless")
    print(f"  goldens: {len(approved)} equal" if approved else "  goldens: none yet. A person looks at build/images/*_cpu.ppm and runs ./check bless")


def bless():
    """Makes the pictures of the last test run the approved ones. People only: it asks at a terminal and has no way around that."""
    if not sys.stdin.isatty():
        raise Fail("only a person may bless pictures, at a terminal")
    fresh = [image for image in sorted((BUILD / "images").glob("*_cpu.ppm"))
             if not (GOLDENS / image.name).is_file() or (GOLDENS / image.name).read_bytes() != image.read_bytes()]
    if not fresh:
        print("  nothing new to bless. ./check fast makes the pictures")
        return
    print("  Look at these first:\n" + "\n".join(f"    {image}" for image in fresh))
    if input("  Are they right? Type yes: ").strip() != "yes":
        raise Fail("nothing was blessed")
    GOLDENS.mkdir(parents=True, exist_ok=True)
    for image in fresh:
        shutil.copyfile(image, GOLDENS / image.name)


def others_at_work():
    """How much of the processor is used while this program does nothing, as a part of 1. Asked right after a measurement: builders compile side by side here."""
    if not WINDOWS:
        return 0.0
    import ctypes

    def times():
        idle, kernel, user = ctypes.c_uint64(), ctypes.c_uint64(), ctypes.c_uint64()      # the kernel's time contains the idle time
        ctypes.windll.kernel32.GetSystemTimes(ctypes.byref(idle), ctypes.byref(kernel), ctypes.byref(user))
        return idle.value, kernel.value + user.value

    before = times()
    time.sleep(1.5)
    after = times()
    return 1 - (after[0] - before[0]) / max(1, after[1] - before[1])


def on_battery():
    """A laptop on battery takes twice as long for the same work."""
    if not WINDOWS:
        return False
    import ctypes
    status = (ctypes.c_ubyte * 12)()  # SYSTEM_POWER_STATUS: the first byte is 0 without mains power
    return bool(ctypes.windll.kernel32.GetSystemPowerStatus(status)) and status[0] == 0


def fast():
    """Lints, builds, runs the unit tests. Those of src/sim record replays and play them back. The longest tests do a quarter of
    their rounds here, and all of them in `_sanitizers` and in the five builds of `full`."""
    start = time.monotonic()
    lint()
    compiled = build(BUILD, need(CLANG_NAMES, 18))
    print("  clang build ok" + ("" if compiled else ", nothing to do"))
    unit_tests(BUILD, quick=True)
    goldens()
    took = time.monotonic() - start
    if not compiled and took > FAST_LIMIT_S:
        slow = f"took {took:.1f} s with nothing to compile, the limit is {FAST_LIMIT_S} s"
        busy = others_at_work()
        if not on_battery() and busy < 0.15:
            raise Fail(slow)
        print(f"  {slow}. That says nothing " + (f"while other programs use {busy:.0%} of the processor" if busy >= 0.15 else "on battery") + ": measure again on a quiet PC, on mains power")


def cook_program():
    """The option that lets another clang build use the cook tool of build/, which would be the same program there."""
    build(BUILD, need(CLANG_NAMES, 18), target="cook")
    return f"-DQGE_COOK={(BUILD / ('cook' + EXE)).as_posix()}"


def compilers():
    """gcc and clang, slow and fast code: every digest must be the same number (PRD R1)."""
    clang, gcc = need(CLANG_NAMES, 18), need(GCC_NAMES, 13)
    variants = [("clang-O0", clang, "-O0"), ("clang-O3", clang, "-O3 -mavx2 -mfma"),
                ("gcc-O0", gcc, "-O0"), ("gcc-O3", gcc, "-O3 -mavx2 -mfma")]

    ready = cook_program()
    # gcc makes the cook tool itself, too. Not in the copies of selftest: there it only has to see that two builds disagree, and that takes minutes less.
    spared = (clang, gcc) if "QGE_QUICK" in os.environ else (clang,)

    def one(variant):
        name, compiler, flags = variant
        build(BUILD / name, compiler, f"-DQGE_OPTIMIZE={flags}", *([ready] if compiler in spared else []))
        return unit_tests(BUILD / name)

    with ThreadPoolExecutor(max_workers=2) as pool:
        results = list(pool.map(one, variants))
    wrong = [f"{digest} is {result.get(digest)} in {name} but {results[0].get(digest)} in {variants[0][0]}"
             for (name, _, _), result in zip(variants, results) for digest in sorted(results[0].keys() | result.keys())
             if result.get(digest) != results[0].get(digest)]
    if wrong:
        print("\n".join(wrong))
        raise Fail("compilers disagree on a result")
    print(f"  {len(results[0])} digests are equal in {', '.join(name for name, _, _ in variants)}")


def sanitizer_env(clang):
    # Named outright, because Ubuntu's clang does not find it through PATH.
    env = dict(os.environ, UBSAN_OPTIONS="print_stacktrace=1", ASAN_SYMBOLIZER_PATH=str(symbolizer(clang)))
    if WINDOWS:  # the sanitizer library is a DLL that no installer puts in PATH
        resources = run([clang, "-print-resource-dir"], "clang -print-resource-dir failed").strip()
        env["PATH"] = str(Path(resources) / "lib/windows") + os.pathsep + env["PATH"]
    return env


def sanitizers():
    clang = need(CLANG_NAMES, 18)
    fuzz = [] if WINDOWS else ["-DQGE_FUZZ=ON"]
    if any((ROOT / "tests").glob("*_test.c")):
        build(BUILD, clang, target="qge" + EXE)    # these start the program, and this build has none of its own
    build(BUILD / "sanitize", clang, "-DQGE_SANITIZE=ON", cook_program(), *fuzz)
    print("  sanitizer build ok")
    unit_tests(BUILD / "sanitize", sanitizer_env(clang))


def text():
    """Compares every glyph of the shipping font with its exact shape, from small print to the lens."""
    build(BUILD, need(CLANG_NAMES, 18))
    print(run([BUILD / ("font_check" + EXE), ROOT / "assets/fonts/noto-sans.ttf", BUILD / "assets/fonts/noto-sans.blob"],
              "too many wrong edge pixels in the font").rstrip())


COMPLAINT = re.compile(r"VUID|SYNC-HAZARD|Validation Error")  # validation writes to the program's output, not to SDL's log


def validation_env():
    env = dict(os.environ, VK_INSTANCE_LAYERS="VK_LAYER_KHRONOS_validation", VK_KHRONOS_VALIDATION_VALIDATE_SYNC="1",
               VK_VALIDATION_VALIDATE_SYNC="1", SDL_ASSERT="abort")
    if not WINDOWS:
        env.setdefault("VK_DRIVER_FILES", "/usr/share/vulkan/icd.d/lvp_icd.json")
    return env


def image_tests():
    """Runs every test with "gpu" in its name under Vulkan's validation. On Linux the driver is lavapipe, so no GPU is needed.
    Each test has a process of its own, as a game has: when one process opened and closed the driver forty times on a busy PC, a thread
    inside NVIDIA's driver crashed three times in some thirty runs, with none of our functions on its stack (decision 13)."""
    env = validation_env()
    tests = BUILD / ("engine_tests" + EXE)
    names = run([tests, "--list", "--filter=gpu"], "the image tests do not start", TEST_TIMEOUT_S, env).split()

    def one(name):
        return run([tests, f"--tests={name}", "--gpu=1", "--swap_ms=20000"], f"image test {name} failed", TEST_TIMEOUT_S, env)

    with ThreadPoolExecutor(max(1, min(4, (os.cpu_count() or 2) // 2))) as pool:
        outputs = list(pool.map(one, names))
    if not all(output.rstrip().endswith("\n1 tests passed") for output in outputs):
        raise Fail("an image test ended without a verdict")
    output = "\n".join(outputs)
    if COMPLAINT.search(output):
        print(output.rstrip())
        raise Fail("Vulkan validation complained during the image tests")
    skipped = [line.strip() for line in output.splitlines() if line.startswith("  skipped")]
    if skipped and not WINDOWS:  # SDL's invisible window needs an extension that Windows drivers lack
        raise Fail("image tests did not run, " + skipped[0])
    for line in dict.fromkeys(output.splitlines()):  # device, measurements
        if line.startswith("  "):
            print("  " + line)

    # A planted binding bug proves that validation is on and that the search above finds it. The driver may crash on it.
    planted = subprocess.run([tests, "--filter=gpu_planted_binding_bug", "--gpu=1", "--plant=1"], cwd=ROOT, env=env, timeout=TEST_TIMEOUT_S,
                             stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace").stdout
    if not COMPLAINT.search(planted):
        print(planted.rstrip())
        raise Fail("Vulkan validation missed a planted binding bug, so the image tests prove nothing")
    print(f"  image tests: {len(names)} passed, validation silent, planted binding bug reported")


def fuzz_parsers():
    """Runs every src/<module>/<name>_fuzz.c for 60 s, side by side, as <module>_<name>_fuzz. Seeds live in tests/corpus/ under the same name."""
    parsers = sorted(f"{path.parent.name}_{path.stem}" for path in (ROOT / "src").glob("*/*_fuzz.c"))
    env = sanitizer_env(need(CLANG_NAMES, 18))
    print(f"  fuzzing {', '.join(parsers)} for {FUZZ_S} s")

    def one(name):
        found = BUILD / "sanitize/corpus" / name  # new inputs go here and never into tests/
        found.mkdir(parents=True, exist_ok=True)
        seeds = ROOT / "tests/corpus" / name
        try:
            run([BUILD / "sanitize" / name, found, *([seeds] if seeds.is_dir() else []), f"-max_total_time={FUZZ_S}",
                 f"-artifact_prefix={BUILD}/{name}-"], "", FUZZ_S + 60, env)
        except Fail as failure:
            return f"{name}{failure}"

    with ThreadPoolExecutor(max_workers=max(1, (os.cpu_count() or 2) // 2)) as pool:
        bad = [failure for failure in pool.map(one, parsers) if failure]
    if bad:  # all of them: every round on GitHub takes a quarter of an hour
        raise Fail("found a bad input: " + ", ".join(bad))
    print("  fuzzing clean")


def full():
    """Everything that needs no person and no real GPU. Linux only."""
    if WINDOWS:
        raise Fail("full needs Linux. Run it in WSL2 or let CI run it")
    fast()
    compilers()
    sanitizers()
    script()
    cook()
    cook_twice()
    portable()
    agent()
    export()
    text()
    image_tests()
    slice()
    fuzz_parsers()


def bench():
    """Runs every src/*/*_bench.c. They print medians and p99, and fail above a limit of their own."""
    build(BUILD, need(CLANG_NAMES, 18))
    print(run([BUILD / ("engine_bench" + EXE)], "a benchmark is over its limit").rstrip())


# ---- the game ---------------------------------------------------------------------------------------

def png(ppm):
    """Turns a picture of tests/shots/shots.c into a PNG file next to it, for people."""
    header, size, _, pixels = ppm.read_bytes().split(b"\n", 3)
    if header != b"P6":
        raise Fail(f"{ppm} is not a picture")
    width, height = map(int, size.split())
    rows = b"".join(b"\0" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))

    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))

    ppm.with_suffix(".png").write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                                        + chunk(b"IDAT", zlib.compress(rows, 1)) + chunk(b"IEND", b""))
    ppm.unlink()


def slice():
    """Plays 30 minutes and replays them in another process, and a minute in the test room, replays what people recorded, and draws both games."""
    build(BUILD, need(CLANG_NAMES, 18))
    desk, room = BUILD / "recorded.replay", BUILD / "room.replay"

    def play(replay, game, what, *recording):
        replay.unlink(missing_ok=True)
        run([BUILD / ("engine_tests" + EXE), *recording, "--write=1"], f"recording {what} failed", TEST_TIMEOUT_S)
        run([PROGRAM, "replay", game, replay], f"{what} does not replay", TEST_TIMEOUT_S)
        return f"  {what}, recorded by a robot in one process, replays the same in another: {replay.stat().st_size} bytes"

    with ThreadPoolExecutor(4) as pool:                      # four at once, and the ten minutes of Ember Hall first, for nothing takes longer
        hall = ember_hall.start(pool, lambda command, wrong: run(command, f"samples/ember-hall: {wrong}", TEST_TIMEOUT_S), PROGRAM, ROOT / "samples/ember-hall", BUILD / "ember_hall")
        for played in [pool.submit(play, desk, ROOT / "samples/switchboard", "a session of 30 minutes", "--filter=session_recording", f"--ticks={30 * 60 * 60}"),
                       pool.submit(play, room, ROOT / "tests/projects/room", "a minute in the test room", "--filter=session_room_replays_in_a_new_process", "--room_ticks=3600")]:
            print(played.result())
        for line in hall:
            print(f"  samples/ember-hall: {line}")
    parts = BUILD / "parts_test"                          # what `qge add` gives to a game, in a small game that uses all of it
    shutil.rmtree(parts, ignore_errors=True)
    shutil.copytree(ROOT / "tests/projects/parts", parts)
    for part in ("film", "talk"):                         # talk brings menu along
        run([PROGRAM, "add", part, parts], f"qge add {part}", TEST_TIMEOUT_S)
    run([PROGRAM, "check", parts], "tests/projects/parts has a mistake", TEST_TIMEOUT_S)
    print("  tests/projects/parts: " + run([PROGRAM, "play", parts], "tests/projects/parts: a test did not pass", TEST_TIMEOUT_S).strip().splitlines()[-1])
    ferry = ROOT / "samples/night-ferry"
    run([sys.executable, ferry / "make/paint.py", "--check"], "samples/night-ferry: its pictures are not those of make/paint.py", TEST_TIMEOUT_S)
    run([PROGRAM, "check", ferry], "samples/night-ferry has a mistake", TEST_TIMEOUT_S)
    print("  samples/night-ferry: " + run([PROGRAM, "play", ferry], "samples/night-ferry: a test did not pass", TEST_TIMEOUT_S).strip().splitlines()[-1])
    cloud = ROOT / "samples/weather-permitting"           # both ways that it can end
    run([PROGRAM, "check", cloud], "samples/weather-permitting has a mistake", TEST_TIMEOUT_S)
    print("  samples/weather-permitting: " + run([PROGRAM, "play", cloud], "samples/weather-permitting: a test did not pass", TEST_TIMEOUT_S).strip().splitlines()[-1])
    tallow = ROOT / "samples/tallow"                      # it uses what `qge add` gives, and so does the template: each has a copy of its own, and they stay the same
    for copy in [one for folder in (tallow, ROOT / "kit/templates/side", ROOT / "kit/templates/pixel") for name in ("runner", "rooms", "map") if (one := folder / f"{name}.lua").read_bytes() != (ROOT / "kit/parts" / one.name).read_bytes()]:
        raise Fail(f"{copy.relative_to(ROOT).as_posix()} is not kit/parts/{copy.name}: copy it again")
    with ThreadPoolExecutor(3) as pool:                   # first what the pictures and sounds are made of, then the climb to its end
        made = [pool.submit(run, [sys.executable, tallow / f"make/{one}.py", "--check"], f"samples/tallow: its files are not those of make/{one}.py", TEST_TIMEOUT_S) for one in ("make", "tones")]
        run([PROGRAM, "check", tallow], "samples/tallow has a mistake", TEST_TIMEOUT_S)
        print("  samples/tallow: " + run([PROGRAM, "play", tallow], "samples/tallow: a test did not pass", TEST_TIMEOUT_S).strip().splitlines()[-1])
        for one in made:
            one.result()
    recordings = sorted((ROOT / "tests/replays").glob("*/*.replay"))
    for recording in recordings:  # each next to the scripts it was made with
        run([PROGRAM, "replay", recording.parent, recording], f"{recording} does not replay", TEST_TIMEOUT_S)
    print(f"  recordings of people: {len(recordings)} replay the same" if recordings else "  recordings of people: none yet, see tests/replays/README.md")

    pictures = BUILD / "pictures"
    if pictures.is_dir():
        shutil.rmtree(pictures)
    pictures.mkdir()
    drawings = [("shots", ROOT / "samples/switchboard", pictures), ("shots", ROOT / "tests/projects/room", pictures, 90, 700), ("room_shots", pictures)]      # the last is no game: it shows all that draw3d can do
    with ThreadPoolExecutor() as pool:
        output = "".join(pool.map(lambda words: run([BUILD / (words[0] + EXE), *map(str, words[1:])], f"{words[0]} {words[1]} failed", TEST_TIMEOUT_S, validation_env()), drawings))
    if COMPLAINT.search(output):
        print(output.rstrip())
        raise Fail("Vulkan validation complained while the game was drawn")
    with ThreadPoolExecutor() as pool:
        drawn = len(list(pool.map(png, sorted(pictures.glob("*.ppm")))))
    print(f"  {drawn} pictures for people in {pictures}, validation silent")


# ---- scripts and assets ---------------------------------------------------------------------------

def script():
    """The long versions of the script tests, the hidden-state test on samples/switchboard/, and G5: saving a file to its first tick."""
    build(BUILD, need(CLANG_NAMES, 18))
    reload = "script_reload_after_saving_a_file"
    names = run([BUILD / ("engine_tests" + EXE), "--list", "--filter=script"], "the script tests do not start", TEST_TIMEOUT_S).split()
    tests("the script host", "--tests=" + ",".join(name for name in names if name != reload), "--script_full=1")
    for again in (True, True, False):   # the slowest of 20 saves has to stay under the limit, and one save is late when builders compile
        try:
            return tests("saving a file to its first tick", f"--tests={reload}", "--script_full=1")
        except Fail:
            busy = others_at_work()
            if not again or busy < 0.15:
                raise
            print(f"  measured while other programs use {busy:.0%} of the processor: once more")


def cook():
    """Turns assets/ into build/assets/ and loads the result."""
    build(BUILD, need(CLANG_NAMES, 18))
    print(run([PROGRAM, "cook", ROOT / "assets", BUILD / "assets"], "cooking failed").rstrip())
    tests("loading what was cooked", "--filter=assets_cooked", "--cooked=1")


def cook_twice():
    """Two clean cooks must agree in every byte. Then the cook tool's own tests, with small made-up files."""
    build(BUILD, need(CLANG_NAMES, 18))

    def tree(folder):
        return {path.relative_to(folder).as_posix(): path.read_bytes() for path in sorted(folder.rglob("*")) if path.is_file()}

    with tempfile.TemporaryDirectory(prefix="qge-cook-") as folder:
        first, second = Path(folder) / "first", Path(folder) / "a longer name"
        for output in (first, second):
            run([PROGRAM, "cook", ROOT / "assets", output], "cooking failed")
        a, b = tree(first), tree(second)
        different = sorted(name for name in a.keys() | b.keys() if a.get(name) != b.get(name))
        if different or not a:
            raise Fail(f"two cooks differ in {', '.join(different) or 'nothing, because there are no files'}")
        print(f"  two clean cooks are equal: {len(a)} files, {sum(map(len, a.values()))} bytes")
    print(run([sys.executable, ROOT / "tools/cook/cook_test.py", PROGRAM, "cook"], "the cook tests failed").rstrip())


# ---- the program in one file ------------------------------------------------------------------------

# What every PC has. The C and C++ runtimes are not on this list: they have to be inside.
SYSTEM_LIBRARIES = {
    "advapi32.dll", "bcrypt.dll", "cfgmgr32.dll", "comdlg32.dll", "gdi32.dll", "imm32.dll", "kernel32.dll", "ntdll.dll", "ole32.dll", "oleaut32.dll",
    "setupapi.dll", "shell32.dll", "user32.dll", "version.dll", "winmm.dll",
    "ld-linux-x86-64.so.2", "libc.so.6", "libdl.so.2", "libm.so.6", "libpthread.so.0", "librt.so.1",
}


def needed_libraries(program):
    """The names of the libraries that the system loads together with this program."""
    if not WINDOWS:
        return re.findall(r"\(NEEDED\).*\[(.+)\]", run([need(["readelf"]), "-d", program], "readelf failed"))
    data = program.read_bytes()
    pe, = struct.unpack_from("<I", data, 0x3C)
    sections, optional = struct.unpack_from("<H", data, pe + 6)[0], struct.unpack_from("<H", data, pe + 20)[0]

    def place(address):  # from an address in memory to one in the file
        for i in range(sections):
            size, start, raw_size, raw = struct.unpack_from("<4I", data, pe + 24 + optional + i * 40 + 8)
            if start <= address < start + max(size, raw_size):
                return address - start + raw
        raise Fail(f"{program} has an import table that cannot be read")

    def text(address):
        at = place(address)
        return data[at:data.index(b"\0", at)].decode()

    names = []
    for entry, size, name_at in ((1, 20, 12), (13, 32, 4)):  # imports, and those that wait until they are used
        table, = struct.unpack_from("<I", data, pe + 24 + 112 + entry * 8)
        at = place(table) if table else 0
        while table and struct.unpack_from("<I", data, at + name_at)[0]:
            names.append(text(struct.unpack_from("<I", data, at + name_at)[0]))
            at += size
    return names


def carried(program, folder, root=ROOT):
    """Unpacks the program into the folder. Its templates and its help must be those of the project, byte for byte, and no others."""
    run([root / "build" / ("cook" + EXE), "unpack", program, folder], "the program has no files inside")
    wanted = {f"{to}/{path.relative_to(root / name).as_posix()}": path for name, to in (("kit", "kit"), ("samples/switchboard", "kit/templates/desk"))
              for path in (root / name).rglob("*") if path.is_file() and not path.name.startswith("test_") and not any(part.startswith(".") or part == "export" for part in path.relative_to(root / name).parts)}
    wanted["licences.txt"] = root / "assets/licences.txt"
    inside = {path.relative_to(folder).as_posix(): path for path in (folder / "kit").rglob("*") if path.is_file()}
    inside |= {path.name: path for path in folder.glob("*.txt")}
    wrong = [f"{name} is missing" for name in wanted.keys() - inside.keys()] + [f"{name} has no source" for name in inside.keys() - wanted.keys()]
    wrong += [f"{name} is not the one of the project" for name in wanted.keys() & inside.keys() if wanted[name].read_bytes() != inside[name].read_bytes()]
    if wrong or not all(any(name.startswith(start) for name in inside) for start in ("kit/api/qge.lua", "kit/parts/menu.lua", "kit/templates/empty/", "kit/templates/desk/", "kit/templates/room/", "kit/templates/side/", "kit/templates/pixel/")):
        raise Fail(f"in {Path(program).name}: {', '.join(sorted(wrong)) or 'a template or the help is missing'}")
    return sorted(inside)


def editor_alone(program, project, alone, env):
    """The editor in a window that nobody sees. What somebody drops into the project while it is open is imported by itself."""
    editor = subprocess.Popen([program, "edit", project], cwd=alone, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    cooked, assets = project / ".qge/cooked", project / "assets"

    def until(what, ok):
        end = time.monotonic() + 60
        while not ok():
            if editor.poll() is not None or time.monotonic() > end:
                editor.kill()
                raise Fail(f"{what}, exit code {editor.poll()}\n{editor.communicate()[0].decode(errors='replace')}")
            time.sleep(0.05)
    try:
        until("the editor does not open the project", lambda: (project / ".qge/program").is_file())
        for made, name, to in (("images/waves.blob", "slope.jpg", "images/waves@3x2.jpg"), ("sounds/bell.blob", "tone.ogg", "sounds/bell.ogg"), ("models/figure.blob", "blender.glb", "models/figure.glb")):
            shutil.copy(ROOT / "tests/corpus/cook" / name, assets / to)
            until(f"{to} is not imported by itself", lambda: (cooked / made).is_file())
        columns, rows = struct.unpack_from("<8x2I", (cooked / "images/waves.blob").read_bytes(), 40)
        if (columns, rows) != (3, 2):
            raise Fail(f"waves@3x2.jpg became {columns} by {rows} pictures")
    finally:
        editor.kill()
        editor.communicate()
    for made in ("images/waves@3x2.jpg", "sounds/bell.ogg", "models/figure.glb"):
        (assets / made).unlink()
    run([program, "cook", assets, cooked], "importing again failed", env=env, cwd=alone)
    print("  its editor opens there, and a sheet, a sound and a figure from Blender that come into the project are imported by themselves")


def portable():
    """Copies the program alone into an empty folder. There it has to import a project and play, with nothing but the system.
    Then it is made again from nothing and has to be the same, and it is replaced while it runs."""
    build(BUILD, need(CLANG_NAMES, 18))
    libraries = needed_libraries(PROGRAM)
    foreign = [name for name in libraries if name.lower() not in SYSTEM_LIBRARIES]
    if foreign or not libraries:
        raise Fail(f"the program needs {', '.join(foreign) or 'nothing, which cannot be'}")
    print(f"  needs only the system: {', '.join(sorted(libraries, key=str.lower))}")

    env = dict(os.environ) if WINDOWS else validation_env()
    env.pop("VK_INSTANCE_LAYERS", None)
    if WINDOWS:  # no compiler, no SDK
        env["PATH"] = os.pathsep.join([os.environ["SystemRoot"] + "/System32", os.environ["SystemRoot"]])
    with tempfile.TemporaryDirectory(prefix="qge-portable-", ignore_cleanup_errors=True) as folder:
        alone = Path(folder) / "only the program \u00fc\u65e5"
        project = alone / "my game"
        for name in ("images", "models", "sounds"):
            (project / "assets" / name).mkdir(parents=True)
        program = alone / PROGRAM.name
        shutil.copy2(PROGRAM, program)
        run([sys.executable, ROOT / "tools/cook/check/make_test_model.py", project / "assets/models/robot.glb"], "no test model")
        shutil.copy(ROOT / "tests/corpus/cook/slope.jpg", project / "assets/images/slope@3x2.jpg")
        shutil.copy(ROOT / "tests/corpus/cook/tone.ogg", project / "assets/sounds")
        shutil.copy(ROOT / "kit/templates/empty/main.lua", project)
        run([program, "cook", project / "assets", project / ".qge/cooked"], "importing without the build folder failed", env=env, cwd=alone)
        blobs = sorted(path.relative_to(project / ".qge/cooked").as_posix() for path in project.rglob("*.blob"))
        if blobs != ["images/slope.blob", "models/robot.blob", "sounds/tone.blob"]:
            raise Fail(f"importing gave {blobs}")
        print(f"  alone in an empty folder it imports {', '.join(blobs)}")

        def play(which, game, where):  # the last line says where the game is and what its picture is
            return run([which, "run", game, "--ticks", 120], f"{game} does not run", TEST_TIMEOUT_S, env, where).strip().splitlines()[-1]

        play(program, project, alone)
        if find(["glslc"])[0] and not WINDOWS and "no graphics card" in play(program, project, alone):
            raise Fail("Linux has lavapipe, so the program has to draw there")
        packed, original = play(program, "pack:/kit/templates/desk", alone), play(PROGRAM, ROOT / "samples/switchboard", ROOT)
        if packed != original:
            raise Fail(f"alone: {packed}. In the build folder: {original}")
        print(f"  it plays the project, and its own template as in the build folder: {packed}")
        play(program, "pack:/kit/templates/empty", alone)
        friend = Path(folder) / "a friend"                     # somebody who gets nothing but the finished game
        friend.mkdir()
        run([program, "export", project, "--to", friend / f"game{EXE}"], "it exports nothing", TEST_TIMEOUT_S, env, alone)
        exported, original = (run(line, f"{line[0]} does not play", TEST_TIMEOUT_S, env, where).strip().splitlines()[-1]
                              for line, where in (([friend / f"game{EXE}", "--try", "run", "--ticks", 120], friend), ([program, "run", project, "--ticks", 120], alone)))
        if exported != original:
            raise Fail(f"exported: {exported}. In the project: {original}")
        print(f"  it exports the project as one file of {(friend / f'game{EXE}').stat().st_size / 1e6:.1f} MB, and that is the same game")
        if not WINDOWS:
            editor_alone(program, project, alone, dict(env, SDL_VIDEO_DRIVER="offscreen", XDG_DATA_HOME=str(Path(folder) / "home"), XDG_CONFIG_HOME=str(Path(folder) / "home")))
        for name in ("room", "side", "pixel"):
            clean = Path(folder) / "clean" / name                  # somebody may have played in the folder of the template, and then it has cooked images
            shutil.copytree(ROOT / "kit/templates" / name, clean, ignore=shutil.ignore_patterns(".qge"))
            packed, original = play(program, f"pack:/kit/templates/{name}", alone), play(PROGRAM, clean, ROOT)
            if packed != original:
                raise Fail(f"the template {name} alone: {packed}. In the build folder: {original}")
        rest = sorted(path.name for path in alone.iterdir())
        if rest != sorted([program.name, project.name]):
            raise Fail(f"it left something behind: {rest}")
        print(f"  it carries {', '.join(carried(program, Path(folder) / 'inside'))}")
        for missing in ("kit/api/qge.lua", "kit/templates/empty/main.lua"):  # and would the lines above notice?
            less = Path(folder) / ("without " + Path(missing).stem)
            less.mkdir()
            lines = (BUILD / "pack.list").read_text(encoding="utf-8").splitlines()
            (less / "list").write_text("\n".join(line for line in lines if not line.startswith((missing + "=", "assets="))), encoding="utf-8")
            run([BUILD / ("cook" + EXE), "pack", less / "pack", less / "list"], "packing failed")
            run([BUILD / ("cook" + EXE), "join", PROGRAM, less / "pack", less / PROGRAM.name], "joining failed")
            try:
                carried(less / PROGRAM.name, less / "inside")
            except Fail as fail:
                if f"{missing} is missing" not in str(fail):
                    raise
            else:
                raise Fail(f"nobody notices a program without {missing}")
        print("  a program that was packed without the help, or without the empty template, does not pass")

        # A program that runs is replaced, goes on, and is gone after the next time.
        running = subprocess.Popen([program, "run", "pack:/kit/templates/desk", "--ticks", "9999999"], env=env, cwd=alone, stdin=subprocess.DEVNULL,
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            time.sleep(1)
            join = [BUILD / ("cook" + EXE), "join", PROGRAM, BUILD / "qge.pack", program]
            run(join, "a running program cannot be replaced")
            if running.poll() is not None:
                raise Fail("the program ended when it was replaced")
            play(program, project, alone)
        finally:
            running.kill()
            running.wait()
        for _ in range(50):  # the system lets go of a file a moment after its program
            run(join, "the program cannot be replaced")
            rest = sorted(path.name for path in alone.iterdir())
            if rest == sorted([program.name, project.name]):
                break
            time.sleep(0.1)
        else:
            raise Fail(f"replacing it left something behind: {rest}")
        print("  it is replaced while it runs, and goes on")

    before = PROGRAM.read_bytes()
    for path in (PROGRAM, BUILD / "bare" / PROGRAM.name, BUILD / "qge.pack"):
        for wait in range(50):
            try:
                path.unlink()
                break
            except PermissionError:                          # here, too, the system lets go of a program a moment after its end
                if wait == 49:
                    raise
                time.sleep(0.1)
    build(BUILD, need(CLANG_NAMES, 18))
    if PROGRAM.read_bytes() != before:
        raise Fail("the same code and files made a different program")
    pack = (BUILD / "qge.pack").stat().st_size
    print(f"  made again it is the same, byte for byte: {len(before) - pack} bytes of program, {pack} bytes of files")


# ---- the commands for agents ----------------------------------------------------------------------

def agent():
    """Makes a game from each template, plays it, breaks it, looks at it and reads it, as a coding agent does, and compares every answer."""
    build(BUILD, need(CLANG_NAMES, 18))
    with tempfile.TemporaryDirectory(prefix="qge-agent-", ignore_cleanup_errors=True) as folder:
        try:
            agent_gate.check(PROGRAM, Path(folder).resolve(), ROOT / "tests/projects/room", ROOT / "tests/projects/border")
        except agent_gate.Wrong as wrong:
            raise Fail(wrong)


def export():
    """Makes finished games of four projects, takes each to a folder with nothing else in it, plays it there, and damages it."""
    run([sys.executable, ROOT / "tools/make/licences.py", "--check"], "the notices are out of date")
    build(BUILD, need(CLANG_NAMES, 18))
    with tempfile.TemporaryDirectory(prefix="qge-export-", ignore_cleanup_errors=True) as folder:
        try:
            export_gate.check(PROGRAM, BUILD / ("cook" + EXE), ROOT, Path(folder).resolve())
        except export_gate.Wrong as wrong:
            raise Fail(wrong)


# ---- game rules -----------------------------------------------------------------------------------

def rules():
    """Plays samples/switchboard/ against the fake engine, with the pinned Lua."""
    source = dependency("lua")
    lua = DEPS / f"lua-{DEPENDENCIES['lua'][1][:12]}-{sys.platform}{EXE}"
    if not lua.is_file():
        compiler = find(CLANG_NAMES, 18)[0] or need(GCC_NAMES, 13)
        run([compiler, "-O2", "-std=c99", "-w", source / "onelua.c", "-o", lua, *([] if WINDOWS else ["-lm"])], "Lua build failed")
    output = run([lua, ROOT / "docs/prototypes/script/shift_test.lua", (ROOT / "samples/switchboard").as_posix()],
                 "the shift in samples/switchboard/ does not play through", RULES_LIMIT_S)
    print("  " + output.strip())


# ---- selftest -------------------------------------------------------------------------------------

FAILING_TEST = '''#include "base/test.h"
TEST(planted_failing_test) {
    volatile int one = 1;
    CHECK(one + one == 3);
}
'''
HEAP_OVERFLOW = '''#include "base/test.h"
#include <stdlib.h>
TEST(planted_heap_overflow) {
    volatile int past_the_end = 16;
    volatile char *bytes = malloc(16);
    bytes[past_the_end] = 1;
    free((void *)bytes);
}
'''
INT_OVERFLOW = '''#include "base/test.h"
#include <limits.h>
TEST(planted_int_overflow) {
    volatile int big = INT_MAX;
    CHECK(big + 1 != 7);
}
'''
BAD_PARSER = '''#include <stddef.h>
#include <stdint.h>
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size < 2 || data[0] != 'Q') return 0;
    volatile uint8_t past_the_end = data[size];
    (void)past_the_end;
    return 0;
}
'''
# On Linux the real `full` must catch a memory bug, once: it builds five times. Windows has no `full`, so it runs that step alone.
MEMORY_CHECK = "_sanitizers" if WINDOWS else "full"
TWO_DRAWS = '''#include "base/base.h"
#include "base/test.h"
static uint32_t less(uint32_t a, uint32_t b) { return a - b; }
TEST(planted_order) {
    Pcg32 r; pcg32_seed(&r, 1, 1); CHECK(less(pcg32_below(&r, 9), pcg32_below(&r, 9)) < 9);
}
'''
DIFFERENT = '''#include "base/test.h"
TEST(planted_difference) {
#ifdef __clang__
    test_digest("planted", 1);
#else
    test_digest("planted", 2);
#endif
}
'''
FAULTS = [  # name, command that must catch it, planted file, its text, what the report must contain
    ("forbidden include", "fast", "src/base/planted.c", '#include "gpu/gpu.h"\n', ["src/base/planted.c:1: base may not include gpu"]),
    ("open order", "fast", "src/base/planted_test.c", TWO_DRAWS, ["src/base/planted_test.c:5: two random numbers in one expression"]),
    ("failing test", "fast", "src/base/planted_test.c", FAILING_TEST, ["src/base/planted_test.c:4: failed: one + one == 3"]),
    ("heap overflow", MEMORY_CHECK, "src/base/planted_test.c", HEAP_OVERFLOW, ["heap-buffer-overflow", "planted_test.c:6"]),
    ("integer overflow", "_sanitizers", "src/base/planted_test.c", INT_OVERFLOW, ["signed integer overflow", "planted_test.c:5"]),
]
if not WINDOWS:
    FAULTS.append(("compilers that disagree", "full", "src/base/planted_test.c", DIFFERENT, ["planted is 0000000000000002 in gcc-O0"]))
    FAULTS.append(("parser bug", "_fuzz", "src/base/planted_fuzz.c", BAD_PARSER, ["heap-buffer-overflow", "planted_fuzz.c:6"]))

LINT_CASES = [  # including file, include line, allowed
    ("src/sim/sim.c", '#include "base/base.h"', True),
    ("src/sim/sim.c", '#include "sim/private.h"', True),
    ("src/sim/sim.c", '#include <stdint.h>', True),
    ("src/sim/sim.c", '// #include "gpu/gpu.h"', True),
    ("src/sim/sim_test.c", '#include "base/test.h"', True),
    ("src/sim/sim_test.c", '#include <stdio.h>', True),
    ("src/desk/desk.c", '#include "script/qge_script.h"', True),
    ("src/desk/desk.c", '#include "session/session.h"', False),      # the session is made of the desk, not the other way round
    ("src/gpu/gpu.c", '#include <SDL3/SDL_gpu.h>', True),
    ("src/main.c", '#include "platform/platform.h"', True),
    ("src/sim/sim.c", '#include "platform/platform.h"', False),       # upwards
    ("src/sim/sim.c", '  #  include   "../gpu/gpu.h" // why not', False),
    ("src/sim/sim.c", '/* a */ #include "gpu/gpu.h"', False),
    ("src/sim/sim.c", '#include <gpu/gpu.h>', False),
    ("src/sim/sim.c", '#include GPU_HEADER', False),
    ("src/sim/sim.c", '#include <time.h>', False),                     # clocks
    ("src/sim/sim.c", '#include "base/test.h"', False),                # tests only
    ("src/draw2d/draw2d.c", '#include "platform/platform.h"', False),  # rows are not transitive
    ("src/draw2d/draw2d.c", '#include "gpu/gpu_vulkan.h"', False),     # private header
    ("src/draw2d/draw2d.c", '#include <SDL3/SDL.h>', False),           # library of another module
    ("src/text/text.c", '#include <vulkan/vulkan.h>', False),          # unknown library
    ("src/light/light.c", '#include <stdint.h>', False),               # parked module
]


def lint_cases():
    for file, line, allowed in LINT_CASES:
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / file
            path.parent.mkdir(parents=True)
            path.write_text(line + "\n", encoding="utf-8")
            errors = lint_includes.lint(Path(folder) / "src")
        if bool(errors) == allowed:
            raise Fail(f"the include linter {'refuses' if allowed else 'allows'} {line!r} in {file}")
    print(f"  ok       include linter, {len(LINT_CASES)} cases")
    with tempfile.TemporaryDirectory() as folder:
        page = Path(folder) / "docs/page.md"
        page.parent.mkdir()
        page.write_text("[here](page.md#top) [web](https://example.com/x)\n[gone](../gone.md)\n", encoding="utf-8")
        if lint_links.lint(Path(folder)) != ["docs/page.md:2: there is no ../gone.md"]:
            raise Fail("the link linter does not find a link that leads nowhere, or finds others")
    print("  ok       link linter")


def try_moves(copy):
    """In a copy that is built, a template gets another name, and a script, a shader and a sound are deleted. The next program must not carry the old ones."""
    (copy / "kit/templates/empty/main.lua").rename(copy / "kit/templates/empty/start.lua")
    script, shader, sound = (sorted(path for path in (copy / folder).glob(files) if not path.name.startswith("test_"))[-1]
                             for folder, files in (("samples/switchboard", "*.lua"), ("shaders", "*.hlsl"), ("assets/sounds", "*.wav")))
    for path in (script, shader, sound):
        path.unlink()
    run([need(["cmake"]), "--build", copy / "build", "--target", "one_file"], "building again failed")
    names = carried(copy / "build" / PROGRAM.name, copy / "inside", copy)
    left = [path.name for path in (copy / "inside").rglob("*") if path.name.split(".")[0] in (shader.stem, sound.stem)]
    if left or "kit/templates/empty/start.lua" not in names:
        raise Fail(f"after deleting {shader.name} and {sound.name} the program carries {', '.join(left + names)}")
    return f"the program follows a renamed template and a deleted {script.name}, {shader.name} and {sound.name}"


def try_copy(command, planted=None, text="", then=None):
    """Runs one command in a temporary copy of the project, with a fault planted in it. Then `then`, if it passed."""
    with tempfile.TemporaryDirectory(prefix="qge-selftest-", ignore_cleanup_errors=True) as folder:
        copy = Path(folder) / "qge"
        for name in ("src", "tests", "tools"):
            shutil.copytree(ROOT / name, copy / name, ignore=shutil.ignore_patterns("__pycache__"))
        shutil.copy(ROOT / "CMakeLists.txt", copy)
        if planted:  # only the planted one, for the real ones take minutes in each build. That they pass is what the copies without a fault show
            others = [*(copy / "src").glob("*/*_fuzz.c"), *(copy / "tests").glob("*_test.c"), *(copy / "src").glob("*/*_test.c")]
            for path in others:
                if path.parent.name != "base":
                    path.unlink()
            (copy / planted).write_text(text, encoding="utf-8")
        for name in ("shaders", "third_party", "assets", "kit", "samples/switchboard"):
            if (ROOT / name).is_dir():
                shutil.copytree(ROOT / name, copy / name)
        for known in ("build/test-times.json", "build/sanitize/test-times.json"):      # or all long tests may land in the same process
            if (ROOT / known).is_file():
                (copy / known).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy(ROOT / known, copy / known)
        done = subprocess.run([sys.executable, copy / "tools/check.py", command], env=dict(os.environ, QGE_DEPS=str(DEPS), QGE_QUICK="1"), stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace", timeout=600)
        if then and done.returncode == 0:
            try:
                return 0, then(copy)
            except Fail as fail:
                return 1, str(fail)
        return done.returncode, done.stdout.replace("\\", "/")  # clang on Windows prints backslashes


def selftest():
    """Plants known faults in temporary copies and proves that each one is caught."""
    lint_cases()
    for name in DEPENDENCIES:
        dependency(name)  # or the copies would all download it at once, into one folder
    for sanitize in (False, True):
        sdl(sanitize)     # and build it there
    with ThreadPoolExecutor(max_workers=3) as pool:
        # Without the faults the copy must pass. Otherwise "it failed" would prove nothing.
        # On Linux `full` runs all tests with the sanitizers next to this, in a fresh checkout. There the copy has the planted test alone, without its fault.
        harmless = () if WINDOWS else ("src/base/planted_test.c", FAILING_TEST.replace("== 3", "== 2"))
        clean = {"fast": pool.submit(try_copy, "fast", then=try_moves), "_sanitizers": pool.submit(try_copy, "_sanitizers", *harmless)}
        faults = [(fault, pool.submit(try_copy, *fault[1:4])) for fault in FAULTS]
        problems = []
        for command, job in clean.items():
            code, output = job.result()
            print(f"  {'ok' if code == 0 else 'BROKEN':<9}no fault: {command.strip('_')} passes")
            if code == 0 and command == "fast":
                print("           " + output)
            if code != 0:
                problems.append("a clean copy fails")
                print(output)
        for (name, command, planted, _, expected), job in faults:
            code, output = job.result()
            caught = code != 0 and all(part in output for part in expected)
            print(f"  {'caught' if caught else 'MISSED':<9}{name}, by {command.strip('_')}")
            if caught:
                shown = [line.strip() for line in output.splitlines() if any(part in line for part in expected)]
                print("           " + shown[0][:150])
            else:
                problems.append(f"{name} was not caught")
                print(output)
    if problems:
        raise Fail("; ".join(problems))


# ---- commands -------------------------------------------------------------------------------------

GCC_SCRIPT = r"""
one() {   # -O0 and -O3 like ./check full, and compiled for real: some warnings only come when the optimiser has looked
  gcc -std=c17 -c -o /dev/null $2 -ffp-contract=off -Wall -Wextra -Wshadow -Wstrict-prototypes -Wvla -Werror -Isrc \
    -isystem "$DEPS/SDL/include" -isystem "$DEPS/lua" -isystem third_party -isystem third_party/kb -isystem third_party/miniaudio -isystem third_party/stb \
    '-DQGE_BUILD="b"' '-DQGE_TEST_FONT="f"' '-DQGE_SOURCE="s"' '-DQGE_FAKE_STEAM="k"' "$1" 2>&1 | grep error
}
export -f one
for level in -O0 "-O3 -mavx2 -mfma"; do ls src/*/*.c src/main.c tests/*.c tests/*/*.c | grep -v "miniaudio_impl" | sed "s/$/ '$level'/"; done | xargs -P $(nproc) -d '\n' -I{} bash -c "one {}"
echo looked at everything
"""


# Every src/*/*_fuzz.c with tests/support/fuzz_gcc.c, side by side. SDL is not there on Linux: what is missing is an address of 0, and no parser calls it.
GCC_FUZZ_SCRIPT = r"""
OUT=$(mktemp -d /tmp/qge-fuzz.XXXXXX); export OUT; trap 'rm -r "$OUT"' EXIT; mkdir -p build/fuzz
one() {
  gcc -std=c17 -c -o "$OUT/$(echo "$1" | tr '/ ' __).o" -O1 -g '-DQGE_SOURCE="."' -ffp-contract=off -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer $2 -w -Isrc \
    -isystem "$DEPS/SDL/include" -isystem "$DEPS/lua" -isystem third_party -isystem third_party/kb -isystem third_party/miniaudio -isystem third_party/stb "$1" 2>&1
}
try() {
  gcc -fsanitize=address,undefined -o "$OUT/$1" "$OUT/$2.o" "$OUT/tests_support_fuzz_gcc.c.o" "$OUT/engine.a" -lm -Wl,--unresolved-symbols=ignore-all 2>&1 | grep -E "error|multiple" && return
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 "$OUT/$1" "$SECONDS_EACH" "build/fuzz/$1.input" "tests/corpus/$1" > "build/fuzz/$1.log" 2>&1
  if grep -q "^clean" "build/fuzz/$1.log"; then echo "$1 $(tail -1 "build/fuzz/$1.log")"; else echo "$1 FOUND $(grep -m1 -E "runtime error|ERROR: Addr|Assertion" "build/fuzz/$1.log"), see build/fuzz/$1.log"; fi
}
export -f one try
{ ls src/*/*.c | grep -vE "_(test|bench)\.c|miniaudio_impl" | sed "s/$/ '-fsanitize-coverage=trace-pc'/"; echo "tests/support/fuzz_gcc.c ''"; echo "$DEPS/lua/onelua.c '-DMAKE_LIB -include src/script/lua_config.h -fsanitize-coverage=trace-pc'" | sed 's/^\(.*onelua.c\)/"\1"/'; } \
  | xargs -P $(nproc) -d '\n' -I{} bash -c "one {}"
(cd "$OUT" && ar rcs engine.a $(ls | grep -vE "_fuzz\.c\.o|tests_support_fuzz_gcc"))
for f in src/*/*_fuzz.c; do m=$(basename "$(dirname "$f")"); echo "${m}_$(basename "$f" .c) $(echo "$f" | tr / _)"; done | xargs -P $(nproc) -L1 bash -c 'try $0 $1'
echo looked at everything
"""


def in_linux(name, text, **variables):
    """Runs a bash script in this folder, on Windows through WSL, and returns what it printed."""
    def seen(path):   # as WSL sees it
        path = path.as_posix()
        return f"/mnt/{path[0].lower()}{path[2:]}" if WINDOWS else path

    if WINDOWS and not shutil.which("wsl"):
        raise Fail("this needs WSL with gcc")
    BUILD.mkdir(exist_ok=True)
    script = BUILD / name   # a file, because WSL changes $ and quotes on a command line
    given = "".join(f'export {key}="{value}"\n' for key, value in dict(variables, DEPS=seen(DEPS)).items())
    script.write_text(f'cd "{seen(ROOT)}"\n{given}{text}', encoding="utf-8", newline="\n")
    found = subprocess.run([*(["wsl", "--"] if WINDOWS else []), "bash", seen(script)], capture_output=True, text=True, errors="replace", timeout=TEST_TIMEOUT_S).stdout
    if "looked at everything" not in found:
        raise Fail("gcc did not run")
    return found


SIZES = {"_Bool": 1, "char": 1, "signed char": 1, "unsigned char": 1, "int8_t": 1, "uint8_t": 1, "short": 2, "unsigned short": 2, "int16_t": 2, "uint16_t": 2, "int": 4, "unsigned int": 4,
         "int32_t": 4, "uint32_t": 4, "float": 4, "double": 8, "int64_t": 8, "uint64_t": 8, "size_t": 8, "long long": 8, "unsigned long long": 8}


def layouts(entry):
    """What clang says about every struct that one file knows, with the names from its typedefs."""
    command = re.sub(r" -o \S+", " ", entry["command"]) + " -fsyntax-only -Wno-error -Xclang -fdump-record-layouts-complete"
    return subprocess.run(command if os.name == "nt" else shlex.split(command), cwd=BUILD, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
                          errors="replace", timeout=TEST_TIMEOUT_S).stdout


def structs_with_gaps(said):
    """From what layouts() returned: the structs with bytes that belong to no member, their own ones or those of a struct inside. -Wpadded does not do:
    on Windows it is silent about a gap at the end, and nowhere does it speak of the structs inside."""
    names = {}

    def name_of(at):                                       # typedef struct { ... } Name;
        if at[0] not in names:
            lines = Path(at[1]).read_text(encoding="utf-8", errors="replace").split("\n")
            text, depth = "\n".join([lines[int(at[2]) - 1][int(at[3]) - 1:]] + lines[int(at[2]):]), 0
            for i, c in enumerate(text):
                depth += (c == "{") - (c == "}")
                if c == "}" and depth == 0:
                    break
            after = re.match(r"\}\s*(\w+)", text[i:])
            typedef = lines[int(at[2]) - 1][:int(at[3]) - 1].endswith("typedef ")
            names[at[0]] = (after[1] if after else "unnamed") + ("" if typedef else f"_of_line_{at[2]}")      # not a type's name, and many share it
        return names[at[0]]

    said = re.sub(r"\(unnamed (?:struct |union )?at (.+?):(\d+):(\d+)\)", name_of, said)
    size, members = {}, {}
    for block in said.split("*** Dumping AST Record Layout")[1:]:
        lines = re.findall(r"^ *(\d+) \| ( *)(.*)$", block, re.M)
        total = re.search(r"\[sizeof=(\d+)", block)
        if not lines or not total or lines[0][2].startswith("union "):
            continue
        name = lines[0][2].removeprefix("struct ").strip()
        size[name] = int(total[1])
        members[name] = [(int(at), what.removeprefix("struct ").removeprefix("union ")) for at, deep, what in lines[1:] if len(deep) == 2]

    def held(what):                                        # "Touch[64] touches" -> Touch, 64
        kind = what.rsplit(" ", 1)[0]
        count = 1
        for n in re.findall(r"\[(\d+)\]", kind):
            count *= int(n)
        return re.sub(r"\[\d+\]", "", kind).strip(), count

    gap = {}                                               # name -> where
    for name, all_of in members.items():
        for (at, what), after in zip(all_of, [at for at, _ in all_of[1:]] + [size[name]]):
            kind, count = held(what)
            bytes_ = 8 if "*" in kind else SIZES.get(kind, size.get(kind))
            if bytes_ and at + bytes_ * count < after:
                gap.setdefault(name, f"{after - at - bytes_ * count} bytes behind '{what}'")
    while more := {name: f"{held(what)[0]} inside of it: {gap[held(what)[0]]}" for name, all_of in members.items() if name not in gap for _, what in all_of if held(what)[0] in gap}:
        gap |= more
    return gap, size


def gaps():
    """No struct that is compared byte by byte may have a gap between its members: what lies there is up to the compiler, and differs."""
    tidy = shutil.which("clang-tidy")
    if not tidy:
        print("  clang-tidy not found: nobody looks for gaps in structs that are compared")
        return
    build(BUILD, need(CLANG_NAMES, 18))
    known = {Path(entry["file"]): entry for entry in json.loads((BUILD / "compile_commands.json").read_text(encoding="utf-8"))}
    files = [path for path in sorted((ROOT / "src").glob("*/*.c")) + sorted((ROOT / "tests").glob("*.c")) if path in known and "memcmp(" in path.read_text(encoding="utf-8")]

    def compared(path):
        return subprocess.run([tidy, "-p", BUILD, "--quiet", "--checks=-*,bugprone-suspicious-memory-comparison", "--extra-arg=-Wno-error", "--header-filter=.*", path],
                              stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors="replace", timeout=TEST_TIMEOUT_S).stdout

    with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        said = "\n".join(pool.map(compared, files))
        gap, size = structs_with_gaps("\n".join(pool.map(layouts, [known[path] for path in files])))
    if "object representation" not in said or "World" not in size or not gap:
        raise Fail("clang says nothing, not even about structs that are known to it")
    wrong = sorted({f"{line}, {gap[kind]}" for line, kind in re.findall(r"^(.*comparing object representation of type '(?:struct )?(\w+)')", said, re.M) if kind in gap})
    if wrong:
        print("\n".join("  " + line for line in wrong))
        raise Fail("a struct with gaps is compared byte by byte: compare its members, or give the gap a name such as pad[3], also in the structs inside of it")
    print(f"  no struct with a gap is compared byte by byte, in {len(files)} files")


def gcc():
    """Compiles every C file with gcc, without linking. On Windows through WSL: what Linux refuses is known before GitHub says it."""
    gaps()
    errors = [line for line in in_linux("gcc.sh", GCC_SCRIPT).splitlines() if "error" in line]
    if errors:
        print("\n".join("  " + line[:240] for line in errors[:20]))
        raise Fail(f"gcc refuses {len(errors)} lines")
    print("  gcc accepts every file")


def gcc_fuzz():
    """Fuzzes every parser with gcc's sanitizers: they know what glibc forbids, such as memcmp(NULL, x, 0), and clang on Windows does not."""
    lines = in_linux("fuzz.sh", GCC_FUZZ_SCRIPT, SECONDS_EACH=FUZZ_S // 2).splitlines()[:-1]
    print("\n".join("  " + line[:240] for line in lines))
    parsers = len(list((ROOT / "src").glob("*/*_fuzz.c")))
    if len(lines) != parsers or not all(" clean: " in line for line in lines):
        raise Fail("a parser found a bad input, or did not build")


def ready():
    """Everything that has to be true before a push, with one answer. On Linux that is `full`. On Windows: every check that works here."""
    if not WINDOWS:
        return full()
    logs = BUILD / "ready"
    logs.mkdir(parents=True, exist_ok=True)

    def one(name):
        start = time.monotonic()
        with open(logs / f"{name}.log", "w", encoding="utf-8") as log:
            code = subprocess.run([sys.executable, ROOT / "tools/check.py", name], cwd=ROOT, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT).returncode
        print(f"  {name.strip('_'):<11}{'ok' if code == 0 else 'FAILED, see build/ready/' + name + '.log':<8}{time.monotonic() - start:5.0f} s")
        return [name] if code else []

    failed = one("fast")                                 # alone: it builds what the others use, and its time is measured
    if not failed:
        # Side by side; within a row they share files or the processor. What GitHub runs and this leaves out can only be tried there: the other compilers.
        rows = (("_sanitizers", "_fuzz"), ("rules", "agent", "slice", "export"), ("_gcc", "cook_twice", "text"), ("_images", "cook"))
        with ThreadPoolExecutor(len(rows)) as pool:
            failed = [name for row in pool.map(lambda row: [name for step in row for name in one(step)], rows) for name in row]
        failed += one("script")                          # alone: it measures how soon a saved file is in the game
        failed += one("portable")                        # alone: it deletes the program that the others use, and makes it again
    if failed:
        raise Fail(", ".join(failed) + ": do not push")


def baku():
    """Fetches Baku if it is not there, and has `qge blender` make models with it."""
    folder = baku_folder()
    print(f"  baku {BAKU} in {folder}")
    build(BUILD, need(CLANG_NAMES, 18))
    with tempfile.TemporaryDirectory(prefix="qge-baku-", ignore_cleanup_errors=True) as made:
        try:
            agent_gate.baku(PROGRAM, Path(made).resolve(), BAKU)
        except agent_gate.Wrong as wrong:
            raise Fail(wrong)


COMMANDS = {
    "setup": setup, "fast": fast, "full": full, "selftest": selftest, "rules": rules, "script": script, "text": text,
    "cook": cook, "cook_twice": cook_twice, "portable": portable, "bless": bless, "bench": bench, "slice": slice,
    "agent": agent, "export": export, "baku": baku, "ready": ready,
}
STEPS = {"_gcc": gcc, "_sanitizers": sanitizers, "_images": lambda: (build(BUILD, need(CLANG_NAMES, 18)), image_tests()), "_fuzz": gcc_fuzz if WINDOWS else lambda: (sanitizers(), fuzz_parsers())}  # single steps


def main():
    name = sys.argv[1] if len(sys.argv) == 2 else ""
    command = COMMANDS.get(name) or STEPS.get(name)
    if not command:
        print("usage: ./check " + " | ".join(COMMANDS))
        return 2
    if WINDOWS:  # a crashing test must exit, not wait behind an error window
        import ctypes
        ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002)
        add_windows_tools_to_path()
    sys.stdout.reconfigure(line_buffering=True, errors="replace")
    temporary = BUILD / "tmp"  # large copies do not belong on the system's disk
    temporary.mkdir(parents=True, exist_ok=True)
    tempfile.tempdir = os.environ["TMPDIR"] = os.environ["TEMP"] = os.environ["TMP"] = str(temporary)
    start = time.monotonic()
    try:
        command()
    except Fail as failure:
        print(f"check {name}: FAIL: {failure}")
        return 1
    print(f"check {name}: PASS in {time.monotonic() - start:.1f} s")
    return 0


if __name__ == "__main__":
    sys.exit(main())
