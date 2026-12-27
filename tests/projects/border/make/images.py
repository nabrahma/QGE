"""Draws the images of the border desk into tests/projects/border/assets/images/. Run it only to change them, the .png files are committed.
Everything is ellipses, boxes and polygons in flat colours, nine samples to a pixel."""
import math
import struct
import zlib
from pathlib import Path

FOLDER = Path(__file__).resolve().parents[1] / "assets/images"
SAMPLES = [(i / 3 + 1 / 6, k / 3 + 1 / 6) for i in range(3) for k in range(3)]


def ellipse(x, y, rx, ry):
    return lambda px, py: ((px - x) / rx) ** 2 + ((py - y) / ry) ** 2 <= 1


def box(x, y, w, h, corner=0):
    def inside(px, py):
        dx, dy = max(x + corner - px, px - x - w + corner, 0), max(y + corner - py, py - y - h + corner, 0)
        return x <= px <= x + w and y <= py <= y + h and dx * dx + dy * dy <= corner * corner + 1e-9
    return inside


def polygon(*points):
    def inside(px, py):
        odd = False
        for (ax, ay), (bx, by) in zip(points, points[1:] + points[:1]):
            if (ay > py) != (by > py) and px < (bx - ax) * (py - ay) / (by - ay) + ax:
                odd = not odd
        return odd
    return inside


def both(a, b):
    return lambda x, y: a(x, y) and b(x, y)


def without(a, b):
    return lambda x, y: a(x, y) and not b(x, y)


def draw(name, w, h, shapes, ground=None):
    """shapes: (inside, colour), the later ones on top. ground: a colour or a function of the place; None is see-through."""
    rows = bytearray()
    for y in range(h):
        rows.append(0)
        for x in range(w):
            r = g = b = a = 0
            for sx, sy in SAMPLES:
                colour = None
                for inside, c in reversed(shapes):
                    if inside(x + sx, y + sy):
                        colour = c
                        break
                colour = colour or (ground(x + sx, y + sy) if callable(ground) else ground)
                if colour:
                    r, g, b, a = r + (colour >> 16), g + (colour >> 8 & 255), b + (colour & 255), a + 1
            rows += bytes((r // a, g // a, b // a, a * 255 // 9)) if a else bytes(4)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    FOLDER.mkdir(parents=True, exist_ok=True)
    (FOLDER / f"{name}.png").write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))


