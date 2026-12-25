"""What the hall is built of. Stones are nearly white here: the scene gives them their colour, so one model serves every room.
Those called `unit` below are one metre wide, high and deep, as the built-in shapes are, and a scene stretches them."""
from exact import Chance, add, cos, mix, pitch, sin, turn, then
from shapes import bevelled, box, loft, moved, ring, rough, shaded, spike, stone, tube, varied

STONE, DARK, IRON = "#e8ecf2", "#8a90a0", "#59616e"
PLAIN = ("plain", None)
HOT = ("hot", (1.0, 0.42, 0.08))                            # the light of coals. Orange belongs to fire alone


def plain(*pieces):
    return [(piece, PLAIN, None) for piece in pieces]


# ---- the floor, unit: a plate is 5 centimetres thick, so its bevel is steep here ----
def slab(x0, z0, x1, z1, seed, high=1.0):
    chance, less = Chance(seed), 0.02
    tilt = [high - 0.1 * chance.next() for _ in range(4)]
    low = [(x1, 0.0, z1), (x1, 0.0, z0), (x0, 0.0, z0), (x0, 0.0, z1)]
    edge = [(x, tilt[k] - 0.3, z) for k, (x, _, z) in enumerate(low)]
    top = [(x - less if x == x1 else x + less, tilt[k], z - less if z == z1 else z + less) for k, (x, _, z) in enumerate(low)]
    return varied(loft([low, edge, top], STONE), 0.05, seed)


def plate_a(): return plain(slab(-0.5, -0.5, 0.5, 0.5, 1))


def plate_b():                                              # cracked across
    a = loft([[(0.5, y, 0.5), (0.5, y, -0.5), (0.12, y, -0.5), (-0.16, y, 0.5)] for y in (0, 0.7)] + [[(0.48, 1, 0.48), (0.48, 1, -0.48), (0.15, 1, -0.48), (-0.13, 1, 0.48)]], STONE)
    b = loft([[(-0.18, y, 0.5), (0.1, y, -0.5), (-0.5, y, -0.5), (-0.5, y, 0.5)] for y in (0, 0.5)] + [[(-0.21, 0.8, 0.48), (0.07, 0.8, -0.48), (-0.48, 0.8, -0.48), (-0.48, 0.8, 0.48)]], STONE)
    return plain(varied(a, 0.05, 2), varied(b, 0.07, 3))


def plate_c():                                              # four small ones, one of them has sunk in
    return plain(slab(-0.5, -0.5, -0.02, 0.06, 4), slab(0.0, -0.5, 0.5, -0.08, 5), slab(-0.5, 0.08, -0.1, 0.5, 6, 0.7), slab(-0.08, 0.08, 0.5, 0.5, 7), slab(0.0, -0.06, 0.5, 0.06, 8, 0.86))


# ---- walls: two metres long, three high, one deep. Rows of blocks before a dark core ----
def wall(seed, broken=False):
    chance, pieces = Chance(seed), [box((-1, 0, -0.44), (1, 2.3 if broken else 2.92, 0.44), DARK)]
    rows = 6
    for row in range(rows):
        y0, y1 = row * 0.5, row * 0.5 + 0.485
        cuts = [-1.0] + [x + chance.around(0.1) for x in ((-0.34, 0.34) if row % 2 else (-0.6, 0.0, 0.62))] + [1.0]
        for x0, x1 in zip(cuts, cuts[1:]):
            if broken and row >= 4 and chance.next() < (0.45 if row == 4 else 0.8):
                continue
            stick = 0.5 + chance.around(0.035)
            block = bevelled((x0 + 0.012, y0, -stick), (x1 - 0.012, y1, stick), 0.035, STONE)
            pieces.append(varied(rough(block, 0.01, seed + row), 0.13, chance.state & 0xFFFF))
    return plain(*[shaded(p, -0.2, 2.6, 0.62, 1.05) for p in pieces])


def wall_a(): return wall(11)
def wall_b(): return wall(12)
def wall_broken(): return wall(13, True)


