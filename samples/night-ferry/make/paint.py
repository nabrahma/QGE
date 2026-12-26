"""The pictures of The Last Ferry: python samples/night-ferry/make/paint.py writes assets/images again, byte for byte; with --check it only compares.
Everything is pixel art, four units of the screen to a pixel. A face is put together from a few parts, so a traveller is one line of PEOPLE
below, and the photo in his papers is the same face, smaller and faded, or somebody else's."""
import struct
import sys
import zlib
from pathlib import Path

IMAGES = Path(__file__).resolve().parent.parent / "assets/images"
BAYER = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)          # which of 4 x 4 pixels turn first, so two colours look like many


def rgb(text):
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4))


class Canvas:
    def __init__(self, w, h, color=None):
        self.w, self.h = w, h
        self.px = [(*rgb(color), 255) if color else (0, 0, 0, 0)] * (w * h)

    def dot(self, x, y, color):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y * self.w + x] = (*rgb(color), 255)

    def fill(self, inside, color, low=(0, 0), high=None):
        """color: a name, or a function of x and y."""
        for y in range(max(0, low[1]), min(self.h, high[1] if high else self.h)):
            for x in range(max(0, low[0]), min(self.w, high[0] if high else self.w)):
                if inside(x, y):
                    self.dot(x, y, color(x, y) if callable(color) else color)

    def box(self, x, y, w, h, color):
        self.fill(lambda px, py: True, color, (x, y), (x + w, y + h))

    def oval(self, cx, cy, rx, ry, color, only=lambda x, y: True):
        self.fill(lambda x, y: ((x + 0.5 - cx) / rx) ** 2 + ((y + 0.5 - cy) / ry) ** 2 <= 1 and only(x, y), color,
                  (int(cx - rx) - 1, int(cy - ry) - 1), (int(cx + rx) + 2, int(cy + ry) + 2))

    def shape(self, points, color):
        def inside(x, y):
            x, y, odd = x + 0.5, y + 0.5, False
            for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
                if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
                    odd = not odd
            return odd
        xs, ys = [p[0] for p in points], [p[1] for p in points]
        self.fill(inside, color, (int(min(xs)), int(min(ys))), (int(max(xs)) + 2, int(max(ys)) + 2))

    def outline(self, color):
        """A dark line around everything that is there."""
        old = self.px[:]
        for y in range(self.h):
            for x in range(self.w):
                if old[y * self.w + x][3] == 0 and any(0 <= x + i < self.w and 0 <= y + j < self.h and old[(y + j) * self.w + x + i][3] for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    self.dot(x, y, color)

    def png(self):
        rows = b"".join(b"\0" + bytes(v for p in self.px[y * self.w:(y + 1) * self.w] for v in p) for y in range(self.h))

        def chunk(name, data):
            return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
        return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", self.w, self.h, 8, 6, 0, 0, 0))
                + chunk(b"IDAT", stored(rows)) + chunk(b"IEND", b""))


def stored(data):
    """Not made smaller, for each version of zlib does that in its own way, and then the files would differ."""
    out = b"\x78\x01"
    for at in range(0, len(data), 65535):
        part = data[at:at + 65535]
        out += struct.pack("<BHH", at + 65535 >= len(data), len(part), len(part) ^ 0xFFFF) + part
    return out + struct.pack(">I", zlib.adler32(data))


def tones(names, amount):
    """amount(x, y) from 0 to 1 picks a colour of the row; between two of them the pixels take turns."""
    def color(x, y):
        v = min(max(amount(x, y), 0.0), 0.9999) * (len(names) - 1)
        return names[int(v) + ((v - int(v)) * 16 > BAYER[y % 4 * 4 + x % 4])]
    return color


def chance(x, y, seed=0):
    h = (x * 374761393 + y * 668265263 + seed * 974634777) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535


