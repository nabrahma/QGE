"""Writes assets/licences.txt: the notices that have to come with QGE and with every game made with it.

The program carries the file, `qge help licences` prints it, and a finished game shows it on its pause screen. third_party/README.md is the
table for us; this is the text for everybody else. Needs what `./check setup` fetched.

usage: python tools/make/licences.py [--check]
"""
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEPS = Path(os.environ.get("QGE_DEPS") or ROOT / ".deps")
TARGET = ROOT / "assets/licences.txt"
WIDTH = 72                                                 # letters in a line, for the pause screen


def whole(path):
    return (ROOT / path).read_text(encoding="utf-8")


def from_lua(path):                                        # the last comment of the header
    return "\n".join(line.lstrip("*").removeprefix(" ") for line in re.findall(r"/\*{70,}\n(.*?)\n\*{70,}/", whole(path), re.S)[-1].split("\n"))


def from_shader(path):                                     # from the copyright line to the end of that comment
    text = whole(path)
    lines = text[text.index("// Copyright"):].split("\n")
    end = next(i for i, line in enumerate(lines) if not line.startswith("//"))
    return "\n".join(line[3:] for line in lines[:end])


PARTS = [
    ("Lua", "the language of the game", lambda: from_lua(DEPS / "lua/lua.h")),
    ("SDL", "window, keys, gamepads and graphics", lambda: whole(DEPS / "SDL/LICENSE.txt")),
    ("Noto Sans", "font", lambda: whole("assets/fonts/OFL.txt")),
    ("JetBrains Mono", "font", lambda: whole("assets/fonts/OFL-jetbrains-mono.txt")),
    ("Noto Sans CJK", "font for Chinese and Japanese, changed", lambda: whole("assets/letters/OFL.txt")),
    ("Slug", "how letters are drawn", lambda: from_shader("shaders/slug.hlsli")),
    ("kb_text_shape", "how letters are set", lambda: whole("third_party/kb/LICENSE")),
    ("miniaudio", "sound", lambda: whole("third_party/miniaudio/LICENSE")),
    ("stb", "pictures, fonts and sounds", lambda: whole("third_party/stb/LICENSE")),
    ("msdfgen", "fonts", lambda: whole(DEPS / "msdfgen/LICENSE.txt")),
    ("cgltf", "models", lambda: whole("third_party/cgltf/LICENSE")),
    ("Lucide", "icons of the QGE editor", lambda: whole("assets/fonts/LICENSE-lucide.txt")),
]


def broken(line):                                          # at a space, where it is longer than a line may be
    while len(line) > WIDTH:
        at = line.rfind(" ", 0, WIDTH + 1)
        if at <= 0:
            break
        yield line[:at].rstrip()
        line = line[at + 1:]
    yield line


def text():
    out = ["Made with QGE, Quietide Games Engine. The work of these people is in it:", ""]
    out += [f"{name}: {what}" for name, what, _ in PARTS]
    for name, _, read in PARTS:
        out += ["", "", f"== {name} ==", ""]
        for line in read().replace("\r", "").strip("\n").split("\n"):
            out += broken(line.expandtabs(4).rstrip())
    return "\n".join(out) + "\n"


def main():
    wanted = text()
    if any(ord(c) > 126 for c in wanted):
        print("licences: a letter that is not ASCII, and the pause screen may not have it")
        return 1
    if "--check" in sys.argv:
        if TARGET.exists() and TARGET.read_text(encoding="utf-8") == wanted:
            return 0
        print("licences.txt is not what the licences say: python tools/make/licences.py")
        return 1
    TARGET.write_text(wanted, encoding="utf-8", newline="\n")
    print(f"licences.txt: {len(wanted)} letters, {wanted.count(chr(10))} lines")
    return 0


if __name__ == "__main__":
    sys.exit(main())
