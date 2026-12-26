"""The painted effects of Ember Hall: the swing of the lamp and a cloud of dust, each a sheet with one picture per moment, drawn in a few
flat tones with rough edges, as with a brush, and what the moon throws through a window. The swing is light on black, because it is drawn with `shine`."""
import struct
import zlib
from exact import cos, power, sin


def step(low, high, v):
    v = (v - low) / (high - low)
    v = 0.0 if v < 0 else 1.0 if v > 1 else v
    return v * v * (3 - 2 * v)


def lattice(x, y, seed):
    h = (x * 374761393 + y * 668265263 + seed * 974634777) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535


def noise(x, y, seed):                                      # smooth, 0 to 1
    ix, iy = int(x + 4096) - 4096, int(y + 4096) - 4096
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    top = lattice(ix, iy, seed) * (1 - fx) + lattice(ix + 1, iy, seed) * fx
    low = lattice(ix, iy + 1, seed) * (1 - fx) + lattice(ix + 1, iy + 1, seed) * fx
    return top * (1 - fy) + low * fy


def clouds(x, y, seed):
    return noise(x, y, seed) * 0.55 + noise(2 * x, 2 * y, seed + 1) * 0.3 + noise(4 * x, 4 * y, seed + 2) * 0.15


def png(columns, rows, side, paint):
    """`paint(frame, x, y)` with x and y from -1 to 1 gives red, green, blue and how solid it is, 0 to 1. Four looks per pixel."""
    out = bytearray()
    for py in range(rows * side):
        out.append(0)
        for px in range(columns * side):
            frame = py // side * columns + px // side
            sums = [0.0, 0.0, 0.0, 0.0]
            for k in range(4):
                x = (px % side + 0.25 + 0.5 * (k & 1)) / side * 2 - 1
                y = (py % side + 0.25 + 0.5 * (k >> 1)) / side * 2 - 1
                r, g, b, a = paint(frame, x, y)
                sums[0] += r * a
                sums[1] += g * a
                sums[2] += b * a
                sums[3] += a
            solid = sums[3] / 4
            for c in range(3):
                out.append(int(sums[c] / sums[3] * 255 + 0.5) if solid else 0)
            out.append(int(solid * 255 + 0.5))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    head = struct.pack(">IIBBBBB", columns * side, rows * side, 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(bytes(out), 9)) + chunk(b"IEND", b"")


def angle_of(x, y):
    """In degrees from the top of the picture, to the right. By halving, so that no arcus is needed."""
    far = (x * x + y * y) ** 0.5
    if far < 1e-9:
        return 0.0
    u, v = x / far, -y / far                                # sine and cosine of it
    low, high = 0.0, 180.0
    for _ in range(11):
        mid = (low + high) / 2
        if cos(mid) > v:
            low = mid
        else:
            high = mid
    return low if u >= 0 else -low


# From 130 degrees on the right to 90 on the left in four pictures, then it breaks up in four more. Up is where the keeper looks.
def swing(frame, x, y):
    far = (x * x + y * y) ** 0.5
    if far < 0.25 or far > 0.995:
        return 0, 0, 0, 0
    at = angle_of(x, y)
    part = min(1.0, (frame + 1) / 4)
    head = 130 - 220 * (1 - (1 - part) * (1 - part))
    behind = (at - head) / 200                              # 0 at the head, 1 at the end of the tail
    if behind < 0 or at > 135:
        return 0, 0, 0, 0
    old = max(0, frame - 3) / 5                             # 0 while it swings
    tail = (1 - behind) if behind < 1 else 0
    point = step(0, 0.22, behind)                           # and the head runs into a point
    inner = 0.93 - 0.52 * tail * tail * point * (1 - 0.55 * old)
    rough = clouds(at / 26 + 9, far * 9, 3)
    band = step(inner - 0.05, inner + 0.05, far + (rough - 0.5) * 0.22) * step(0.985, 0.95, far)
    left = step(old * 1.15 - 0.12, old * 1.15 + 0.05, rough + 0.25 * tail)
    v = band * tail * left
    if v < 0.06:
        return 0, 0, 0, 0
    edge = step(0.86, 0.95, far) * step(0.2, 0.7, tail)     # white hot at the outer edge
    if v * (0.75 + 0.5 * edge) > 0.62:
        return 1.0, 0.93, 0.72, 1
    if v > 0.26:
        return 1.0, 0.62, 0.22, 1
    return 0.62, 0.20, 0.07, 1


# A cloud that swells and is eaten up from inside. White, so that the game gives it its colour.
def dust(frame, x, y):
    age = frame / 15
    grown = 0.4 + 0.4 * (1 - power(1 - age, 3))
    lumps = clouds(x / grown * 2.1 + 20, y / grown * 2.1 + 20 + age * 0.8, 11)
    far = (x * x + y * y) ** 0.5 / grown
    body = 1 - far + (lumps - 0.5) * 0.95
    if body < 0.12 or lumps < age * 0.72 - 0.02:
        return 0, 0, 0, 0
    lit = (lumps - 0.5) * 1.6 - y / grown * 0.55 - x / grown * 0.25
    if lit > 0.22:
        return 1.0, 1.0, 1.0, 1
    if lit > -0.12:
        return 0.80, 0.82, 0.86, 1
    return 0.60, 0.63, 0.70, 1


# What the moon throws through a window of the chapel: two pointed lights and a round one above them, with lead between the panes.
# Solid all over, because a lamp reads its colours. Black is the wall.
def window(frame, x, y):
    glass, lead = 0.0, 1.0
    for middle in (-0.36, 0.36):
        across, up = (x - middle) / 0.29, y
        if up > -0.05:
            inside = 1 - abs(across) if up < 0.86 else 0
        else:                                               # two circles that meet in a point
            inside = 1 - ((abs(across) + 0.9) ** 2 + ((up + 0.05) / 0.42 * 1.62) ** 2) ** 0.5 / 1.9
            inside *= 1.9
        glass = max(glass, step(0.0, 0.08, inside))
    far = (x * x + (y + 0.66) ** 2) ** 0.5 / 0.24
    glass = max(glass, step(1.0, 0.9, far))
    for line in ((x + y * 0.62) * 3.1, (x - y * 0.62) * 3.1):
        near = abs(line - int(line + 40.5) + 40)
        lead *= step(0.03, 0.09, near)
    old = 0.62 + 0.55 * clouds(x * 3 + 7, y * 3 + 7, 5)     # no two panes are equally clean
    v = glass * (0.12 + 0.88 * lead) * min(1, old)
    tint = lattice(int((x + y * 0.62) * 3.1 + 40.5), int((x - y * 0.62) * 3.1 + 40.5), 9)
    if tint > 0.78:
        return v, v * 0.55, v * 0.40, 1
    if tint > 0.6:
        return v * 0.45, v * 0.75, v, 1
    return v * 0.86, v * 0.95, v, 1


ALL = {"swing@4x2": (4, 2, 256, swing), "dust@4x4": (4, 4, 128, dust), "window": (1, 1, 256, window)}


def one(name):
    return name, png(*ALL[name])
