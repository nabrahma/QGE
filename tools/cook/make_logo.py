"""Draws assets/images/qge.png, the picture of QGE itself: the brass ring of the lens on the dark of the editor, with the tail of a Q.
A game without an icon of its own gets it too. The same bytes on every system: whole numbers and a few square roots.

usage: python tools/cook/make_logo.py"""
import struct
import zlib
from pathlib import Path

SIDE, UNITS = 256, 512                                      # everything below is said in 512 units
BACK, EDGE, BRASS, LIGHT = (28, 30, 34), (47, 51, 58), (217, 164, 65), (242, 205, 128)


def length(x, y):
    return (x * x + y * y) ** 0.5


def cover(distance):  # of a pixel that is so far inside of an edge
    return min(max(distance * SIDE / UNITS + 0.5, 0.0), 1.0)


def mix(a, b, t):
    return tuple(p + (q - p) * t for p, q in zip(a, b))


def pixel(x, y):
    x, y = (x + 0.5) * UNITS / SIDE - UNITS / 2, (y + 0.5) * UNITS / SIDE - UNITS / 2
    qx, qy = abs(x) - 158, abs(y) - 158                     # a square with round corners: 248 to the sides, 90 round
    inside = 90 - length(max(qx, 0), max(qy, 0)) - min(max(qx, qy), 0)
    color = mix(EDGE, BACK, cover(inside - 7))
    glass = cover(118 - length(x, y))                       # it is a little lighter in the lens
    color = mix(color, (36, 38, 43), glass)
    ring = 21 - abs(length(x, y) - 128)
    along = (x + y) / 2 ** 0.5                              # the tail runs down to the right, across the ring
    across = (x - y) / 2 ** 0.5
    tail = 21 - length(max(76 - along, along - 196, 0), across)
    shine = min(max((-x - 2 * y) / 420 + 0.35, 0), 1)       # the light comes from above
    color = mix(color, mix(BRASS, LIGHT, shine), cover(max(ring, tail)))
    return bytes(int(c + 0.5) for c in color) + bytes([int(cover(inside) * 255 + 0.5)])


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


rows = b"".join(b"\0" + b"".join(pixel(x, y) for x in range(SIDE)) for y in range(SIDE))
target = Path(__file__).resolve().parents[2] / "assets/images/qge.png"
target.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIDE, SIDE, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))
print(target.name, target.stat().st_size, "bytes")
