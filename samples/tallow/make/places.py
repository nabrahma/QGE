"""What stands around: arches, windows, pillars, bells, benches, grass along the rock. All of it is flat and lies in layers, one behind the other."""
from brush import Canvas, Chance, clamp, mix, oval, rgb, smooth
from figures import BELL, BELL_DARK, BELL_LIGHT, BRASS, BRASS_DARK, CAP_LIGHT, INK, WAX, WAX_DARK

STONE, STONE_DARK, STONE_LIGHT = rgb("46566a"), rgb("1c2431"), rgb("8ea3b8")


def arch(w, h, sill, top):
    """A pointed one, as in an old church. sill: where its feet are; top: where it ends."""
    half = w / 2
    return smooth([(h - half, sill, 1), (h - half, top + half * 1.15), (h - half * 0.62, top + half * 0.42), (h, top, 1), (h + half * 0.62, top + half * 0.42), (h + half, top + half * 1.15), (h + half, sill, 1)], steps=10)


def hole(line):                                            # the other way round, so that it takes away
    return line[::-1]


def way_round(line):
    area = sum(ax * by - bx * ay for (ax, ay), (bx, by) in zip(line, line[1:] + line[:1]))
    return line if area >= 0 else line[::-1]


def cut(outer, *holes):
    return [way_round(outer), *(hole(way_round(one)) for one in holes)]


def arcade():
    """A wall with two tall windows and thin bars. Grey, for its room gives it its colour."""
    c = Canvas(1024, 1024)
    wall = [(0, 0), (1024, 0), (1024, 1024), (0, 1024)]
    holes = [arch(330, 256, 930, 110), arch(330, 768, 930, 110)]
    c.fill(cut(wall, *holes), lambda y: mix((150, 150, 150), (92, 92, 92), y / 1024))
    for middle in (256, 768):
        for dx in (-55, 55):
            c.stroke([(middle + dx, 930), (middle + dx, 260)], (12, 12), (96, 96, 96))
        c.stroke(smooth([(middle - 165, 420), (middle - 55, 330), (middle, 250), (middle + 55, 330), (middle + 165, 420)], False), (12, 12), (96, 96, 96))
        c.stroke([(middle - 165, 640), (middle + 165, 640)], (12, 12), (96, 96, 96))
        edge = arch(360, middle, 930, 86)
        c.stroke(edge + [edge[0]], (9, 9), (196, 196, 196))
        c.fill([(middle - 205, 930), (middle + 205, 930), (middle + 190, 968), (middle - 190, 968)], (176, 176, 176))
    for x in (0, 512, 1024):
        c.fill([(x - 46, 0), (x + 46, 0), (x + 46, 1024), (x - 46, 1024)], lambda y: mix((170, 170, 170), (110, 110, 110), y / 1024))
        c.stroke([(x + 38, 0), (x + 38, 1024)], (6, 6), (206, 206, 206))
        c.fill([(x - 62, 208), (x + 62, 208), (x + 50, 250), (x - 50, 250)], (190, 190, 190))
    return c


def pillar():
    c = Canvas(256, 1024)
    c.fill([(70, 60), (186, 60), (186, 964), (70, 964)], lambda y: mix((160, 160, 160), (84, 84, 84), y / 1024))
    for x, wide, tone in ((96, 8, 70), (128, 8, 78), (160, 8, 92), (180, 7, 214)):
        c.stroke([(x, 70), (x, 956)], (wide, wide), (tone, tone, tone), 0.8)
    for y0, y1, out in ((0, 34, 118), (34, 62, 88), (962, 990, 88), (990, 1024, 118)):
        c.fill([(128 - out, y0), (128 + out, y0), (128 + out - 8, y1), (128 - out + 8, y1)], (150, 150, 150))
        c.stroke([(128 - out + 4, y0 + 4), (128 + out - 4, y0 + 4)], (5, 5), (216, 216, 216), 0.8)
    chance = Chance(5)
    for _ in range(9):                                     # it has seen better days
        y, side = chance(120, 900), 70 if chance() < 0.5 else 186
        c.stroke(smooth([(side, y), (side + (24 if side == 70 else -24), y + chance(8, 26)), (side + (18 if side == 70 else -18), y + chance(40, 80))], False), (5, 1), (54, 54, 54), 0.9)
    return c


