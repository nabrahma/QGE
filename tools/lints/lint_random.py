"""Fails where one expression draws two random numbers.

C leaves open in which order the arguments of a call, the values of an initializer or the two sides of an
operator are worked out. clang goes from right to left on Windows and from left to right on Linux, so
at(between(&r, 0, 1), between(&r, 0, 1)) makes another room on each. Give every draw a line of its own:

    const float x = between(&r, 0, 1), z = between(&r, 0, 1);

Declarators, `;`, `&&`, `||`, `?` and the comma operator have an order, so they are fine.

usage: python tools/lints/lint_random.py [folder]...
"""
import re
import sys
from pathlib import Path

from lint_includes import without_comments

TOKEN = re.compile(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[A-Za-z_]\w*|\d[\w.]*|&&|\|\||->|<<=|>>=|[-+*/%&|^=!<>]=|[^\s\w]|\n')
NAME = re.compile(r"[A-Za-z_]\w*")
DRAWS = re.compile(r"pcg32_(?!seed)\w+|\w*random\w*")            # a call draws because of its name, or because it is given a generator
GENERATOR = re.compile(r"&?(\w+(->|\.))*(r|random)")
BEFORE_A_STATEMENT = {"if", "for", "while", "switch"}          # what their brackets hold is done before what follows
ASSIGN = {"=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>="}
CLOSE = {"(": ")", "[": "]", "{": "}"}


class Group:
    def __init__(self, kind, line):
        self.kind, self.line, self.parts = kind, line, []


def tree(text):
    """The tokens of a file, those between brackets in a Group of their own."""
    whole = Group("", 1)
    open_groups, line = [whole], 1
    for match in TOKEN.finditer(re.sub(r"^[ \t]*#(?:.*\\\n)*.*$", lambda m: "\n" * m.group().count("\n"), without_comments(text), flags=re.M)):
        token = match.group()
        if token == "\n":
            line += 1
        elif token in CLOSE:
            open_groups.append(Group(token, line))
            open_groups[-2].parts.append(open_groups[-1])
        elif token in CLOSE.values():
            if len(open_groups) > 1:
                open_groups.pop()
        else:
            open_groups[-1].parts.append(token)
    return whole


def split(parts, at):
    pieces = [[]]
    for part in parts:
        if isinstance(part, str) and part in at:
            pieces.append([])
        else:
            pieces[-1].append(part)
    return pieces


def spelled(parts):
    return "".join(part if isinstance(part, str) else part.kind + spelled(part.parts) + CLOSE[part.kind] for part in parts)


class Finder:
    def __init__(self):
        self.lines = set()

    def together(self, found, line):
        """Parts without an order between them: at most one may draw."""
        if sum(found) > 1:
            self.lines.add(line)
        return any(found)

    def block(self, parts, line):
        """Statements. A block, a condition and a statement end what was before them."""
        statement = []
        for i, part in enumerate(parts):
            ends = isinstance(part, str) and part in (";", ",", ":")
            if not ends:
                statement.append(part)
            if isinstance(part, Group):
                line = part.line
                before = parts[i - 1] if i else ""
                if part.kind == "{" and not self.is_value(parts, i):
                    self.block(part.parts, part.line)
                    statement.pop()
                    ends = True
                elif part.kind == "(" and isinstance(before, str) and before in BEFORE_A_STATEMENT:
                    self.block(part.parts, part.line)
                    statement.pop()
                    ends = True
            if ends:
                self.expression(statement, line)
                statement = []
        self.expression(statement, line)

    @staticmethod
    def is_value(parts, i):
        """`= {`, `(Type){` and `return {` hold values, every other brace holds statements."""
        before = parts[i - 1] if i else ""
        if isinstance(before, str):
            return before in ASSIGN
        name = parts[i - 2] if i > 1 else ""
        return before.kind == "(" and not (isinstance(name, str) and NAME.fullmatch(name) and name != "return")

    def expression(self, parts, line):
        """True if it draws."""
        sides = split(parts, ASSIGN)
        return self.together([any([self.operands(piece, line) for piece in split(side, {"&&", "||", "?", ":"})]) for side in sides], line)

    def operands(self, parts, line):
        found = []
        for i, part in enumerate(parts):
            if isinstance(part, str):
                continue
            name = parts[i - 1] if i and isinstance(parts[i - 1], str) and NAME.fullmatch(parts[i - 1]) else ""
            pieces = [self.expression(piece, part.line) for piece in split(part.parts, {","})]
            if part.kind == "{" or name:                       # an initializer or a call: its commas have no order
                inside = self.together(pieces, part.line)
            else:
                inside = any(pieces)
            by_itself = part.kind == "(" and name and (DRAWS.fullmatch(name) or any(GENERATOR.fullmatch(spelled(given)) for given in split(part.parts, {","})))
            found.append(inside or bool(by_itself))
        return self.together(found, line)


def lint(folder):
    """Returns a list of "file:line: message"."""
    errors = []
    for path in sorted(p for p in Path(folder).rglob("*") if p.suffix in (".c", ".h")):
        text = path.read_text(encoding="utf-8")
        if "pcg32" not in text and "random" not in text:
            continue
        finder = Finder()
        finder.block(tree(text).parts, 1)
        errors += [f"{Path(folder).name}/{path.relative_to(folder).as_posix()}:{line}: two random numbers in one expression, their order is open in C. Give each a variable" for line in sorted(finder.lines)]
    return errors


if __name__ == "__main__":
    root = Path(__file__).resolve().parents[2]
    found = [error for folder in (sys.argv[1:] or [root / "src", root / "tests"]) for error in lint(folder)]
    print("\n".join(found) if found else "random numbers ok")
    sys.exit(1 if found else 0)