def corner():                                               # a buttress where walls meet or end: 1.3 wide, 3.25 high
    pieces = [rough(bevelled((-0.65, 0, -0.65), (0.65, 0.5, 0.65), 0.06, STONE), 0.012, 21)]
    for row in range(5):
        wide = 0.57 + (0.025 if row % 2 else 0)
        pieces.append(varied(rough(bevelled((-wide, 0.5 + row * 0.5, -wide), (wide, 0.985 + row * 0.5, wide), 0.04, STONE), 0.012, 22 + row), 0.1, 30 + row))
    pieces.append(varied(rough(loft([ring(3.0, 0.92, 0.92, 4, shift=0.5), ring(3.14, 0.92, 0.92, 4, shift=0.5), ring(3.3, 0.6, 0.6, 4, shift=0.5)], STONE), 0.01, 40), 0.08, 41))
    return plain(*[shaded(p, -0.2, 2.8, 0.62, 1.08) for p in pieces])


def sill():                                                 # the low wall next to the camera: two metres long, one high, stretched to its height
    chance, pieces = Chance(51), []
    cuts = [-1.0, -0.42, 0.2, 1.0]
    for x0, x1 in zip(cuts, cuts[1:]):
        pieces.append(varied(rough(bevelled((x0 + 0.012, 0, -0.5), (x1 - 0.012, 1 - 0.12 * chance.next(), 0.5), 0.1, STONE), 0.012, 52), 0.1, chance.state & 0xFFFF))
    return plain(*pieces)


# ---- pillars, unit ----
def pillar():
    pieces = [loft([ring(0, 0.5, 0.5, 10), ring(0.06, 0.5, 0.5, 10), ring(0.09, 0.43, 0.43, 10)], STONE)]
    for k in range(3):                                      # three drums with a joint between two
        y = 0.09 + k * 0.255
        pieces.append(varied(loft([ring(y, 0.4, 0.4, 10), ring(y + 0.012, 0.43, 0.43, 10), ring(y + 0.243, 0.42, 0.42, 10), ring(y + 0.255, 0.39, 0.39, 10)], STONE), 0.09, 61 + k))
    pieces.append(loft([ring(0.855, 0.4, 0.4, 10), ring(0.92, 0.55, 0.55, 10), ring(1.0, 0.55, 0.55, 10)], STONE))
    return plain(*[shaded(rough(p, 0.008, 65), -0.1, 0.9, 0.6, 1.05) for p in pieces])


def pillar_broken():
    chance = Chance(71)
    top = [(x, y - 0.24 * chance.next(), z) for x, y, z in ring(1.0, 0.42, 0.42, 10)]
    pieces = [loft([ring(0, 0.5, 0.5, 10), ring(0.09, 0.5, 0.5, 10), ring(0.13, 0.43, 0.43, 10)], STONE),
              varied(loft([ring(0.13, 0.42, 0.42, 10), ring(0.45, 0.43, 0.43, 10)], STONE), 0.09, 72),
              varied(loft([ring(0.46, 0.43, 0.43, 10), top, [(x * 0.4, y - 0.1, z * 0.4) for x, y, z in top]], STONE), 0.1, 73)]
    return plain(*[shaded(rough(p, 0.01, 74), -0.1, 0.9, 0.6, 1.05) for p in pieces])


def foot():                                                 # what a pillar stands on
    return plain(varied(rough(loft([ring(0, 0.62, 0.62, 8, shift=0.5), ring(0.6, 0.62, 0.62, 8, shift=0.5), ring(1, 0.55, 0.55, 8, shift=0.5)], STONE), 0.01, 81), 0.08, 82))


def torch():                                                # an iron bowl, cold until the lamp burns. On a pillar, half a metre wide
    pieces = [loft([ring(0, 0.16, 0.16, 7), ring(0.05, 0.13, 0.13, 7), ring(0.09, 0.2, 0.2, 7), ring(0.24, 0.29, 0.29, 7), ring(0.25, 0.24, 0.24, 7), ring(0.17, 0.18, 0.18, 7)], IRON),
              loft([ring(0.16, 0.2, 0.2, 7), ring(0.2, 0.12, 0.12, 7)], "#15171d")]
    pieces += [spike((0.27 * cos(k * 90 + 45), 0.2, 0.27 * sin(k * 90 + 45)), (0.33 * cos(k * 90 + 45), 0.4, 0.33 * sin(k * 90 + 45)), 0.03, IRON) for k in range(4)]
    return plain(*pieces)


