"""Fails on any #include that the module table does not allow.

The table is PRD sections 8 and 16, "Depends on". A module may include its own files, the public
header of base, and the public headers of the modules in its row. The row is not transitive:
draw2d depends on gpu and gpu depends on platform, but draw2d may not include platform.h.
Outside headers are a list too: the C standard library everywhere, each third-party library
only in the modules PRD section 4 gives it to, and system headers only in base and platform.

usage: python tools/lints/lint_includes.py [src folder]
"""
import os
import re
import sys
from pathlib import Path

DEPENDS = {
    "base": [],
    "sim": ["base"],
    "platform": ["base", "sim"],
    "world": ["base", "sim"],
    "script": ["base", "sim", "platform", "world"],
    "gpu": ["base", "platform"],
    "draw2d": ["base", "gpu"],
    "text": ["base", "draw2d"],
    "draw3d": ["base", "gpu"],
    "ui": ["base", "draw2d", "text"],
    "assets": ["base", "sim", "platform", "gpu", "text"],  # platform: the watcher and the loader read files
    "desk": ["base", "sim", "platform", "script"],
    "session": ["base", "sim", "platform", "script", "gpu", "draw2d", "text", "assets", "world", "draw3d", "desk"],
    "editor": ["base", "sim", "platform", "script", "gpu", "draw2d", "text", "assets", "world", "draw3d", "desk", "session", "ui", "agent"],
    "ship": ["base", "sim", "platform", "gpu", "draw2d", "text", "assets", "session", "ui"],
    "art": ["base"],
    "agent": ["base", "sim", "platform", "script", "gpu", "draw2d", "text", "assets", "world", "draw3d", "desk", "session", "art"],
}
PUBLIC_HEADER = {"script": "qge_script.h"}  # every other module: <name>.h
ALSO_PUBLIC = {"session/app.h", "ui/icons.h"}  # the editor and the commands run the same program parts as `qge run`
FORMATS = {"assets/model_blob.h": {"draw3d", "art", "agent"}}  # layouts of files, no code: whoever reads such a file may include them

C_HEADERS = {
    "assert.h", "errno.h", "float.h", "inttypes.h", "limits.h", "math.h", "stdalign.h", "stdarg.h",
    "stdatomic.h", "stdbool.h", "stddef.h", "stdint.h", "stdio.h", "stdlib.h", "stdnoreturn.h",
    "string.h", "threads.h", "time.h",
}
# PRD R1: these modules may not reach a clock, a file, a thread or global random state.
DETERMINISTIC = {"sim", "desk", "session", "world"}
NOT_DETERMINISTIC = {"stdio.h", "stdlib.h", "threads.h", "time.h"}

LIBRARIES = [
    (re.compile(r"SDL3/"), {"platform", "gpu"}),
    (re.compile(r"miniaudio\.h$"), {"platform"}),
    (re.compile(r"(lua|lauxlib|lualib)\.h$"), {"script", "art"}),
    (re.compile(r"(stb_truetype|stb_rect_pack|kb_text_shape)\.h$"), {"text"}),
    (re.compile(r"(windows|shellapi|unistd|fcntl|pthread|signal|dlfcn|execinfo|link|sys/\w+)\.h$", re.I), {"base", "platform"}),
]

COMMENT_OR_STRING = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"', re.S)
INCLUDE = re.compile(r"^[ \t]*(?:#|%:)[ \t]*include(?:_next)?\b[ \t]*(.*?)[ \t]*$", re.M)


def without_comments(text):
    def blank(match):
        found = match.group()
        return found if found.startswith('"') else "\n" * found.count("\n") or " "
    return COMMENT_OR_STRING.sub(blank, text)


def includes(text):
    """Yields (line number, header name or None, written in quotes)."""
    text = without_comments(text)
    for match in INCLUDE.finditer(text):
        line = text.count("\n", 0, match.start()) + 1
        name = re.fullmatch(r'"([^"]+)"|<([^>]+)>', match.group(1))
        yield line, name and (name.group(1) or name.group(2)), bool(name and name.group(1))


def problem(src, path, header, quoted):
    """Says what is wrong with one include, or returns None."""
    module = path.parent.name if path.parent != src else None  # None is src/main.c
    is_test = path.name.endswith(("_test.c", "_bench.c"))
    who = module or path.name

    if header in C_HEADERS:
        if module in DETERMINISTIC and header in NOT_DETERMINISTIC and not is_test:
            return f"{who} must stay deterministic and may not include <{header}> (PRD R1)"
        return None
    for pattern, users in LIBRARIES:
        if pattern.match(header):
            return None if module in users else f"{who} may not include {header}, only {' and '.join(sorted(users))} may"

    # A header of ours: next to the including file, or written from src/ as "gpu/gpu.h".
    beside = Path(os.path.normpath(path.parent / header))
    target = beside if quoted and beside.is_file() else Path(os.path.normpath(src / header))
    try:
        parts = target.relative_to(src).parts
    except ValueError:
        return f"{header} is outside src/"
    if len(parts) != 2 or parts[0] not in DEPENDS:
        return f"{header} is not on the list of allowed headers"
    owner, name = parts
    if owner == module:
        return None
    if (owner, name) == ("base", "test.h"):
        return None if is_test else "only _test.c and _bench.c files may include base/test.h"
    if module in FORMATS.get(f"{owner}/{name}", ()):
        return None
    if module and owner not in DEPENDS[module]:
        return f"{module} may not include {owner}. Allowed: {', '.join(DEPENDS[module]) or 'nothing'} (PRD section 8)"
    public = PUBLIC_HEADER.get(owner, owner + ".h")
    if name != public and f"{owner}/{name}" not in ALSO_PUBLIC:
        return f"{owner}/{name} is private to {owner}. Include {owner}/{public}"
    return None


def lint(src):
    """Returns a list of "src/file:line: message"."""
    src = Path(os.path.abspath(src))
    errors = []
    for path in sorted(p for p in src.rglob("*") if p.is_file()):
        rel = path.relative_to(src)
        shown = "src/" + rel.as_posix()
        if path.suffix not in (".c", ".h"):
            errors.append(f"{shown}:1: src/ holds only .c and .h files")
        elif len(rel.parts) == 1 and rel.name != "main.c":
            errors.append(f"{shown}:1: files belong in src/<module>/")
        elif len(rel.parts) > 2:
            errors.append(f"{shown}:1: files must sit directly in src/<module>/, or they are never built")
        elif len(rel.parts) == 2 and rel.parts[0] not in DEPENDS:
            errors.append(f"{shown}:1: {rel.parts[0]} is not a module (PRD sections 8 and 16)")
        else:
            for line, header, quoted in includes(path.read_text(encoding="utf-8")):
                message = problem(src, path, header, quoted) if header else "write the header's name in the #include itself"
                if message:
                    errors.append(f"{shown}:{line}: {message}")
    return errors


if __name__ == "__main__":
    folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2] / "src"
    if not folder.is_dir():
        sys.exit(f"there is no {folder}")
    found = lint(folder)
    print("\n".join(found) if found else "includes ok")
    sys.exit(1 if found else 0)