def bell():
    c = Canvas(256, 512)
    c.stroke([(128, 0), (128, 230)], (8, 8), BELL_DARK)
    for y in range(6, 230, 22):
        c.stroke([(122, y), (134, y + 9)], (3, 3), BRASS_DARK)
    shape = smooth([(104, 232), (152, 232), (178, 262), (188, 340), (222, 392), (224, 412), (128, 424), (32, 412), (34, 392), (68, 340), (78, 262)])
    c.fill(oval(128, 424, 19, 21), BELL_DARK)
    c.fill(shape, lambda y: mix(BELL, BELL_DARK, clamp((y - 240) / 210)))
    only = Canvas(256, 512)
    only.fill(shape, BELL)
    c.fill(smooth([(20, 200), (100, 226), (92, 330), (66, 430), (10, 440)]), BELL_DARK, 0.6, only)
    c.stroke(smooth([(158, 244), (172, 300), (180, 346), (208, 396)], False), (3, 12, 11, 4), BELL_LIGHT, 0.8, only)
    for dy in (376, 392):
        c.stroke(smooth([(30, dy), (128, dy + 13), (226, dy)], False), (3, 5, 3), BELL_DARK, 0.9, only)
    return c


def bench():
    c = Canvas(320, 256)
    iron = rgb("66748f")
    for x in (64, 236):
        c.stroke(smooth([(x, 248), (x + 2, 196), (x - 8, 150), (x + 2, 92)], False), (13, 9), iron)
        c.stroke(smooth([(x - 26, 248), (x, 222), (x + 26, 248)], False), (9, 9), iron)
    for y in (108, 132):
        c.stroke(smooth([(38, y + 3), (150, y - 4), (264, y + 3)], False), (15, 15, 15), rgb("6f4a35"))
        c.stroke(smooth([(40, y - 2), (150, y - 9), (262, y - 2)], False), (3, 3, 3), rgb("c48d5e"))
    c.fill(smooth([(28, 182, 1), (272, 182, 1), (278, 204, 1), (22, 204, 1)]), rgb("845a3e"))
    c.stroke([(30, 184), (270, 184)], (4, 4), rgb("d8a26c"))
    c.stroke(smooth([(292, 252), (292, 60), (290, 20), (262, 10), (244, 28)], False), (9, 9, 8, 7, 6), iron)
    c.fill(smooth([(232, 34), (256, 34), (262, 72), (226, 72)]), BRASS_DARK)
    c.fill(smooth([(236, 40), (252, 40), (257, 68), (231, 68)]), rgb("ffe3a0"))
    return c


def candle():
    """Those who were here before. A few stand together."""
    c = Canvas(256, 160)
    chance = Chance(11)
    for x in (40, 72, 102, 138, 166, 200, 224):
        high, wide = chance(30, 92), chance(16, 26)
        top = 156 - high
        c.fill(smooth([(x - wide / 2, 158, 1), (x - wide / 2, top + 6), (x - wide / 4, top - 2), (x + wide / 4, top + 1), (x + wide / 2, top + 7), (x + wide / 2, 158, 1)]), lambda y, top=top: mix(WAX, WAX_DARK, clamp((y - top) / 70)))
        c.stroke(smooth([(x + wide / 2 - 1, top + 8), (x + wide / 2 + 2, top + 22), (x + wide / 2 - 1, top + 34)], False), (4, 6, 2), WAX)
        c.stroke([(x, top), (x + 1, top - 9)], (3, 2), INK)
    c.fill(smooth([(18, 158, 1), (60, 150), (128, 147), (204, 151), (240, 158, 1)]), WAX_DARK)
    return c