def person(name, skin, hair, coat, long=False, bald=False, beard=False, glasses=False, hat=0, wide=0):
    """240 x 300, from the chest up."""
    dark = 0x2A2220
    shade = sum((skin >> s & 255) * 80 // 100 << s for s in (16, 8, 0))
    all_of_it = []
    if long:
        all_of_it += [(ellipse(120, 128, 72 + wide, 86), hair), (box(48 - wide, 128, 144 + 2 * wide, 90, 24), hair)]
    all_of_it += [(ellipse(120, 330, 112, 105), coat), (box(98, 170, 44, 70, 16), shade), (polygon((98, 226), (142, 226), (120, 268)), shade)]
    all_of_it += [(ellipse(120 - 57 - wide, 136, 9, 16), shade), (ellipse(120 + 57 + wide, 136, 9, 16), shade), (ellipse(120, 130, 56 + wide, 72), skin)]
    if beard:
        all_of_it.append((both(ellipse(120, 132, 58 + wide, 74), lambda x, y: y > 154), hair))
    if not bald:
        fringe = polygon((52, 40), (188, 40), (188, 92), (150, 100), (96, 84), (52, 112))
        all_of_it.append((both(ellipse(120, 126, 62 + wide, 78), fringe), hair))
    all_of_it += [(ellipse(97, 134, 9, 6), 0xF4EFE6), (ellipse(143, 134, 9, 6), 0xF4EFE6), (ellipse(98, 134, 4.5, 5), dark), (ellipse(144, 134, 4.5, 5), dark)]
    all_of_it += [(box(84, 118, 26, 5, 2), dark), (box(130, 118, 26, 5, 2), dark), (polygon((120, 136), (130, 162), (113, 162)), shade), (box(104, 178, 32, 5, 2), 0x8C4A42)]
    if glasses:
        for x in (97, 143):
            all_of_it.append((without(ellipse(x, 135, 21, 17), ellipse(x, 135, 17, 13)), dark))
        all_of_it.append((box(115, 132, 10, 4), dark))
    if hat:
        all_of_it += [(both(ellipse(120, 92, 66 + wide, 60), lambda x, y: y < 88), hat), (box(46 - wide, 80, 148 + 2 * wide, 14, 7), sum((hat >> s & 255) * 70 // 100 << s for s in (16, 8, 0)))]
    draw(name, 240, 300, all_of_it)


def shield(x, colour, charge):
    """The arms of a country, 90 wide, inside of a sheet."""
    outline = lambda grow: polygon(*[(x + 45 + (cx - 45) * grow, 50 + (cy - 50) * grow) for cx, cy in ((8, 8), (82, 8), (82, 52), (70, 76), (45, 94), (20, 76), (8, 52))])
    return [(outline(1), 0xC9A44C), (outline(0.88), colour)] + charge


def star(x, y, r):
    return polygon(*[(x + (r if i % 2 == 0 else r * 0.42) * math.sin(i * math.pi / 5), y - (r if i % 2 == 0 else r * 0.42) * math.cos(i * math.pi / 5)) for i in range(10)])


def main():
    person("ada", 0xE3B48E, 0x5B2F22, 0x3E5A54, long=True)
    person("bruno", 0xC98F68, 0x33281F, 0x4B4238, beard=True, wide=6)
    person("ivo", 0xE9C3A2, 0xB08D57, 0x5A3B4A, glasses=True)
    person("otto", 0xDDA988, 0x8A8480, 0x39465C, bald=True, wide=4, hat=0x5B6672)
    # The arms of the two countries, side by side: a sheet of 2 by 1.
    gold = 0xE8C46A
    hills = [(both(polygon((14, 62), (32, 40), (45, 56), (58, 34), (76, 62), (76, 70), (14, 70)), box(0, 0, 90, 100)), gold), (star(45, 26, 11), gold)]
    waves = [(box(100 + 14, 34 + 14 * i, 62, 6, 3), 0xE9EEF0) for i in range(3)]
    draw("arms@2x1", 200, 100, [(f, c) for f, c in shield(0, 0x6E2B2B, hills)] + shield(100, 0x24506B, waves))
    # A stamp that is an image: a frame, and a bar across.
    red = 0xFFFFFF                                          # the colour of the stamp multiplies it
    slash = polygon((60, 82), (300, 26), (300, 42), (60, 98))
    worn = lambda x, y: math.sin(x * 0.37 + math.sin(y * 0.21) * 3) + math.sin(y * 0.53 + x * 0.05) > -1.72
    draw("refused", 360, 124, [(both(without(box(2, 2, 356, 120, 14), box(12, 12, 336, 100, 8)), worn), red), (both(slash, worn), red)] +
         [(both(box(24 + 28 * i, 30, 14, 14, 7), worn), red) for i in range(3)] + [(both(box(266 + 28 * i, 80, 14, 14, 7), worn), red) for i in range(3)])
    # The room: a wall with a window in it, the counter below, and the desk in front. Drawn at half its size.
    def grain(x, y):
        line = math.sin(y * 0.9 + math.sin(x * 0.013) * 5) + math.sin(y * 0.31 + math.sin(x * 0.021 + 2) * 3)
        return 0x4A3A2E if line > 0.9 else 0x46372B if line > -0.6 else 0x423328
    wall, frame, night, sill = 0x59615C, 0x3C423F, 0x8FA3A6, 0x6B5644
    draw("booth", 960, 540, [(box(0, 0, 960, 190), wall), (box(0, 150, 960, 6), 0x4C534F), (box(330, 0, 300, 176), frame), (box(342, 0, 276, 170), night),
                             (box(342, 110, 276, 60), 0x7C9094), (box(0, 176, 960, 70), sill), (box(0, 176, 960, 4), 0x836B55), (box(0, 240, 960, 6), 0x33281F)], grain)


if __name__ == "__main__":
    main()