# ---- the door: unit, and a frame of its own size around it ----
def door():
    pieces = []
    for k in range(6):
        x = -0.5 + k / 6
        pieces.append(varied(box((x + 0.004, 0.0, -0.3), (x + 1 / 6 - 0.004, 1.0, 0.3), "#c4bcb6"), 0.16, 91 + k))
    for y in (0.16, 0.74):
        pieces.append(box((-0.5, y, -0.44), (0.5, y + 0.09, 0.44), IRON))
        pieces += [moved(loft([ring(0, 0.02, 0.02, 5), ring(0.12, 0.008, 0.008, 5)], IRON), (x, y + 0.045, 0.42), pitch(90)) for x in (-0.42, -0.25, -0.08, 0.08, 0.25, 0.42)]
    pieces.append(moved(loft([ring(0, 0.055, 0.05, 6), ring(0.2, 0.03, 0.028, 6)], IRON), (0.0, 0.47, 0.3), pitch(90)))
    return plain(*[shaded(p, -0.2, 0.9, 0.6, 1.05) for p in pieces])


def frame():                                                # stands where the door stands, and stays when it has sunk
    pieces = []
    for side in (-1, 1):
        for row in range(5):
            wide = 0.24 + (0.05 if row % 2 else 0)
            pieces.append(varied(rough(bevelled((side * 1.52 - wide, row * 0.5, -0.42), (side * 1.52 + wide, row * 0.5 + 0.485, 0.42), 0.035, STONE), 0.01, 101 + row), 0.1, 103 + row))
    for k in range(5):                                      # the stones above, the middle one is larger
        x = (k - 2) * 0.72
        more = 0.16 if k == 2 else 0
        pieces.append(varied(rough(loft([[(x + 0.31, 2.5, 0.44 + more / 2), (x + 0.31, 2.5, -0.44), (x - 0.31, 2.5, -0.44), (x - 0.31, 2.5, 0.44 + more / 2)],
                                         [(x + 0.35, 3.05 + more, 0.44 + more / 2), (x + 0.35, 3.05 + more, -0.44), (x - 0.35, 3.05 + more, -0.44), (x - 0.35, 3.05 + more, 0.44 + more / 2)]], STONE), 0.012, 110 + k), 0.1, 111 + k))
    return plain(*[shaded(p, -0.2, 2.8, 0.62, 1.1) for p in pieces])


# ---- the big lamp: in the scene 1.5 wide and 0.5 high, so three high here is 1.5 metres ----
def bowl(coals):
    pieces = [loft([ring(0, 0.52, 0.52, 10), ring(0.3, 0.52, 0.52, 10), ring(0.44, 0.44, 0.44, 10)], STONE),
              loft([ring(0.44, 0.38, 0.38, 10), ring(0.75, 0.36, 0.36, 10), ring(0.86, 0.26, 0.26, 10)], STONE),
              loft([ring(0.86, 0.18, 0.18, 8), ring(1.3, 0.13, 0.13, 8), ring(1.8, 0.17, 0.17, 8)], STONE),
              loft([ring(1.8, 0.2, 0.2, 10), ring(2.0, 0.34, 0.34, 10), ring(2.5, 0.47, 0.47, 10), ring(2.72, 0.5, 0.5, 10), ring(2.76, 0.42, 0.42, 10), ring(2.45, 0.34, 0.34, 10)], STONE)]
    pieces = [varied(shaded(rough(p, 0.006, 121 + k), -0.4, 2.6, 0.6, 1.08), 0.08, 122 + k) for k, p in enumerate(pieces)]
    for k in range(5):                                      # claws that hold the bowl
        a = k * 72 + 18
        pieces.append(tube((0.36 * cos(a), 1.75, 0.36 * sin(a)), (0.51 * cos(a), 2.6, 0.51 * sin(a)), 0.03, 0.03, IRON, 4))
        pieces.append(spike((0.51 * cos(a), 2.6, 0.51 * sin(a)), (0.47 * cos(a), 3.25, 0.47 * sin(a)), 0.03, IRON))
    done = plain(*pieces)
    done.append((loft([ring(2.4, 0.4, 0.4, 10), ring(2.52, 0.36, 0.36, 10)], "#0d0f14"), PLAIN, None))
    chance = Chance(131)
    for k in range(9):
        a, r = k * 137.5, 0.3 * (k + 0.5) / 9 + 0.05
        lump = moved(rough(loft([ring(0, 0.09, 0.09, 5), ring(0.2, 0.1, 0.1, 5), ring(0.36, 0.05, 0.05, 5)], "#ff8a30" if coals else "#1b1e26"), 0.02, 140 + k), (r * cos(a), 2.46 + 0.05 * chance.next(), r * sin(a)))
        done.append((lump, HOT if coals and k % 3 else PLAIN, None))
    return done


