"""Low-poly forms with flat colours. A piece is a list of (corners, colours): faces whose corners go around against the clock when
one looks at them from outside. Every piece is closed, so nothing has to be drawn from both sides."""
from exact import Chance, add, cos, cross, dot, sin, sub, times, turned, unit


def paint(text):
    """#rrggbb as light. The curve of sRGB as a polynomial, which is off by less than one step of 255."""
    def light(n):
        x = int(text[n:n + 2], 16) / 255
        return x * (x * (x * 0.305306011 + 0.682171111) + 0.012522878)
    return (light(1), light(3), light(5))


def closed(faces, color):
    """Faces of one closed body, turned to the outside, all in one colour."""
    middle = times([sum(c) for c in zip(*(p for f in faces for p in f))], 1 / sum(len(f) for f in faces))
    volume = 0.0
    for f in faces:
        for i in range(1, len(f) - 1):
            volume += dot(sub(f[0], middle), cross(sub(f[i], middle), sub(f[i + 1], middle)))
    light = paint(color) if isinstance(color, str) else color
    return [((list(f) if volume > 0 else list(reversed(f))), [light] * len(f)) for f in faces]


def ring(y, wide, deep, sides, x=0.0, z=0.0, shift=0.0):
    """Corners around an upright axis."""
    return [(x + wide * cos((k + shift) * 360 / sides), y, z - deep * sin((k + shift) * 360 / sides)) for k in range(sides)]


def loft(rings, color):
    """A body through rings with equally many corners each, from one end to the other."""
    faces = [list(reversed(rings[0])), list(rings[-1])]
    for low, high in zip(rings, rings[1:]):
        n = len(low)
        faces += [[low[k], low[(k + 1) % n], high[(k + 1) % n], high[k]] for k in range(n)]
    return closed(faces, color)


def tube(a, b, thick_a, thick_b, color, sides=5):
    along = unit(sub(b, a))
    across = unit(cross(along, (0.0, 0.0, 1.0) if abs(along[2]) < 0.8 else (1.0, 0.0, 0.0)))
    other = cross(along, across)

    def around(at, thick):
        return [add(at, add(times(across, thick * cos(k * 360 / sides)), times(other, thick * sin(k * 360 / sides)))) for k in range(sides)]
    return loft([around(a, thick_a), around(b, thick_b)], color)


def box(low, high, color, top=1.0, cut=0.0):
    """From one corner to the other. top: how much of its width is left above. cut: how much is taken off its upright edges."""
    (x0, y0, z0), (x1, y1, z1) = low, high
    mx, mz = (x0 + x1) / 2, (z0 + z1) / 2

    def level(y, size):
        w, d = (x1 - x0) / 2 * size, (z1 - z0) / 2 * size
        if cut <= 0:
            return [(mx + w, y, mz + d), (mx + w, y, mz - d), (mx - w, y, mz - d), (mx - w, y, mz + d)]
        c = cut
        return [(mx + w, y, mz + d - c), (mx + w, y, mz - d + c), (mx + w - c, y, mz - d), (mx - w + c, y, mz - d),
                (mx - w, y, mz - d + c), (mx - w, y, mz + d - c), (mx - w + c, y, mz + d), (mx + w - c, y, mz + d)]
    return loft([level(y0, 1.0), level(y1, top)], color)


def bevelled(low, high, edge, color):
    """A block whose upper edges are taken off, as every old stone has it."""
    (x0, y0, z0), (x1, y1, z1) = low, high

    def level(y, less):
        return [(x1 - less, y, z1 - less), (x1 - less, y, z0 + less), (x0 + less, y, z0 + less), (x0 + less, y, z1 - less)]
    return loft([level(y0, 0), level(y1 - edge, 0), level(y1, edge)], color)


def spike(at, tip, thick, color, sides=4):
    return tube(at, tip, thick, thick * 0.08, color, sides)


def stone(wide, high, deep, color, seed, sides=6, rough=0.16):
    """A lump that stands on the ground. No two are alike."""
    chance = Chance(seed)
    rings = []
    for y, size in ((0, 0.86), (0.34, 1.0), (0.74, 0.8), (1.0, 0.42)):
        rings.append([(wide / 2 * size * cos(k * 360 / sides) * (1 + chance.around(rough)), high * y * (1 + (chance.around(rough / 2) if y else 0)),
                       -deep / 2 * size * sin(k * 360 / sides) * (1 + chance.around(rough))) for k in range(sides)])
    return loft(rings, color)


# ---- changing what is there ----
def moved(piece, at=(0.0, 0.0, 0.0), way=(0.0, 0.0, 0.0, 1.0), size=1.0):
    return [([add(turned(way, times(p, size)), at) for p in points], colors) for points, colors in piece]


def rough(piece, amount, seed):
    """Moves every corner a little. Corners in the same place move alike, so nothing tears."""
    def shift(p):
        key = [int(c * 1000 + (0.5 if c >= 0 else -0.5)) for c in p]
        chance = Chance((key[0] * 73856093 ^ key[1] * 19349663 ^ key[2] * 83492791 ^ seed * 2971215073) & 0x7FFFFFFF)
        return (p[0] + chance.around(amount), p[1] + chance.around(amount), p[2] + chance.around(amount))
    return [([shift(p) for p in points], colors) for points, colors in piece]


def shaded(piece, low, high, dark=0.55, light=1.0):
    """Darker towards the ground, as a painter would do it: from `dark` at the height low to `light` at the height high."""
    def at(p, color):
        part = max(0.0, min(1.0, (p[1] - low) / (high - low)))
        return times(color, dark + (light - dark) * part)
    return [(points, [at(p, c) for p, c in zip(points, colors)]) for points, colors in piece]


def varied(piece, amount, seed):
    """Every face a little lighter or darker, or a flat colour looks like plastic."""
    chance = Chance(seed)
    done = []
    for points, colors in piece:
        n = 1 + chance.around(amount)
        done.append((points, [times(c, n) for c in colors]))
    return done