def flame():
    c = Canvas(512, 128)
    for i, (sway, high) in enumerate(((0, 1.0), (6, 0.92), (-2, 1.08), (-7, 0.95))):
        x = 64 + i * 128
        c.glow(x, 74, 58, rgb("ff8a30"), 0.35)
        def drop(k, x=x, sway=sway, high=high): return smooth([(x - 15 * k, 92), (x - 17 * k, 74), (x - 6 * k + sway * 0.4, 92 - 42 * k * high), (x + sway, 92 - 74 * k * high, 1), (x + 9 * k + sway * 0.4, 92 - 38 * k * high), (x + 17 * k, 74), (x + 14 * k, 92), (x, 98)])      # noqa: E301,E704
        c.fill(drop(1.0), rgb("ff9a3c"))
        c.fill(drop(0.68), rgb("ffd070"))
        c.fill(drop(0.36), rgb("fff6d8"))
    return c


def slash():
    """The light behind the snuffer: a crescent that opens and thins out. Four pictures."""
    c = Canvas(1024, 256)
    for i, (a, b, wide) in enumerate(((0.0, 0.55, 34), (0.1, 0.95, 42), (0.45, 1.0, 24), (0.75, 1.0, 10))):
        x = i * 256
        outer = smooth([(x + 40, 18), (x + 150, 34), (x + 222, 92), (x + 236, 132), (x + 214, 184), (x + 140, 230), (x + 44, 240)], False, 12)
        n = len(outer)
        part = outer[int(a * (n - 1)):int(b * (n - 1)) + 1]
        widths = [2 + wide * 4 * (k / (len(part) - 1)) * (1 - k / (len(part) - 1)) for k in range(len(part))]
        c.stroke(part, widths, (190, 214, 255), 0.7)
        c.stroke(part, [w * 0.5 for w in widths], (255, 255, 255))
    return c


def drops():
    c = Canvas(256, 64)
    for i, k in enumerate((1.0, 0.86, 1.1, 0.92)):
        x = 32 + i * 64
        c.fill(smooth([(x - 15 * k, 34), (x - 9, 19), (x, 8, 1), (x + 9, 19), (x + 15 * k, 34), (x + 9, 48), (x - 9, 48)]), rgb("3f9f92"))
        c.fill(oval(x + 4, 31, 5.5, 7), CAP_LIGHT)
    return c


