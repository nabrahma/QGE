"""What the pictures of Weather Permitting are drawn with: colours in rows, patterns that make two colours look like many, two alphabets. Needs numpy and Pillow: python world.py, weather.py, desk.py and sounds.py make every file in assets again."""
from pathlib import Path

import numpy as np
from PIL import Image

IMAGES = Path(__file__).resolve().parent.parent / "assets/images"
BAYER = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]) / 16.0


def rgb(text):
    text = text.lstrip("#")
    return tuple(int(text[i:i + 2], 16) for i in (0, 2, 4))


def row(text):
    return [rgb(t) for t in text.split()]


INK = rgb("15111b")
IRON = row("1a1722 2a2634 3f3946 5a525c 7d7379 a99c9b d8cbbd")
BRASS = row("2e1d1c 573524 8a5a2c bd8a3e e3bb62 f8e6a4")
LEATHER = row("2a141c 4a2025 74332d a35340 cc7f5b")
FELT = row("23222c 2d2d37 383a43 454850 53575c")
PAPER = row("7f6a58 a8906f cbb58d e2d1a9 f1e6c6 fbf5df")
DUST = row("2b2229 483a3d 6d5850 937a64 b89e7c d6c198 ebdcb8")
CLOUD = row("2b3550 43547a 6379a0 8fa5c0 bccdd9 e4eef0")
BLUE = row("16335e 1f5390 2f7dc0 5cb0e2 a6e0f4 e6fbff")
GREEN = row("16302c 21493a 34703f 5a9a45 93c353 d6e982")
SOIL = row("241a20 3a2829 573a31 7a5540")