# ---- faces ----
SKINS = {"pale": ("4a3040", "8a5a56", "c98f73", "f0c49a"), "brown": ("2c1c2a", "5a3832", "8f5c42", "c08a5c"), "ruddy": ("4a2836", "8c4a46", "cc7c5c", "f2b487")}
HAIRS = {"black": ("12121e", "24263a", "3e4560"), "grey": ("3a3f52", "6f7688", "aab0b8"), "red": ("3c1a22", "7c3224", "c0602c"), "straw": ("5a4230", "a07c42", "e0c070")}
PEOPLE = {
    "sela": dict(skin="brown", hair="black", cut="bun", coat=("1c2438", "34506a", "5c8a94"), scarf=("7c2430", "c44c3c")),
    "odd": dict(skin="ruddy", hair="red", cut="cap", beard=True, coat=("1e2a24", "37503c", "64805a"), hat=("1a1c2c", "343c58", "5a6a8c")),
    "mirre": dict(skin="pale", hair="grey", cut="long", glasses=True, coat=("2a1c34", "553a5c", "86648a"), scarf=("4a4a5c", "8c90a0")),
    "tam": dict(skin="pale", hair="straw", cut="short", coat=("2c2420", "5e4a34", "92764a")),
    "tam_twin": dict(skin="pale", hair="straw", cut="short", scar=True, beard=True, coat=("2c2420", "5e4a34", "92764a")),
    "bram": dict(skin="brown", hair="grey", cut="bald", beard=True, coat=("1c1c28", "3a3c50", "626880"), scarf=("30506a", "6c9cac")),
    "isk": dict(skin="ruddy", hair="black", cut="long", coat=("30201c", "7c4a28", "c08a3c"), scarf=("1e4a44", "3c8a74")),
}


