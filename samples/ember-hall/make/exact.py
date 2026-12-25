"""Numbers that come out the same on every computer. Sine, power and the like belong to the system and differ in their last digit;
+ - * / and the square root do not. So everything that ends up in a file is made of those."""
from math import sqrt

HALF_PI = 1.5707963267948966


def sin(degrees):
    x = degrees / 90
    n = int(x + 0.5) if x >= 0 else -int(0.5 - x)
    a = (x - n) * HALF_PI                                   # -45 to 45 degrees from a quarter turn, where a short series is exact
    s = a * a
    if n % 2 == 0:
        value = a * (1 - s / 6 * (1 - s / 20 * (1 - s / 42 * (1 - s / 72 * (1 - s / 110 * (1 - s / 156))))))
    else:
        value = 1 - s / 2 * (1 - s / 12 * (1 - s / 30 * (1 - s / 56 * (1 - s / 90 * (1 - s / 132 * (1 - s / 182))))))
    return -value if n % 4 in (2, 3) else value


def cos(degrees):
    return sin(degrees + 90)


def power(base, whole):
    value = 1.0
    for _ in range(whole):
        value *= base
    return value


def two_to(x):
    """2 to the power of any number: whole octaves, and a series for the rest."""
    n = int(x) if x >= 0 else -int(-x) - 1
    a = (x - n) * 0.6931471805599453
    value, term = 1.0, 1.0
    for i in range(1, 16):
        term *= a / i
        value += term
    return value * (power(2, n) if n >= 0 else 1 / power(2, -n))


class Chance:
    """Random numbers that belong to us: Python may change its own ones."""

    def __init__(self, seed):
        self.state = (seed * 2654435761 + 1013904223) & 0xFFFFFFFF
        for _ in range(4):
            self.next()

    def next(self):                                         # 0 to 1
        self.state = (self.state * 1664525 + 1013904223) & 0xFFFFFFFF
        return (self.state >> 8) / 16777216

    def around(self, amount):                               # -amount to amount
        return (self.next() * 2 - 1) * amount


def mix(a, b, part):
    return a + (b - a) * max(0.0, min(1.0, part))


def out(part):
    """Quick at first, then slow, as look.out in the game."""
    part = 1 - max(0.0, min(1.0, part))
    return 1 - part * part * part


def around(part):
    """look.around in the game: the way of the lamp in the first two hits."""
    part = 1 - max(0.0, min(1.0, part))
    return 1 - part * part


def soft(part):
    """Slow at both ends."""
    part = max(0.0, min(1.0, part))
    return part * part * (3 - 2 * part)


# ---- three numbers ----
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def times(a, n): return (a[0] * n, a[1] * n, a[2] * n)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def length(a): return sqrt(dot(a, a))


def unit(a):
    long = length(a)
    return times(a, 1 / long) if long > 1e-9 else (0.0, 1.0, 0.0)


def between(a, b, part): return tuple(x + (y - x) * part for x, y in zip(a, b))


# ---- turns, as x y z w ----
STILL = (0.0, 0.0, 0.0, 1.0)


def pitch(degrees): return (sin(degrees / 2), 0.0, 0.0, cos(degrees / 2))      # leans forwards
def turn(degrees): return (0.0, sin(degrees / 2), 0.0, cos(degrees / 2))       # as `turn` of a thing
def roll(degrees): return (0.0, 0.0, sin(degrees / 2), cos(degrees / 2))       # to the side


def then(a, *others):
    """The turn a, and in its own axes the next one."""
    for b in others:
        ax, ay, az, aw = a
        bx, by, bz, bw = b
        a = (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx,
             aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)
    return a


def back(q): return (-q[0], -q[1], -q[2], q[3])


def turned(q, v):
    u = (q[0], q[1], q[2])
    t = times(cross(u, v), 2)
    return add(v, add(times(t, q[3]), cross(u, t)))


def towards(a, b):
    """The shortest turn from the direction a to the direction b."""
    a, b = unit(a), unit(b)
    w = 1 + dot(a, b)
    if w < 1e-6:                                            # straight back: any axis across
        axis = unit(cross(a, (1.0, 0.0, 0.0) if abs(a[0]) < 0.7 else (0.0, 0.0, 1.0)))
        return (*axis, 0.0)
    c = cross(a, b)
    n = 1 / sqrt(dot(c, c) + w * w)
    return (c[0] * n, c[1] * n, c[2] * n, w * n)