class Art:
    def __init__(self, w, h, color=None):
        self.w, self.h = w, h
        self.px = np.zeros((h, w, 4), np.uint8)
        if color is not None:
            self.px[:] = (*color, 255)
        self.y, self.x = np.mgrid[0:h, 0:w]
        self.bayer = BAYER[self.y % 4, self.x % 4]

    # ---- masks ----
    def rect(self, x, y, w, h):
        return (self.x >= x) & (self.x < x + w) & (self.y >= y) & (self.y < y + h)

    def round(self, x, y, w, h, r):
        cx = np.clip(self.x + 0.5, x + r, x + w - r)
        cy = np.clip(self.y + 0.5, y + r, y + h - r)
        return ((self.x + 0.5 - cx) ** 2 + (self.y + 0.5 - cy) ** 2 <= r * r + 0.3) & self.rect(int(np.floor(x)), int(np.floor(y)), int(np.ceil(w)) + 1, int(np.ceil(h)) + 1)

    def oval(self, cx, cy, rx, ry=None):
        ry = rx if ry is None else ry
        return ((self.x + 0.5 - cx) / rx) ** 2 + ((self.y + 0.5 - cy) / ry) ** 2 <= 1

    def shape(self, *points):
        odd = np.zeros((self.h, self.w), bool)
        x, y = self.x + 0.5, self.y + 0.5
        for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
            if ay == by:
                continue
            odd ^= ((ay > y) != (by > y)) & (x < (bx - ax) * (y - ay) / (by - ay) + ax)
        return odd

    def limb(self, x1, y1, x2, y2, r1, r2=None):
        r2 = r1 if r2 is None else r2
        dx, dy = x2 - x1, y2 - y1
        t = np.clip(((self.x + 0.5 - x1) * dx + (self.y + 0.5 - y1) * dy) / max(dx * dx + dy * dy, 1e-6), 0, 1)
        return (self.x + 0.5 - x1 - t * dx) ** 2 + (self.y + 0.5 - y1 - t * dy) ** 2 <= (r1 + (r2 - r1) * t) ** 2

    # ---- paint ----
    def put(self, mask, color, alpha=255):
        self.px[mask] = (*color, alpha)

    def tone(self, mask, colors, value, soft=1.0):
        """value: 0 to 1 for each pixel, dark to bright. Between two colours the pixels take turns; soft 0 makes hard bands."""
        v = np.clip(np.broadcast_to(value, (self.h, self.w)), 0, 0.9999) * (len(colors) - 1)
        base = v.astype(int)
        up = (v - base) > (0.5 + (self.bayer + 1 / 32 - 0.5) * soft)
        table = np.array(colors, np.uint8)
        self.px[mask, :3] = table[np.minimum(base + up, len(colors) - 1)][mask]
        self.px[mask, 3] = 255

    def tint(self, mask, color, amount):
        a = np.broadcast_to(amount, (self.h, self.w))[..., None]
        new = self.px[..., :3] * (1 - a) + np.array(color) * a
        self.px[..., :3] = np.where(mask[..., None], new, self.px[..., :3]).astype(np.uint8)

    def there(self):
        return self.px[..., 3] > 0

    def outline(self, color=INK, inside=False, corners=False):
        m = self.there()
        p = np.pad(m, 1)
        near = p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:]
        if corners:
            near |= p[:-2, :-2] | p[2:, 2:] | p[2:, :-2] | p[:-2, 2:]
        if inside:
            all_in = p[:-2, 1:-1] & p[2:, 1:-1] & p[1:-1, :-2] & p[1:-1, 2:]
            self.put(m & ~all_in, color)
        else:
            self.put(near & ~m, color)

    def paste(self, other, x, y, mask=None):
        x, y = int(x), int(y)
        x0, y0, x1, y1 = max(0, x), max(0, y), min(self.w, x + other.w), min(self.h, y + other.h)
        if x0 >= x1 or y0 >= y1:
            return
        src = other.px[y0 - y:y1 - y, x0 - x:x1 - x].astype(float)
        a = src[..., 3:] / 255
        old = self.px[y0:y1, x0:x1].astype(float)
        new = np.concatenate([src[..., :3] * a + old[..., :3] * (1 - a), np.maximum(old[..., 3:], src[..., 3:])], -1)
        if mask is not None:
            new = np.where(mask[y0:y1, x0:x1, None], new, old)
        self.px[y0:y1, x0:x1] = new.astype(np.uint8)

    def part(self, x, y, w, h):
        out = Art(w, h)
        out.px = self.px[y:y + h, x:x + w].copy()
        return out

    def text(self, x, y, words, color, big=False, scale=(1, 1), gap=1, alpha=255):
        """Returns where the next letter would stand. x may be ("middle", x) or ("right", x)."""
        font, high = (BIG, 7) if big else (SMALL, 5)
        sx, sy = scale
        width = lambda c: len(font.get(c, font["?"])[0])
        total = sum((width(c) + gap) * sx for c in words) - gap * sx
        if isinstance(x, tuple):
            x = x[1] - (total // 2 if x[0] == "middle" else total)
        for c in words:
            glyph = font.get(c, font["?"])
            for j in range(high):
                for i, dot in enumerate(glyph[j]):
                    if dot == "#":
                        self.px[max(0, y + j * sy):max(0, y + (j + 1) * sy), max(0, x + i * sx):max(0, x + (i + 1) * sx)] = (*color, alpha)
            x += (width(c) + gap) * sx
        return x

    def save(self, name):
        IMAGES.mkdir(parents=True, exist_ok=True)
        Image.fromarray(self.px).save(IMAGES / f"{name}.png", optimize=True)


def sheet(name, pictures, columns=None):
    columns = columns or len(pictures)
    rows = (len(pictures) + columns - 1) // columns
    w, h = pictures[0].w, pictures[0].h
    out = Art(w * columns, h * rows)
    for i, one in enumerate(pictures):
        out.px[i // columns * h:i // columns * h + h, i % columns * w:i % columns * w + w] = one.px
    out.save(f"{name}@{columns}x{rows}")


def noise(w, h, cell, seed):
    """Soft spots, 0 to 1."""
    r = np.random.default_rng(seed)
    gw, gh = w // cell + 3, h // cell + 3
    g = r.random((gh, gw))
    y, x = np.mgrid[0:h, 0:w] / cell
    i, j = x.astype(int), y.astype(int)
    fx, fy = x - i, y - j
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    return (g[j, i] * (1 - fx) + g[j, i + 1] * fx) * (1 - fy) + (g[j + 1, i] * (1 - fx) + g[j + 1, i + 1] * fx) * fy


def specks(w, h, share, seed):
    return np.random.default_rng(seed).random((h, w)) < share


# ---- letters ----
def letters(text, high):
    out = {" ": [".."] * high}
    lines = text.strip("\n").split("\n")
    for at in range(0, len(lines), high + 1):
        names = lines[at].split()
        cells = [line.split() for line in lines[at + 1:at + 1 + high]]
        for i, name in enumerate(names):
            out[name] = [c[i] for c in cells]
    return out


SMALL = letters("""
A B C D E F G H I J K L M
.#. ##. .## ##. ### ### .## #.# # ..# #.# #.. #...#
#.# #.# #.. #.# #.. #.. #.. #.# # ..# #.# #.. ##.##
### ##. #.. #.# ##. ##. #.# ### # ..# ##. #.. #.#.#
#.# #.# #.. #.# #.. #.. #.# #.# # #.# #.# #.. #...#
#.# ##. .## ##. ### #.. .## #.# # .#. #.# ### #...#
N O P Q R S T U V W X Y Z
#..# .#. ##. .#. ##. .## ### #.# #.# #...# #.# #.# ###
##.# #.# #.# #.# #.# #.. .#. #.# #.# #...# #.# #.# ..#
#.## #.# ##. #.# ##. .#. .#. #.# #.# #.#.# .#. .#. .#.
#..# #.# #.. .#. #.# ..# .#. #.# #.# ##.## #.# .#. #..
#..# .#. #.. ..# #.# ##. .#. ### .#. #...# #.# .#. ###
0 1 2 3 4 5 6 7 8 9 . , : - ! / ? ' + #
### .# ### ### #.# ### ### ### ### ### . . . .. # ..# ## # ... .#.#.
#.# ## ..# ..# #.# #.. #.. ..# #.# #.# . . # .. # ..# .# # .#. #####
#.# .# ### .## ### ### ### .#. ### ### . . . ## # .#. #. . ### .#.#.
#.# .# #.. ..# ..# ..# #.# .#. #.# ..# . # # .. . #.. .. . .#. #####
### .# ### ### ..# ### ### .#. ### ### # # . .. # #.. #. . ... .#.#.
""", 5)

BIG = letters("""
A B C D E F G H I J K L M
.###. ####. .###. ####. ##### ##### .###. #...# ### ..### #...# #.... #...#
#...# #...# #...# #...# #.... #.... #...# #...# .#. ...#. #..#. #.... ##.##
#...# #...# #.... #...# #.... #.... #.... #...# .#. ...#. #.#.. #.... #.#.#
##### ####. #.... #...# ####. ####. #.### ##### .#. ...#. ##... #.... #.#.#
#...# #...# #.... #...# #.... #.... #...# #...# .#. ...#. #.#.. #.... #...#
#...# #...# #...# #...# #.... #.... #...# #...# .#. #..#. #..#. #.... #...#
#...# ####. .###. ####. ##### #.... .###. #...# ### .##.. #...# ##### #...#
N O P Q R S T U V W X Y Z
#...# .###. ####. .###. ####. .#### ##### #...# #...# #...# #...# #...# #####
##..# #...# #...# #...# #...# #.... ..#.. #...# #...# #...# #...# #...# ....#
#.#.# #...# #...# #...# #...# #.... ..#.. #...# #...# #...# .#.#. .#.#. ...#.
#.#.# #...# ####. #...# ####. .###. ..#.. #...# #...# #.#.# ..#.. ..#.. ..#..
#..## #...# #.... #.#.# #.#.. ....# ..#.. #...# #...# #.#.# .#.#. ..#.. .#...
#...# #...# #.... #..#. #..#. ....# ..#.. #...# .#.#. ##.## #...# ..#.. #....
#...# .###. #.... .##.# #...# ####. ..#.. .###. ..#.. #...# #...# ..#.. #####
0 1 2 3 4 5 6 7 8 9 . , : - ! / ?
.###. ..#.. .###. ####. ...#. ##### .###. ##### .###. .###. . .. . ... # ....# .###.
#...# .##.. #...# ....# ..##. #.... #.... ....# #...# #...# . .. . ... # ...#. #...#
#..## ..#.. ....# ....# .#.#. ####. #.... ...#. #...# #...# . .. # ... # ...#. ....#
#.#.# ..#.. ...#. .###. #..#. ....# ####. ...#. .###. .#### . .. . ### # ..#.. ...#.
##..# ..#.. ..#.. ....# ##### ....# #...# ..#.. #...# ....# . .. . ... # .#... ..#..
#...# ..#.. .#... ....# ...#. #...# #...# ..#.. #...# ....# . .# # ... . .#... .....
.###. .###. ##### ####. ...#. .###. .###. ..#.. .###. .###. # #. . ... # #.... ..#..
""", 7)
