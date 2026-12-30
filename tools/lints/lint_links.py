"""Fails on a link in a .md file that leads to no file. Files get moved, and a page that sends its reader nowhere is worse than none.

Only links are read, `[text](path)`: a path in the text of an old order says where a file was then, see docs/structure.md.

usage: python tools/lints/lint_links.py [folder]
"""
import re
import sys
from pathlib import Path

LINK = re.compile(r"\]\(([^)\s#]+)(?:#[^)\s]*)?\)")
ELSEWHERE = re.compile(r"[a-z]+:")                         # https://, mailto:
PLACES = ("*.md", "docs/*.md", "docs/modules/*.md", "docs/research/*.md", "docs/work/*.md", ".claude/**/*.md", "kit/**/*.md", "tests/**/*.md", "third_party/*.md", "tools/**/*.md", "assets/**/*.md")


def lint(root):
    errors = []
    for path in sorted({path for place in PLACES for path in root.glob(place) if "worktrees" not in path.relative_to(root).parts}):      # root may be such a copy itself
        for number, line in enumerate(path.read_text(encoding="utf-8").split("\n"), 1):
            errors += [f"{path.relative_to(root).as_posix()}:{number}: there is no {link}" for link in LINK.findall(line)
                       if not ELSEWHERE.match(link) and not (path.parent / link).exists()]
    return errors


if __name__ == "__main__":
    found = lint(Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2])
    print("\n".join(found) or "links ok")
    sys.exit(bool(found))
