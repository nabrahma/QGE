"""Paints flat shapes with smooth edges, as cut from paper: closed curves, strokes that get thinner, soft light. Python's own library is
enough, and only + - * / and the square root are used, so a picture is the same on every computer."""
import struct
import zlib
from math import sqrt

PARTS = 4                                                  # lines in each row of pixels, for smooth edges


def rgb(text):
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4))


def mix(a, b, part):
    return tuple(int(x + (y - x) * part + 0.5) for x, y in zip(a, b))


def clamp(v, low=0.0, high=1.0):
    return low if v < low else high if v > high else v


class Chance:
    """The same numbers for the same seed, everywhere."""
    def __init__(self, seed):
        self.state = seed * 2654435761 + 12345

    def __call__(self, low=0.0, high=1.0):
        self.state = (self.state * 6364136223846793005 + 1442695040888963407) & 0xFFFFFFFFFFFFFFFF
        return low + (high - low) * ((self.state >> 33) / 2147483648)


# ---- lines ----
def smooth(points, closed=True, steps=8):
    """A curve through all points (Catmull and Rom). A point with a third number that is not 0 is a corner."""
    n, out = len(points), []
    for i in range(n if closed else n - 1):
        p0, p1, p2, p3 = (points[(i + k) % n] if closed else points[min(max(i + k, 0), n - 1)] for k in (-1, 0, 1, 2))
        if len(p1) > 2 and p1[2]:
            p0 = p1
        if len(p2) > 2 and p2[2]:
            p3 = p2
        for s in range(steps):
            t = s / steps
            a, b, c, d = -t * (1 - t) * (1 - t) / 2, (2 - 5 * t * t + 3 * t * t * t) / 2, t * (1 + 4 * t - 3 * t * t) / 2, -t * t * (1 - t) / 2
            out.append((p0[0] * a + p1[0] * b + p2[0] * c + p3[0] * d, p0[1] * a + p1[1] * b + p2[1] * c + p3[1] * d))
    if not closed:
        out.append(tuple(points[-1][:2]))
    return out


CIRCLE = [(1.0, 0.0), (0.924, 0.383), (0.707, 0.707), (0.383, 0.924), (0.0, 1.0), (-0.383, 0.924), (-0.707, 0.707), (-0.924, 0.383),
          (-1.0, 0.0), (-0.924, -0.383), (-0.707, -0.707), (-0.383, -0.924), (0.0, -1.0), (0.383, -0.924), (0.707, -0.707), (0.924, -0.383)]


def oval(x, y, rx, ry=None):
    return smooth([(x + c * rx, y + s * (ry or rx)) for c, s in CIRCLE], steps=3)


def turn(points, x, y, sine, cosine):
    return [(x + (px - x) * cosine - (py - y) * sine, y + (px - x) * sine + (py - y) * cosine) for px, py in points]