def edge(seed, tall, thick, tone, light, below):
    """Three rows for the rim of the land: what grows on floors, on walls, and what hangs from ceilings."""
    c, chance = Canvas(1024, 768), Chance(seed)

    def rim(y, up):                                        # an uneven band that goes on at its other end
        points = [(x * 64, y + chance(-7, 7)) for x in range(16)]
        line = [(x - 1024, v) for x, v in points[-2:]] + points + [(x + 1024, v) for x, v in points[:3]]
        far = y + (70 if up else -70)
        line = smooth(line, False, 6)
        c.fill([*line, (line[-1][0], far), (line[0][0], far)], tone, lambda row: 0.95 * clamp(1.15 - abs(row - y) / 62))
        c.stroke([(x, v + (3 if up else -3)) for x, v in line], (5, 5), light, 0.8)

    def blades(y, way, many, longest):
        for _ in range(many):
            x, high, bend, wide = chance(0, 1024), chance(0.35, 1) * longest, chance(-22, 22), chance(4, 8)
            color = mix(tone, light, chance(0, 0.8))
            for at in (x - 1024, x, x + 1024):
                if -40 < at < 1064:
                    c.stroke(smooth([(at, y + way * 8), (at + bend * 0.3, y - way * high * 0.55), (at + bend, y - way * high)], False, 5), (wide, wide * 0.7, 1), color)
    blades(64, 1, tall, 60)
    rim(62, True)
    blades(64, 1, tall // 3, 40)
    rim(256 + 62, True)
    blades(256 + 64, 1, thick, 26)
    rim(512 + 190, False)
    blades(512 + 190, -1, below, 60)
    return c


def rock():
    """Worn blocks, light grey: it goes on at all four sides, and the land gives it its colour."""
    c, chance = Canvas(512, 512), Chance(3)
    c.fill([(0, 0), (512, 0), (512, 512), (0, 512)], (198, 198, 198))
    for row in range(8):
        x = (row % 2) * 40
        while x < 512 + (row % 2) * 40:
            wide = min(int(chance(62, 128)), 512 + (row % 2) * 40 - x)
            if 512 + (row % 2) * 40 - x - wide < 50:
                wide = 512 + (row % 2) * 40 - x
            tone, y = int(chance(178, 236)), row * 64
            for at in (x, x - 512):
                c.fill(smooth([(at + 4, y + 9), (at + 10, y + 4), (at + wide - 10, y + 5), (at + wide - 4, y + 10), (at + wide - 5, y + 54), (at + wide - 11, y + 60), (at + 10, y + 59), (at + 4, y + 54)], steps=4), (tone, tone, tone))
                c.stroke([(at + 12, y + 7), (at + wide - 12, y + 8)], (3, 3), (250, 250, 250), 0.5)
            x += wide
    return c


def spikes():
    """Thorns, a metre high, that go on at both sides."""
    c, chance = Canvas(512, 256), Chance(9)
    for _ in range(30):
        x, high, bend, wide = chance(0, 512), chance(110, 236), chance(-34, 34), chance(18, 30)
        tone = mix(rgb("2c3448"), rgb("8d9cba"), chance())
        for at in (x - 512, x, x + 512):
            line = smooth([(at, 262), (at + bend * 0.2, 256 - high * 0.5), (at + bend, 256 - high)], False)
            c.stroke(line, (wide, wide * 0.5, 1), tone)
            c.stroke([(a + wide * 0.18, b) for a, b in line], (wide * 0.2, 2, 1), rgb("d8e2f4"), 0.7)
    return c


def ferns():
    """In front of everybody, dark and close to the eye."""
    c, chance = Canvas(1024, 384), Chance(21)
    for _ in range(26):
        x, high, bend = chance(40, 984), chance(130, 350), chance(-120, 120)
        line = smooth([(x, 392), (x + bend * 0.15, 384 - high * 0.55), (x + bend, 384 - high)], False, 9)
        c.stroke(line, (13, 7, 2) if len(line) == 3 else (12, 2), (22, 26, 36))
        for k in range(4, len(line) - 1):
            px, py = line[k]
            reach = (1 - k / len(line)) * 54 + 8
            for side in (-1, 1):
                c.stroke(smooth([(px, py), (px + side * reach * 0.6, py - reach * 0.1), (px + side * reach, py + reach * 0.35)], False, 4), (7, 1), (22, 26, 36))
    return c


def chain():
    c = Canvas(64, 1024)
    for y in range(0, 1024, 32):
        flat = y // 32 % 2
        if flat:
            c.stroke([(32, y - 4), (32, y + 34)], (6, 6), (120, 120, 120))
        else:
            ring = oval(32, y + 16, 9, 17)
            c.stroke(ring + [ring[0]], (5, 5), (150, 150, 150))
    return c


def slab():
    """What hangs on chains and goes to and fro: four blocks held by iron."""
    c, chance = Canvas(384, 64), Chance(17)
    for i in range(4):
        x, tone = 4 + i * 94, mix(STONE, STONE_LIGHT, chance(0.1, 0.45))
        c.fill(smooth([(x + 2, 8), (x + 8, 4), (x + 86, 5), (x + 92, 9), (x + 90, 46), (x + 78, 56), (x + 14, 58), (x + 4, 48)], steps=4), lambda y, tone=tone: mix(tone, STONE_DARK, y / 90))
        c.stroke([(x + 8, 8), (x + 86, 9)], (4, 4), STONE_LIGHT, 0.8)
    c.stroke([(2, 32), (382, 32)], (9, 9), STONE_DARK)
    for x in (26, 358):
        c.fill(oval(x, 32, 10), BRASS)
    return c


def beam():
    """Light that falls through a window: soft at its sides, and it gets weaker."""
    c = Canvas(256, 512)
    for y in range(512):
        left = 1 - y / 512
        row = c.rows[y]
        for x in range(256):
            across = 1 - abs(x - 127.5) / (60 + y * 0.13)
            if across > 0:
                v = min(1.0, across * 1.6) * left * min(1.0, y / 110)
                row[x * 4:x * 4 + 4] = bytes((255, 255, 255, int(v * 200)))
    return c


def halo():
    c = Canvas(256, 256)
    c.glow(128, 128, 126, (255, 255, 255), 0.9)
    return c


def gift(shape):
    """What he can do from now on, in a drop of glass."""
    c = Canvas(192, 192)
    c.glow(96, 96, 92, rgb("ffd890"), 0.5)
    ring = oval(96, 96, 52)
    c.fill(ring, rgb("1b2440"))
    c.stroke(ring + [ring[0]], (7, 7), BRASS)
    light = rgb("fff2cc")
    if shape == "draught":
        for y, a, b in ((78, 62, 122), (97, 70, 134), (116, 60, 116)):
            c.stroke(smooth([(a, y), ((a + b) / 2, y - 5), (b - 6, y + 1), (b, y - 8)], False), (2, 8, 8, 3), light)
    elif shape == "hooks":
        for x in (80, 112):
            c.stroke(smooth([(x, 64), (x + 2, 96), (x - 6, 120), (x - 20, 112)], False), (8, 8, 7, 2), light)
    elif shape == "updraught":
        for y in (112, 88):
            c.stroke([(70, y + 6), (96, y - 18), (122, y + 6)], (8, 11, 8), light)
    else:                                                  # a piece of wax: one more life
        c.fill(smooth([(78, 124), (74, 92), (84, 74), (96, 68), (108, 74), (118, 92), (114, 124)]), WAX)
        c.fill(smooth([(96, 74), (103, 58), (96, 40, 1), (89, 58)]), rgb("ffb45c"))
    return c


def gate():
    c = Canvas(128, 512)
    iron, light = rgb("56637f"), rgb("a9b8d2")
    for x in (20, 50, 78, 108):
        c.stroke([(x, 26), (x, 508)], (13, 13), iron)
        c.stroke([(x + 3, 30), (x + 3, 504)], (2.5, 2.5), light, 0.8)
        c.fill([(x - 9, 28), (x, 2), (x + 9, 28)], iron)
    for y in (90, 270, 450):
        c.stroke([(4, y), (124, y)], (15, 15), iron)
        c.stroke([(4, y - 4), (124, y - 4)], (2.5, 2.5), light, 0.8)
    return c


def lever():
    c = Canvas(256, 128)
    for i, tip in enumerate((-34, 34)):
        x = 64 + i * 128
        c.stroke([(x, 108), (x + tip, 34)], (9, 7), BRASS_DARK)
        c.fill(oval(x + tip, 30, 12), BRASS)
        c.fill(smooth([(x - 34, 126, 1), (x - 26, 104), (x + 26, 104), (x + 34, 126, 1)]), rgb("2a3146"))
    return c


ALL = {"arcade": arcade, "pillar": pillar, "bell": bell, "bench": bench, "candles": candle, "flame@4x1": flame, "slash@4x1": slash, "drop@4x1": drops, "rock": rock, "spikes": spikes, "ferns": ferns,
       "chain": chain, "slab": slab, "beam": beam, "halo": halo, "gate": gate, "lever@2x1": lever,
       "gift_draught": lambda: gift("draught"), "gift_hooks": lambda: gift("hooks"), "gift_updraught": lambda: gift("updraught"), "gift_wax": lambda: gift("wax"),
       "edge_nave": lambda: edge(1, 260, 90, rgb("33485a"), rgb("8fc0c4"), 90), "edge_crypt": lambda: edge(2, 120, 60, rgb("3a3f4e"), rgb("9a9fb4"), 150),
       "edge_cistern": lambda: edge(3, 330, 160, rgb("27504c"), rgb("7fd0a8"), 230), "edge_tower": lambda: edge(4, 90, 40, rgb("51404e"), rgb("d8a88c"), 70)}