def lamp_cold(): return bowl(False)
def lamp_burning(): return bowl(True)


# ---- what lies and hangs around ----
def rubble(seed):
    one = varied(rough(stone(1.0, 1.0, 1.0, STONE, seed, 6, 0.2), 0.03, seed), 0.12, seed)
    two = varied(moved(stone(0.42, 0.4, 0.46, STONE, seed + 7, 5, 0.2), (0.52, 0, 0.36)), 0.12, seed + 1)
    return plain(shaded(one, -0.2, 0.9, 0.6, 1.05), shaded(two, -0.2, 0.9, 0.6, 1.05))


def rubble_a(): return rubble(151)
def rubble_b(): return rubble(152)


def rubble_c():                                             # a block from the wall, fallen on its edge
    block = varied(rough(moved(bevelled((-0.42, 0, -0.34), (0.42, 0.62, 0.34), 0.06, STONE), (0, 0.12, 0), then(turn(20), pitch(16))), 0.02, 153), 0.1, 154)
    small = varied(moved(stone(0.4, 0.36, 0.4, STONE, 155, 5, 0.2), (-0.46, 0, 0.4)), 0.1, 156)
    return plain(shaded(block, -0.2, 0.9, 0.6, 1.05), shaded(small, -0.2, 0.9, 0.6, 1.05))


def bench():                                                # unit
    pieces = [bevelled((-0.5, 0.68, -0.5), (0.5, 1.0, 0.5), 0.05, STONE)]
    pieces += [bevelled((x - 0.05, 0, -0.38), (x + 0.05, 0.7, 0.38), 0.02, STONE) for x in (-0.38, 0.38)]
    pieces.append(box((-0.36, 0.3, -0.07), (0.36, 0.46, 0.07), STONE))
    return plain(*[varied(shaded(p, -0.2, 0.9, 0.6, 1.0), 0.08, 160 + k) for k, p in enumerate(pieces)])


def kerb():                                                 # the edge of a pit, unit, along x
    chance, pieces, x = Chance(171), [], -0.5
    for k, long in enumerate((0.21, 0.17, 0.24, 0.16, 0.22)):
        pieces.append(varied(bevelled((x + 0.004, 0, -0.5), (x + long - 0.004, 1 - 0.3 * chance.next(), 0.5), 0.1, STONE), 0.1, 172 + k))
        x += long
    return plain(*pieces)


def altar():                                                # unit: a boon burns on it
    return plain(*[varied(shaded(rough(p, 0.01, 181), -0.2, 1, 0.6, 1.05), 0.08, 182) for p in (
        loft([ring(0, 0.5, 0.5, 8), ring(0.16, 0.5, 0.5, 8), ring(0.22, 0.36, 0.36, 8)], STONE), loft([ring(0.22, 0.32, 0.32, 8), ring(0.74, 0.28, 0.28, 8)], STONE),
        loft([ring(0.74, 0.32, 0.32, 8), ring(0.84, 0.5, 0.5, 8), ring(1.0, 0.5, 0.5, 8), ring(0.94, 0.38, 0.38, 8)], STONE))])


def banner(ends, sign):
    """Unit: a cloth on a rod, burnt off below. Its sign is woven in a paler thread."""
    pieces, n = [], len(ends) - 1
    for k in range(n):
        x0, x1 = -0.46 + 0.92 * k / n, -0.46 + 0.92 * (k + 1) / n
        fold = 0.3 if k % 2 else -0.1
        cloth = loft([[(x1, 0.96, fold + 0.3), (x1, 0.96, fold - 0.3), (x0, 0.96, -fold - 0.3), (x0, 0.96, -fold + 0.3)],
                      [(x1, ends[k + 1], fold + 0.2), (x1, ends[k + 1], fold - 0.2), (x0, ends[k], -fold - 0.2), (x0, ends[k], -fold + 0.2)]], "#e6e2ea")
        pieces.append(varied(shaded(cloth, 0.0, 0.6, 0.35, 1.0), 0.14, 190 + k))
    pieces.append(tube((-0.52, 0.965, 0), (0.52, 0.965, 0), 0.02, 0.02, IRON, 5))
    pieces += sign
    return plain(*pieces)