def face(c, who, cx=48, top=14):
    """Lit by the lamp at the upper left."""
    p = PEOPLE[who]
    skin, hair, coat = SKINS[p["skin"]], HAIRS[p["hair"]], p["coat"]
    lit = lambda x0, y0, r: (lambda x, y: 0.95 - ((x - x0) * 0.8 + (y - y0) * 0.45) / r)                             # noqa: E731
    if p["cut"] == "long":
        c.shape([(cx - 23, top + 24), (cx - 27, top + 70), (cx + 27, top + 70), (cx + 23, top + 24)], tones(hair, lit(cx - 25, top + 20, 60)))
    if p["cut"] == "bun":
        c.oval(cx + 6, top - 1, 9, 8, tones(hair, lit(cx - 2, top - 8, 22)))
    c.shape([(cx - 9, top + 48), (cx - 10, top + 72), (cx + 12, top + 72), (cx + 10, top + 46)], tones(skin[:3], lit(cx - 16, top + 48, 30)))
    c.shape([(cx - 11, top + 62), (cx - 40, top + 74), (cx - 46, top + 100), (cx + 46, top + 100), (cx + 41, top + 75), (cx + 13, top + 62), (cx, top + 74)], tones(coat, lit(cx - 44, top + 62, 88)))
    c.shape([(cx - 13, top + 60), (cx - 20, top + 70), (cx - 5, top + 88), (cx, top + 74)], coat[2])
    c.shape([(cx + 14, top + 60), (cx + 21, top + 70), (cx + 6, top + 88), (cx, top + 74)], coat[0])
    c.fill(lambda x, y: x == cx and y > top + 80, coat[0])
    for y in (top + 88, top + 96):
        c.box(cx - 5, y, 2, 2, "d8b868")
    if "scarf" in p:
        a, b = p["scarf"]
        c.shape([(cx - 15, top + 57), (cx - 17, top + 67), (cx - 2, top + 74), (cx + 16, top + 67), (cx + 14, top + 56), (cx, top + 63)], tones((a, b), lit(cx - 18, top + 54, 36)))
        c.shape([(cx + 3, top + 68), (cx + 12, top + 68), (cx + 13, top + 90), (cx + 5, top + 90)], tones((a, b), lit(cx, top + 66, 26)))
    c.oval(cx + 20, top + 32, 4, 7, skin[1])                                                                             # ears
    c.oval(cx - 20, top + 32, 4, 7, skin[2])
    head = lambda x, y: y < top + 36 or abs(x + 0.5 - cx) < 20 - (y - top - 36) * 0.62                                  # noqa: E731
    c.oval(cx, top + 27, 20, 29, tones(skin, lit(cx - 17, top + 8, 46)), head)
    for side in (-1, 1):                                                                                                 # eyes, with their lids and bags
        ex = cx + side * 9
        c.box(ex - 4, top + 25, 8, 2, hair[0])
        c.box(ex - 4 + (side < 0), top + 29, 7, 1, skin[0])
        c.box(ex - 3, top + 30, 6, 3, "e8e4d4")
        c.box(ex - 1, top + 30, 3, 3, "1c2430")
        c.dot(ex - 1, top + 30, "ffffff")
        c.box(ex - 3, top + 34, 6, 1, skin[1])
    c.shape([(cx - 1, top + 28), (cx - 4, top + 40), (cx + 4, top + 41), (cx + 2, top + 28)], tones(skin[1:], lit(cx - 5, top + 30, 16)))
    c.box(cx - 3, top + 41, 7, 1, skin[0])
    c.box(cx - 6, top + 47, 12, 1, skin[0])
    c.box(cx - 4, top + 48, 8, 2, "a8505a" if p["skin"] != "brown" else "8a4048")
    if p.get("beard"):
        chin = lambda x, y: head(x, y) and y > top + 38 and not (abs(x - cx) < 7 and top + 45 < y < top + 50) and not (abs(x - cx) < 13 and y < top + 43)      # noqa: E731
        c.oval(cx, top + 30, 20, 30, tones(hair, lambda x, y: lit(cx - 18, top + 38, 44)(x, y) + (chance(x, y, 3) - 0.5) * 0.5), chin)
    if p.get("scar"):
        for i in range(12):
            c.dot(cx + 7 + i // 3, top + 21 + i * 2, "f4d8c0")
            c.dot(cx + 8 + i // 3, top + 21 + i * 2, "9c4a4c")
    wave = lambda x, y: lit(cx - 18, top - 4, 44)(x, y) + (0.18 if (x * 2 + y) % 7 < 2 else 0)                         # noqa: E731
    if p["cut"] in ("short", "bun", "long"):
        edge = {"short": lambda x: 14 - abs(x - cx + 4) * 0.25, "bun": lambda x: 12 + abs(x - cx) * 0.35, "long": lambda x: 9 + abs(x - cx - 5) * 0.75}[p["cut"]]
        c.oval(cx, top + 22, 22, 25, tones(hair, wave), lambda x, y: y < top + edge(x) or (p["cut"] == "long" and abs(x - cx) > 18 and y < top + 52))
        for side in (-1, 1):
            c.box(cx + side * 20 - (side > 0), top + 14, 2, 14, hair[1 if side < 0 else 0])
    elif p["cut"] == "bald":
        for side in (-1, 1):
            c.oval(cx + side * 19, top + 24, 4, 10, tones(hair, wave))
    if "hat" in p:
        hat = p["hat"]
        c.oval(cx, top + 9, 24, 15, tones(hat, lit(cx - 22, top - 6, 48)), lambda x, y: y < top + 12)
        c.box(cx - 23, top + 9, 46, 4, hat[0])
        c.shape([(cx - 25, top + 13), (cx - 20, top + 18), (cx + 20, top + 18), (cx + 25, top + 13)], tones(hat[:2], lit(cx - 24, top + 12, 40)))
        c.box(cx - 4, top + 4, 8, 6, "c89c48")
        c.box(cx - 2, top + 5, 2, 2, "f8e0a0")
    if p.get("glasses"):
        for side in (-1, 1):
            ring = lambda x, y, ex=cx + side * 9: 36 < (x + 0.5 - ex) ** 2 * 0.8 + (y + 0.5 - top - 31) ** 2 <= 56      # noqa: E731
            c.fill(ring, "d8b868", (cx - 24, top + 20), (cx + 24, top + 42))
        c.box(cx - 2, top + 30, 4, 1, "d8b868")


def portrait(who):
    c = Canvas(96, 112)
    face(c, who)
    c.outline("0c0e18")
    return c


def photo(who):
    """Half as large, in the two or three inks of a cheap camera."""
    big, out = Canvas(96, 112, "b8b098"), Canvas(40, 48)
    face(big, who)
    inks = ("2c2a38", "5a5460", "94887e", "ccc0a4", "ece2c4")
    for y in range(48):
        for x in range(40):
            total = 0.0
            for j in range(2):
                for i in range(2):
                    r, g, b, _ = big.px[(8 + y * 2 + j) * 96 + 8 + x * 2 + i]
                    total += (r * 3 + g * 6 + b) / 2550
            out.dot(x, y, tones(inks, lambda px, py, v=total / 4: v * 1.15)(x, y))
    for x in range(40):
        for y in (0, 47):
            out.dot(x, y, "f4ecd4")
    for y in range(48):
        for x in (0, 39):
            out.dot(x, y, "f4ecd4")
    return out


# ---- the place ----
def quay():
    c = Canvas(480, 134)
    night = ("0a0f1f", "101a30", "182a44", "24405a", "3a5c6c")
    c.fill(lambda x, y: True, tones(night, lambda x, y: y / 96 + 0.25 * max(0, 1 - ((x - 372) ** 2 + (y - 30) ** 2) ** 0.5 / 120)))
    for k in range(70):
        x, y = int(chance(k, 1) * 480), int(chance(k, 2) * 62)
        c.dot(x, y, "8ca4b4" if chance(k, 3) < 0.7 else "f0ecd0")
    c.oval(372, 28, 11, 11, tones(("c8c090", "f4ecc4"), lambda x, y: 1 - ((x - 367) + (y - 22)) / 18))
    c.oval(376, 25, 9, 9, tones(night, lambda x, y: y / 96 + 0.24), lambda x, y: False)
    c.fill(lambda x, y: y > 78 + 3 * chance(x // 9, 0, 5) - (10 * max(0, 1 - abs(x - 60) / 70)), "0e1828", (0, 60), (480, 90))                 # the far shore
    for k in range(14):
        x = 20 + int(chance(k, 9) * 110)
        c.dot(x, 76 - int(chance(k, 8) * 4), "e8b45c")
    sea = ("0a1424", "12243a", "1e3c50", "3a6474")
    c.fill(lambda x, y: y >= 84, tones(sea, lambda x, y: 0.55 - (y - 84) / 90 + (chance(x // 6, y) - 0.5) * 0.35 + (0.55 if abs(x - 372) < 5 + (y - 84) * 0.5 and chance(x // 3, y, 2) < 0.5 else 0)))
    # The ferry, with light in its windows, and what of it lies on the water
    hull = ("121522", "2a2e42", "4a4e62")
    c.shape([(150, 74), (156, 96), (330, 96), (346, 70), (330, 74)], tones(hull, lambda x, y: 0.9 - (y - 70) / 26))
    c.box(152, 80, 184, 2, "a84038")
    c.box(176, 56, 128, 18, tones(("5c6474", "98a0a4", "d8d8c8"), lambda x, y: 0.8 - (x - 176) / 260 - (y - 56) / 50))
    c.box(196, 44, 74, 12, tones(("4c5466", "8c949c", "ccccc0"), lambda x, y: 0.8 - (x - 196) / 150))
    c.box(214, 26, 18, 18, tones(("5c2028", "a84038", "d87850"), lambda x, y: 0.9 - (x - 214) / 18))
    c.box(214, 26, 18, 4, "181a28")
    for k in range(60):
        x = 226 + k * 2 + int(6 * chance(k, 5))
        c.oval(x, 22 - k * 0.32, 3 + k * 0.09, 2 + k * 0.04, tones(("182a44", "3a4c60", "5c6c78"), lambda px, py, a=1 - k / 60: a * 0.8 * chance(px // 2, py // 2, 7)), lambda px, py: chance(px, py, 11) < 0.5)
    for x in range(184, 298, 12):
        c.box(x, 61, 6, 6, "f8d070")
        c.box(x, 61, 6, 2, "fff0b0")
    for x in range(204, 262, 14):
        c.box(x, 48, 5, 4, "f8d070")
    for y in range(97, 122):
        for x in range(184, 298):
            if (x - 184) % 12 < 6 and chance(x // 2, y, 6) < 0.75 - (y - 97) / 34:
                c.dot(x + int(2 * chance(0, y, 4)), y, "b88848" if chance(x, y, 1) < 0.6 else "e8c068")
    # The quay, its lamp, and those who still wait
    c.fill(lambda x, y: y > 112, tones(("0e1018", "1c2230", "343c48", "5a5c58"), lambda x, y: 0.5 - (y - 112) / 50 + 0.6 * max(0, 1 - ((x - 96) ** 2 + ((y - 112) * 4) ** 2) ** 0.5 / 110) - (0.25 if (y * 3 + x // 40) % 13 == 0 or x % 40 == (y // 5) % 2 * 20 else 0)))
    c.box(94, 32, 4, 82, tones(("10121c", "2c3444", "566070"), lambda x, y: 1 - (x - 94) / 4))
    c.shape([(86, 32), (90, 18), (102, 18), (106, 32)], "f8dc88")
    c.shape([(91, 30), (93, 20), (99, 20), (101, 30)], "fffbe0")
    c.box(84, 32, 24, 2, "181c28")
    c.shape([(86, 18), (96, 11), (106, 18)], "181c28")
    glow = lambda x, y: ((x - 96) ** 2 + (y - 26) ** 2) ** 0.5                                                          # noqa: E731
    for y in range(0, 80):
        for x in range(30, 164):
            d = glow(x, y)
            if 14 < d < 60 and (1 - d / 60) * 0.55 > (BAYER[y % 4 * 4 + x % 4] + 0.5) / 16:
                r, g, b, _ = c.px[y * 480 + x]
                c.px[y * 480 + x] = (min(255, r + 46), min(255, g + 34), min(255, b + 12), 255)
    for k, x in enumerate((404, 424, 440, 461)):
        tall = (56, 48, 60, 52)[k]
        dark = tones(("0a0c14", "161a28", "283044"), lambda px, py, x0=x: 0.55 - (px - x0) / 26)
        c.oval(x, 122 - tall, 5, 6, dark)
        c.shape([(x - 5, 127 - tall), (x - 9, 124), (x + 9, 124), (x + 6, 127 - tall)], dark)
        if k != 1:
            c.box(x - 8, 117 - tall, 16, 2, "0a0c14")
    return c


def booth():
    """The wall of the booth around its window, and the counter. See-through where the window is."""
    c = Canvas(480, 270)
    wood = ("1a1420", "2e2028", "4a3230", "6e4c3a", "946c48")
    grain = lambda x, y: chance(x // 24, y // 2, 1) * 0.16 + chance(x // 7, y, 2) * 0.1                                  # noqa: E731
    lamp = lambda x, y: max(0, 1 - ((x - 150) ** 2 + (y - 190) ** 2) ** 0.5 / 330)                                       # noqa: E731
    c.fill(lambda x, y: y < 134 and not (22 <= x < 458 and 12 <= y < 128), tones(wood, lambda x, y: 0.12 + grain(x, y) + 0.25 * lamp(x, y) - (0.12 if x % 22 == 0 else 0)))
    c.fill(lambda x, y: (20 <= x < 460 and 10 <= y < 130) and not (24 <= x < 456 and 14 <= y < 126), tones(wood, lambda x, y: 0.75 - 0.4 * (x > 240) - 0.2 * (y > 100) + grain(x, y)))
    c.box(238, 14, 4, 112, tones(wood, lambda x, y: 0.7 - (x - 238) * 0.18))
    c.fill(lambda x, y: 134 <= y < 142, tones(wood, lambda x, y: 0.95 - (y - 134) * 0.09 + grain(x, y) - 0.0006 * x))                          # the front edge of the sill
    c.fill(lambda x, y: 142 <= y < 145, "120e18")
    c.fill(lambda x, y: y >= 145, tones(("16141e", "231e28", "3a2c30", "553e38", "7a5a44"), lambda x, y: 0.12 + 0.62 * lamp(x, y) + grain(x, y) * 1.2 - (0.16 if (y - 145) % 31 == 0 else 0)))
    for x, y in ((8, 6), (472, 6), (8, 128), (472, 128)):
        c.oval(x, y, 2, 2, "c89c48")
    return c


def crest():
    c = Canvas(40, 40)
    c.oval(20, 20, 19, 19, "2e5a6c")
    c.oval(20, 20, 16, 16, "e8dcb8")
    c.shape([(9, 23), (13, 30), (27, 30), (31, 23)], "2e5a6c")
    c.box(19, 8, 2, 15, "2e5a6c")
    c.shape([(22, 9), (22, 21), (30, 21)], "b04a3c")
    c.shape([(18, 11), (18, 21), (12, 21)], "2e5a6c")
    return c


def lamp():
    c = Canvas(56, 64)
    c.oval(28, 60, 20, 4, tones(("3a2a20", "8a6430", "d8a850"), lambda x, y: 1 - (x - 8) / 44))
    c.box(26, 24, 4, 36, tones(("5a4024", "b88840", "f0cc78"), lambda x, y: 1 - (x - 26) / 4))
    c.shape([(14, 4), (42, 4), (54, 26), (2, 26)], tones(("0e3c38", "1e6a58", "48a880", "a0e0b0"), lambda x, y: 0.85 - abs(x - 24) / 40 - (y - 4) / 60))
    c.box(2, 26, 52, 2, "fff0b0")
    c.outline("0c0e18")
    return c


ALL = {"quay": quay, "booth": booth, "crest": crest, "lamp": lamp,
       **{who: (lambda who=who: portrait(who)) for who in PEOPLE if who != "tam_twin"}, **{f"photo_{who}": (lambda who=who: photo(who)) for who in PEOPLE}}


def main():
    wrong = 0
    for name, paint in ALL.items():
        path, data = IMAGES / f"{name}.png", paint().png()
        if "--check" not in sys.argv:
            path.write_bytes(data)
        elif not path.is_file() or path.read_bytes() != data:
            print(f"assets/images/{name}.png is not what paint.py makes: run it")
            wrong = 1
    return wrong


if __name__ == "__main__":
    sys.exit(main())