class Canvas:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.rows = [bytearray(w * 4) for _ in range(h)]   # red, green, blue, how solid. Not multiplied

    def _blend(self, row, x, color, part):
        at = x * 4
        old = row[at + 3]
        new = part * 255 + old * (1 - part)
        if new <= 0:
            return
        share = part * 255 / new
        for k in range(3):
            row[at + k] = int(row[at + k] + (color[k] - row[at + k]) * share + 0.5)
        row[at + 3] = int(new + 0.5)

    def fill(self, outlines, color, solid=1.0, inside=None):
        """outlines: one closed line or a list of them; what more of them cover to the same side stays covered. color: (r, g, b), or a function of
        the row that gives one, and `solid` may be one, too. inside: another canvas, and only where something is on that one is painted."""
        if outlines and not isinstance(outlines[0], list):
            outlines = [outlines]
        edges = []
        for line in outlines:
            for (ax, ay), (bx, by) in zip(line, line[1:] + line[:1]):
                if ay != by:
                    edges.append((ay, by, ax, (bx - ax) / (by - ay), 1) if ay < by else (by, ay, bx, (ax - bx) / (ay - by), -1))
        if not edges:
            return
        edges.sort()
        top, bottom = max(0, int(edges[0][0])), min(self.h - 1, int(max(e[1] for e in edges)))
        live, at = [], 0
        for y in range(top, bottom + 1):
            while at < len(edges) and edges[at][0] < y + 1:
                live.append(edges[at])
                at += 1
            live = [e for e in live if e[1] > y]
            if not live:
                continue
            cover, runs = {}, {}                           # pixels at a border, and whole stretches: x -> how many lines begin or end there
            for part in range(PARTS):
                line = y + (part + 0.5) / PARTS
                hits = sorted((e[2] + (line - e[0]) * e[3], e[4]) for e in live if e[0] <= line < e[1])
                around, start = 0, 0.0
                for x, way in hits:
                    if around == 0:
                        start = x
                    around += way
                    if around == 0:
                        a, b = max(0.0, start), min(float(self.w), x)
                        if b <= a:
                            continue
                        ia, ib = int(a), int(b)
                        if ia == ib:
                            cover[ia] = cover.get(ia, 0) + b - a
                            continue
                        cover[ia] = cover.get(ia, 0) + ia + 1 - a
                        if b > ib:
                            cover[ib] = cover.get(ib, 0) + b - ib
                        if ib > ia + 1:
                            runs[ia + 1] = runs.get(ia + 1, 0) + 1
                            runs[ib] = runs.get(ib, 0) - 1
            row, tone, mask = self.rows[y], color(y) if callable(color) else color, inside.rows[y] if inside else None
            full, firm = 0, solid(y) if callable(solid) else solid
            whole = bytes((*tone, 255))
            marks = sorted(set(runs) | set(cover) | {x + 1 for x in cover})
            for i, x in enumerate(marks):
                full += runs.get(x, 0)
                end = marks[i + 1] if i + 1 < len(marks) else x
                if x in cover:
                    end = x + 1
                    amount = (full + cover[x]) / PARTS
                else:
                    amount = full / PARTS
                if amount <= 0 or x >= self.w:
                    continue
                end = min(end, self.w)
                if amount > 0.999 and firm >= 1 and not mask:
                    row[x * 4:end * 4] = whole * (end - x)
                    continue
                for px in range(x, end):
                    part = min(amount, 1.0) * firm * (mask[px * 4 + 3] / 255 if mask else 1)
                    if part > 0:
                        self._blend(row, px, tone, part)

    def stroke(self, points, wide, color, solid=1.0, inside=None):
        """wide: at both ends, or at as many places as there are points."""
        n = len(points)
        widths = [w / 2 for w in wide] if len(wide) == n else [(wide[0] + (wide[-1] - wide[0]) * i / max(n - 1, 1)) / 2 for i in range(n)]
        left, right = [], []
        for i, (x, y) in enumerate(points):
            (ax, ay), (bx, by) = points[max(i - 1, 0)], points[min(i + 1, n - 1)]
            dx, dy = bx - ax, by - ay
            far = sqrt(dx * dx + dy * dy) or 1.0
            left.append((x - dy / far * widths[i], y + dx / far * widths[i]))
            right.append((x + dy / far * widths[i], y - dx / far * widths[i]))
        body = left + right[::-1]
        area = sum(ax * by - bx * ay for (ax, ay), (bx, by) in zip(body, body[1:] + body[:1]))
        shapes = [body if area >= 0 else body[::-1]]
        for i in (0, n - 1):
            if widths[i] > 0.4:
                shapes.append(oval(*points[i], widths[i]))
        self.fill(shapes, color, solid, inside)

    def glow(self, x, y, radius, color, solid=1.0, ry=None):
        """Soft light, strongest in the middle."""
        ry = ry or radius
        for py in range(max(0, int(y - ry)), min(self.h, int(y + ry) + 1)):
            dy = (py + 0.5 - y) / ry
            row = self.rows[py]
            for px in range(max(0, int(x - radius)), min(self.w, int(x + radius) + 1)):
                dx = (px + 0.5 - x) / radius
                left = 1 - dx * dx - dy * dy
                if left > 0:
                    self._blend(row, px, color, left * left * solid)

    def put(self, other, x, y, flip=False):
        for i, row in enumerate(other.rows):
            if not 0 <= y + i < self.h:
                continue
            to = self.rows[y + i]
            for px in range(other.w):
                a = row[px * 4 + 3]
                to_x = x + (other.w - 1 - px if flip else px)
                if a and 0 <= to_x < self.w:
                    self._blend(to, to_x, row[px * 4:px * 4 + 3], a / 255)

    def bleed(self):
        """Pixels that nobody sees get the colour of those beside them, or smooth edges would be dark from afar."""
        for row in self.rows:
            last = None
            for order in (range(0, self.w * 4, 4), range((self.w - 1) * 4, -1, -4)):
                last = None
                for at in order:
                    if row[at + 3]:
                        last = row[at:at + 3]
                    elif last is not None and not (row[at] or row[at + 1] or row[at + 2]):
                        row[at:at + 3] = last
        return self

    def raw(self):
        return b"".join(b"\0" + bytes(row) for row in self.rows)

    def png(self):
        return packed(self.w, self.h, self.raw())


def chunk(name, data):
    return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))


def packed(w, h, raw):
    """The row above is taken off each row, for then most of it is zeros."""
    size, out, before = w * 4 + 1, bytearray(), None
    for y in range(h):
        row = raw[y * size + 1:(y + 1) * size]
        if before is None:
            out += b"\0" + row
        else:
            out += b"\2" + minus(row, before)
        before = row
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(bytes(out), 9)) + chunk(b"IEND", b"")


def minus(a, b):
    """Byte by byte, all of a row at once: the bytes of an even place and of an odd one apart, so that nothing is carried over."""
    n = len(a)
    even = int.from_bytes(b"\xff\0" * (n // 2 + 1), "little") & ((1 << (8 * n)) - 1)
    x, y = int.from_bytes(a, "little"), int.from_bytes(b, "little")
    guard = int.from_bytes(b"\0\1" * (n // 2 + 1), "little")
    low = ((x & even) | guard) - (y & even) & even
    high = ((((x >> 8) & even) | guard) - ((y >> 8) & even) & even) << 8
    return ((low | high) & ((1 << (8 * n)) - 1)).to_bytes(n, "little")


def pixels(png):
    """What an image of `packed` holds: its rows, for a comparison. Each version of zlib packs in its own way, the pixels stay."""
    w, h = struct.unpack(">II", png[16:24])
    data, at = b"", 8
    while at < len(png):
        n = struct.unpack(">I", png[at:at + 4])[0]
        if png[at + 4:at + 8] == b"IDAT":
            data += png[at + 8:at + 8 + n]
        at += n + 12
    rows, size, before, out = zlib.decompress(data), w * 4 + 1, None, []
    for y in range(h):
        row = rows[y * size + 1:(y + 1) * size]
        if rows[y * size] == 2:
            row = bytes(v + u & 255 for v, u in zip(row, before))
        out.append(b"\0" + row)
        before = row
    return b"".join(out)