def patch(corners, color="#ffffff"):                        # a flat form in front of the cloth
    return loft([[(x, y, 0.75) for x, y in corners], [(x, y, 0.3) for x, y in corners]], color)


def banner_a(): return banner((0.12, 0.0, 0.2, 0.06, 0.3), [patch([(-0.16, 0.5), (0.16, 0.5), (0.2, 0.6), (-0.2, 0.6)]), patch([(-0.09, 0.62), (0.1, 0.62), (0.02, 0.84)])])       # a lamp
def banner_b(): return banner((0.34, 0.14, 0.24, 0.0, 0.1), [patch([(x - 0.07, y), (x, y - 0.075), (x + 0.07, y), (x, y + 0.1)]) for x, y in ((0, 0.76), (-0.15, 0.55), (0.15, 0.55))])     # three embers


# ---- fire, and what is left of somebody ----
def tongue():                                               # unit: a flame, the tint gives its colour
    rings = [ring(0, 0.24, 0.24, 6), ring(0.16, 0.46, 0.46, 6, 0.02), ring(0.42, 0.36, 0.36, 6, -0.03, 0.02), ring(0.72, 0.16, 0.16, 6, 0.05, -0.02), ring(1.0, 0.01, 0.01, 6, -0.02)]
    return plain(loft([[(x * cos(k * 14) + z * sin(k * 14), y, z * cos(k * 14) - x * sin(k * 14)) for x, y, z in r] for k, r in enumerate(rings)], "#ffffff"))


def coal():                                                 # unit, its middle in the middle: a hot heart
    return plain(varied(rough(loft([ring(-0.5, 0.16, 0.16, 6), ring(-0.24, 0.42, 0.42, 6, shift=0.5), ring(0.1, 0.5, 0.5, 6), ring(0.36, 0.34, 0.34, 6, shift=0.5), ring(0.5, 0.12, 0.12, 6)], "#ffffff"), 0.03, 201), 0.1, 202))


def splinter():
    return plain(varied(rough(loft([ring(0, 0.3, 0.24, 5), ring(0.4, 0.5, 0.4, 5), ring(1.0, 0.1, 0.12, 5, 0.1)], "#ffffff"), 0.06, 211), 0.12, 212))


def cracks():                                               # below the shield of a warden, where the stone breaks open
    pieces = []
    for k, (x0, z0, x1, z1, wide) in enumerate(((0, 0, 0.62, 0.3, 0.09), (0, 0, -0.55, 0.42, 0.08), (0, 0, -0.3, -0.52, 0.09), (0, 0, 0.5, -0.4, 0.07), (0.3, 0.14, 0.42, 0.56, 0.05),
                                                 (-0.28, 0.2, -0.7, 0.02, 0.05), (-0.15, -0.26, 0.12, -0.6, 0.05))):
        dx, dz = x1 - x0, z1 - z0
        far = (dx * dx + dz * dz) / (abs(dx) + abs(dz))
        ax, az = -dz / far * wide, dx / far * wide
        pieces.append(loft([[(x0 + ax, y, z0 + az), (x1 + ax * 0.2, y, z1 + az * 0.2), (x1 - ax * 0.2, y, z1 - az * 0.2), (x0 - ax, y, z0 - az)] for y in (0.0, 0.05)], "#ffffff"))
    pieces.append(loft([ring(-0.02, 0.2, 0.2, 7), ring(0.06, 0.16, 0.16, 7)], "#ffffff"))
    return plain(*pieces)


ALL = {f.__name__: f for f in (plate_a, plate_b, plate_c, wall_a, wall_b, wall_broken, corner, sill, pillar, pillar_broken, foot, torch, door, frame, lamp_cold, lamp_burning,
                               rubble_a, rubble_b, rubble_c, bench, kerb, altar, banner_a, banner_b, tongue, coal, splinter, cracks)}
