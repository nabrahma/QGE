"""The booth and the desk: the window, the passport that opens, the stamping machine and what it leaves on the paper."""
import math

import numpy as np

from pixels import *
from weather import cloud

PW, PH = 88, 112                                            # one page of a passport


def grain(w, h, seed):
    return (noise(w, h, 7, seed) - 0.5) * 0.3 + (noise(w, h, 2, seed + 1) - 0.5) * 0.18


def rivet(a, x, y):
    a.put(a.rect(x, y, 3, 3), INK)
    a.put(a.rect(x, y, 2, 2), IRON[5])
    a.put(a.rect(x + 1, y + 1, 1, 1), IRON[3])


def booth():
    """Behind the glass: a wall with heights on it, for clouds are measured by how high they float."""
    w, h = 176, 172
    a = Art(w, h)
    lamp = np.clip(1 - np.hypot((a.x - 88) / 105, (a.y - 34) / 120), 0, 1)
    a.tone(a.rect(0, 0, w, h), row("17151f 25222e 38323e 524752 6f5f61 8f7b70"), 0.08 + lamp * 0.8 + grain(w, h, 11) * 0.5)
    for i, y in enumerate(range(26, 150, 9)):
        long = i % 3 == 0
        a.put(a.rect(12, y, 22 if long else 9, 1) | a.rect(w - 34 if long else w - 21, y, 22 if long else 9, 1), rgb("b8a28c") if long else rgb("7c6a68"))
        if long:
            a.put(a.rect(34, y, w - 68, 1) & (a.x % 4 < 2), rgb("5f5259"))
            a.text(14, y - 7, f"{4 - i // 3} KM", rgb("d6c198"))
    a.save("booth")

    # its frame, with a hole where the glass is; the desk's edge is part of it
    w, h = 176, 172
    f = Art(w, h)
    hole = f.round(10, 10, 156, 138, 6)
    m = f.rect(0, 0, w, h) & ~hole
    f.tone(m, IRON, 0.42 + grain(w, h, 21) - (f.y / h) * 0.16 + (f.y < 2) * 0.2 + (f.x < 2) * 0.1)
    rim = f.round(7, 7, 162, 144, 8) & ~hole
    f.tone(rim, IRON, np.where(f.y < 10, 0.22, np.where(f.y > 147, 0.78, np.where(f.x < 11, 0.3, 0.55))))
    f.put(f.round(6, 6, 164, 146, 9) & ~f.round(7, 7, 162, 144, 8), INK)
    for x in (2, w - 6):
        for y in (3, 80, h - 7):
            rivet(f, x, y)
    # the sill, worn bright in the middle, and the slot that papers come through
    f.tone(f.rect(0, 151, w, 21), IRON, 0.62 - (f.y - 151) / 21 * 0.4 + grain(w, h, 31) + np.exp(-((f.x - 100) / 40) ** 2) * 0.12)
    f.put(f.rect(0, 151, w, 1), IRON[6])
    f.put(f.rect(0, 150, w, 1), INK)
    f.put(f.round(48, 157, 82, 8, 3), INK)
    f.put(f.rect(52, 165, 74, 1), IRON[5])
    f.put(f.rect(w - 1, 0, 1, h), INK)
    f.save("frame")
    # glass: two slanted shines
    g = Art(156, 138)
    for x0, wide in ((96, 14), (116, 4)):
        g.put((g.x + g.y * 0.55 > x0) & (g.x + g.y * 0.55 < x0 + wide) & g.rect(0, 0, 156, 138), rgb("d8cbbd"), 20)
    g.put(g.rect(0, 0, 156, 2) | g.rect(0, 0, 2, 138), INK, 110)
    g.save("glass")
    s = Art(156, 138)
    y = s.y % 9
    s.tone(s.rect(0, 0, 156, 138), IRON, np.select([y == 0, y == 1, y < 6, y < 8], [0.86, 0.66, 0.5, 0.34], 0.08) + grain(156, 138, 41) * 0.7)
    s.put(s.rect(0, 130, 156, 8), INK)
    s.tone(s.rect(0, 131, 156, 6), BRASS, 0.75 - (s.y - 131) / 8)
    s.tone(s.rect(66, 126, 24, 7), IRON, 0.8 - (s.y - 126) / 9)
    plate = s.round(26, 52, 104, 30, 3)
    s.put(s.round(25, 51, 106, 32, 4), INK)
    s.tone(plate, PAPER, 0.7 + grain(156, 138, 43))
    s.text(("middle", 78), 57, "BACK SOON", rgb("4a2025"), big=True)
    s.text(("middle", 78), 70, "WIND IS NOT A REASON", rgb("74332d"))
    s.save("shutter")


def desk():
    w, h = 304, 168
    a = Art(w, h)
    light = np.clip(1 - np.hypot((a.x - 146) / 230, (a.y - 74) / 130), 0, 1)
    a.tone(a.rect(0, 0, w, h), FELT, 0.12 + light * 0.95 + grain(w, h, 51) * 0.8)
    a.put(specks(w, h, 0.012, 53), FELT[1])
    a.put(specks(w, h, 0.004, 54), rgb("7d7379"))
    ring = np.hypot(a.x - 266, a.y - 128)
    a.put((ring > 13) & (ring < 15) & (noise(w, h, 4, 55) > 0.35), FELT[1])
    r = np.random.default_rng(56)
    for _ in range(16):                                     # scratches
        x, y, turn, long = r.uniform(10, 290), r.uniform(30, 160), r.uniform(-0.4, 0.4), r.uniform(5, 20)
        a.put(a.limb(x, y, x + math.cos(turn) * long, y + math.sin(turn) * long, 0.55) & (a.bayer < 0.6), FELT[4])
    # the rail that the machine runs on
    a.put(a.rect(0, 3, w, 14), INK)
    a.tone(a.rect(0, 4, w, 11), IRON, np.select([a.y == 4, a.y < 7, a.y < 12], [0.95, 0.7, 0.24], 0.5) + grain(w, h, 57) * 0.5)
    for x in range(0, w, 6):
        a.put(a.rect(x, 8, 3, 3), INK)
        a.put(a.rect(x, 8, 3, 1), IRON[1])
    for x in range(20, w, 66):
        rivet(a, x, 13)
    a.tint(a.rect(0, 17, w, 6), INK, 0.55 - (a.y - 17) * 0.09)
    a.put(a.rect(0, 0, 1, h), INK)
    a.save("desk")

    # what a child has sent
    n = Art(58, 66)
    p = n.shape((3, 5), (52, 1), (56, 57), (7, 63))
    n.tone(p, PAPER, 0.84 + grain(58, 66, 61) * 0.7)
    n.put(n.shape((3, 5), (52, 1), (52, 2), (3, 6)), PAPER[5])
    red, blue, brown, yellow = rgb("b8493f"), rgb("4a7fae"), rgb("6d4a38"), rgb("dca53a")
    n.put(n.limb(12, 47, 48, 44, 0.7), brown)
    for (q, c) in ((((18, 46), (18, 34)), red), (((18, 34), (30, 33)), red), (((30, 33), (30, 45)), red), (((16, 35), (24, 26)), brown), (((24, 26), (32, 33)), brown)):
        n.put(n.limb(*q[0], *q[1], 0.8), c)
    n.put(n.rect(22, 39, 4, 7), brown)
    sun = np.hypot(n.x - 14, n.y - 17)
    n.put((sun < 5) & (n.bayer < 0.7), yellow)
    n.put(n.oval(38, 18, 9, 4.6) & ~n.oval(38, 18, 7.6, 3.3), blue)
    for i in range(5):
        n.put(n.limb(31 + i * 3.6, 25, 30 + i * 3.6, 29, 0.6), blue)
    n.text(11, 51, "PLEASE RAIN", rgb("4a4a6a"))
    n.put(n.rect(25, 0, 12, 5), rgb("cbb58d"), 200)
    n.outline(rgb("2b2229"))
    n.save("letter")

    # the counter: its numbers are pictures of their own, for they turn
    c = Art(52, 34)
    c.put(c.round(0, 0, 52, 34, 4), INK)
    c.tone(c.round(1, 1, 50, 31, 3), BRASS, 0.78 - c.y / 34 * 0.55 + grain(52, 34, 71) * 0.8)
    c.put(c.rect(4, 4, 44, 16), INK)
    c.text(("middle", 26), 23, "DAYS DRY", rgb("2e1d1c"))
    rivet(c, 2, 27), rivet(c, 47, 27)
    c.save("counter")
    out = []
    for d in range(10):
        k = Art(13, 14)
        k.tone(k.rect(0, 0, 13, 14), PAPER, 0.92 - np.abs(k.y - 6) / 14 * 0.7)
        k.text(("middle", 6), 3, str(d), INK, big=True)
        k.put(k.rect(0, 7, 13, 1), PAPER[1])
        k.put(k.rect(12, 0, 1, 14), INK)
        out.append(k)
    sheet("digits", out)

    # a plant that nobody could water
    out = []
    for k in range(6):
        g = k / 5
        p = Art(40, 56)
        pot = p.shape((10, 38), (30, 38), (27, 53), (13, 53))
        for i, (tx, ty) in enumerate(((-11, -18), (9, -22), (-3, -30), (14, -10), (-13, -6))):
            droop = (1 - g) * 11
            x2, y2 = 20 + tx * (0.75 + 0.25 * g), 36 + ty * (0.6 + 0.4 * g) + droop * (abs(tx) / 13)
            stem = rgb("6d5040") if g < 0.4 else GREEN[2]
            p.put(p.limb(20, 38, 20 + tx * 0.35, 36 + ty * 0.7, 0.9), stem)
            p.put(p.limb(20 + tx * 0.35, 36 + ty * 0.7, x2, y2, 0.8), stem)
            leaf = p.oval(x2, y2, 2 + 3 * g, 1.4 + 2 * g)
            p.tone(leaf, GREEN[1:] if g > 0.3 else row("4a3733 6d5040 937a64"), 0.8 - (p.y - y2) / 8)
            if g >= 0.8 and i < 3:
                for dx, dy in ((0, 0), (2, 0), (-2, 0), (0, 2), (0, -2)):
                    p.put(p.oval(x2 + dx, y2 - 2 + dy, 1.6 * (g - 0.3)), rgb("e87a8a") if dx or dy else rgb("f8e6a4"))
        p.tone(pot, row("4a2025 74332d a35340 cc7f5b"), 0.95 - (p.x - 10) / 22 * 0.8)
        p.tone(p.rect(8, 36, 24, 5), row("4a2025 74332d a35340 cc7f5b e0a07c"), 1 - (p.x - 8) / 26)
        p.outline(INK)
        out.append(p)
    sheet("plant", out)

    lamp = Art(120, 120)                                    # light, to be laid over things: nothing but alpha
    d = np.hypot(lamp.x - 59.5, lamp.y - 59.5) / 60
    lamp.px[..., :3] = 255
    lamp.px[..., 3] = (np.clip(1 - d, 0, 1) ** 1.7 * 255).astype(np.uint8)
    lamp.save("glow")
    dark = Art(240, 135)
    d = np.hypot((dark.x - 119.5) / 150, (dark.y - 67) / 88)
    steps = np.clip((d - 0.62) / 0.6, 0, 1) * 7
    base = steps.astype(int) + ((steps - steps.astype(int)) > dark.bayer)
    dark.px[..., :3] = rgb("120c18")
    dark.px[..., 3] = (base * 23).astype(np.uint8)
    dark.save("corners")


def page(seed, light=0.88):
    a = Art(PW, PH)
    a.tone(a.round(0, 0, PW, PH, 4), PAPER, light + grain(PW, PH, seed) * 0.45 - np.clip((np.hypot(a.x - 44, a.y - 56) - 46) / 60, 0, 1) * 0.4)
    return a


def left_page():
    a = page(101)
    a.tint(a.rect(80, 0, 8, PH), rgb("7f6a58"), (np.clip(a.x - 80, 0, 8) / 8) ** 2 * 0.55)
    navy, grey = rgb("26406a"), rgb("7a6a68")
    a.put(a.rect(5, 5, 78, 11), navy)
    a.text(("middle", 44), 7, "THE OPEN SEA", rgb("f1e6c6"), big=True)
    # the photograph
    a.put(a.rect(5, 20, 42, 39), rgb("4a4a5a"))
    a.tone(a.rect(6, 21, 40, 37), row("b8b8b0 cfd0c4 e2e2d2"), 0.8 - a.y / 160)
    face = cloud(40, 30, 35, 0.2, floor=26)
    for x in (-5, 4):
        face.put(face.oval(20 + x, 17, 2.4, 3), rgb("f4f8f4"))
        face.put(face.rect(20 + x - 1, 16, 2, 3), INK)
    face.put(face.rect(18, 22, 4, 1), INK)
    a.paste(face, 6, 27)
    a.put(a.rect(50, 20, 33, 39), rgb("d8c6a0"))
    a.text(53, 23, "KIND", grey)
    a.text(53, 30, "CLOUD", INK)
    a.text(53, 40, "HOLDS", grey)
    a.text(53, 47, "40 TONS", INK)
    y = 64
    for name, says in (("NAME", "NIMBUS JR."), ("FROM", "THE SEA"), ("REASON", "TO FALL"), ("STAY", "ONE NIGHT")):
        a.text(6, y, name, grey)
        a.text(34, y, says, INK if name != "REASON" else rgb("1f5390"))
        a.put(a.rect(6, y + 7, 76, 1) & (a.x % 2 == 0), rgb("b89e7c"))
        y += 11
    # it has been raining a little on its own passport
    for cx, cy, r in ((70, 100, 6), (62, 104, 3), (12, 55, 4)):
        d = np.hypot(a.x - cx, a.y - cy)
        a.tint(d < r, rgb("6379a0"), 0.16)
        a.tint((d < r) & (d > r - 1.2), rgb("43547a"), 0.28)
    return a


def right_page():
    a = page(103)
    a.tint(a.rect(0, 0, 9, PH), rgb("7f6a58"), (np.clip(8 - a.x, 0, 8) / 8) ** 2 * 0.6)
    for i in range(12):                                     # waves, as money has them
        y = 14 + i * 8 + np.sin(a.x / 6.5 + i * 0.9) * 2.4
        a.tint((np.abs(a.y - y) < 0.7) & a.rect(5, 6, 78, 100), rgb("8fa5c0"), 0.55)
    a.text(("middle", 45), 6, "WEATHER VISA", rgb("7a6a68"))
    frame = a.rect(6, 40, 77, 44) & ~a.rect(7, 41, 75, 42)
    a.put(frame & ((a.x + a.y) % 4 < 2), rgb("a8906f"))
    a.text(("middle", 45), 98, "NOT VALID FOR HAIL", rgb("a8906f"))
    # an old one, from somewhere else
    a.put(a.oval(66, 23, 13, 8) & ~a.oval(66, 23, 12, 7) & (a.bayer < 0.7), rgb("a35340"))
    a.text(("middle", 67), 21, "PERU", rgb("b5705c"))
    return a


def cover():
    a = Art(PW, PH)
    a.tone(a.round(0, 0, PW, PH, 4), row("0f1c38 16335e 1f4677 2f5f96"), 0.5 + grain(PW, PH, 105) - (a.x + a.y) / 420 + (a.x < 2) * 0.2)
    a.put(a.rect(6, 0, 1, PH), rgb("0f1c38"))
    a.put(a.rect(7, 0, 1, PH), rgb("2f5f96"))
    gold = BRASS[4]
    a.text(("middle", 48), 14, "THE", gold)
    a.text(("middle", 48), 22, "OPEN SEA", gold, big=True)
    drop = a.oval(48, 60, 12, 12) | a.shape((48, 34), (58, 55), (38, 55))
    a.put(drop, gold)
    a.put(drop & ~np.roll(drop, 2, 1) & (a.x < 48), BRASS[5])
    for i in range(3):
        y = 58 + i * 5 + np.sin(a.x / 2.6 + i) * 1.4
        a.put(drop & (np.abs(a.y - y) < 0.9) & a.rect(38, 50, 21, 22), rgb("16335e"))
    a.text(("middle", 48), 86, "PASSPORT", gold, big=True)
    a.put(a.rect(1, 1, PW - 2, 1) & a.there(), rgb("5c88b8"))
    return a


OW, OH = PW * 2 + 16, PH + 28                               # the picture of an open one, with room for the page that turns
STEPS = 20


def passport():
    left, right, front = left_page(), right_page(), cover()
    hinge, top = OW // 2, 20
    out = []
    for k in range(STEPS):
        t = k / (STEPS - 1)
        a = Art(OW, OH)
        a.put(a.round(hinge, top + 1, PW + 2, PH + 1, 4), rgb("0f1c38"))
        a.paste(right, hinge, top)
        lean = math.pi * t                                  # of the page at its hinge; its far edge comes later
        bend = math.sin(math.pi * t) * 1.15
        n = 600
        s = (np.arange(n) + 0.5) / n
        angle = np.clip(lean + bend * (0.42 - s) * 1.7, 0, math.pi)
        x = np.cumsum(np.cos(angle)) / n * PW
        z = np.cumsum(np.sin(angle)) / n * PW
        if 0 < t < 1:                                       # its shadow
            reach = x.max() if x.max() > 0 else 0
            far = z.max() * 0.35
            a.tint(a.rect(hinge, top, PW, PH), INK, np.clip(1 - (a.x - hinge - reach) / (far + 1), 0, 1) * 0.42)
        best = np.full(OW, -1.0)
        for i in range(n):
            px = int(math.floor(hinge + x[i]))
            if not 0 <= px < OW or z[i] <= best[px]:
                continue
            best[px] = z[i]
            back = math.cos(angle[i]) < 0
            src = left.px if back else front.px
            col = src[:, min(PW - 1, int((1 - s[i]) * PW))] if back else src[:, min(PW - 1, int(s[i] * PW))]
            grow = 1 + z[i] * 0.0032
            mid = top + PH / 2 - z[i] * 0.10
            for py in range(max(0, int(mid - PH * grow / 2)), min(OH, int(mid + PH * grow / 2) + 1)):
                sy = int((py + 0.5 - mid) / grow + PH / 2)
                if 0 <= sy < PH and col[sy, 3]:
                    c = col[sy, :3].astype(float)
                    dim = 1 - 0.46 * math.sin(angle[i]) ** 2 * (0.75 if back else 1.0)
                    # shade with the pattern, not with more colours: every pixel is one of four steps
                    step = dim * 6
                    step = (math.floor(step) + (step - math.floor(step) > BAYER[py % 4, px % 4])) / 6
                    a.px[py, px] = (*(c * min(1, step)), 255)
        if t == 1:
            a2 = Art(OW, OH)
            a2.put(a2.round(hinge - PW - 2, top + 1, PW * 2 + 4, PH + 1, 4), rgb("0f1c38"))
            a2.paste(a, 0, 0)
            a = a2
        if t == 0:
            a = Art(OW, OH)
            a.put(a.round(hinge, top + 1, PW + 2, PH + 1, 4), rgb("0f1c38"))
            a.paste(front, hinge, top)
        a.outline(INK)
        out.append(a)
    sheet("passport", out, 4)
    shade = Art(OW, OH)
    shade.put(shade.round(hinge - PW, top + 4, PW * 2, PH, 5), INK, 90)
    shade.save("passport_shade")


def machine():
    """Drawn from the front. What moves is a picture of its own: the plate with its rods, the lever, the switch, the needle, the lamp."""
    w, h = 116, 74
    a = Art(w, h)
    hull = a.round(4, 10, 104, 58, 7)
    a.put(a.round(3, 9, 106, 60, 8), INK)
    form = 0.62 - (a.y - 10) / 58 * 0.42 + (a.y < 13) * 0.3 - (a.x > 102) * 0.18 + (a.x < 7) * 0.14
    a.tone(hull, row("16261f 1f3a30 2d5143 43695280 5f8468 86a585".replace("43695280", "436952")), form + grain(w, h, 111) * 0.8)
    worn = (noise(w, h, 5, 113) > 0.77) & (hull & ~a.round(7, 13, 98, 52, 5))
    a.put(worn, IRON[5])
    a.put(worn & (noise(w, h, 2, 114) > 0.6), IRON[6])
    # wheels on the rail
    for x in (18, 86):
        a.put(a.oval(x + 4, 6, 7), INK)
        a.tone(a.oval(x + 4, 6, 6), IRON, 0.85 - (a.y / 14))
        a.put(a.oval(x + 4, 6, 2), INK)
    # the skirt that the rods come out of
    a.put(a.rect(14, 62, 84, 10), INK)
    a.tone(a.rect(15, 63, 82, 7), IRON, np.select([a.y == 63, a.y < 66], [0.85, 0.55], 0.25) + grain(w, h, 115) * 0.6)
    for x in range(21, 96, 12):
        rivet(a, x, 65)
    # a brass plate with what the switch can say
    a.put(a.round(11, 34, 66, 25, 3), INK)
    a.tone(a.round(12, 35, 64, 23, 2), BRASS, 0.86 - (a.y - 35) / 23 * 0.4 + grain(w, h, 117) * 0.7)
    a.text(16, 38, "STAY OUT", rgb("4a1a1c"))
    a.text(("right", 73), 38, "FALL", rgb("16335e"))
    a.put(a.round(16, 47, 56, 7, 3), INK)
    a.put(a.rect(19, 50, 50, 1), IRON[2])
    # the dial's place, the lamp's place
    a.put(a.oval(92, 44, 12.5), INK)
    a.tone(a.oval(92, 44, 11.5), BRASS, 0.9 - (a.y - 32) / 26)
    a.tone(a.oval(92, 44, 9), PAPER, 0.9)
    for i in range(7):
        turn = math.pi * (0.95 + i / 6 * 1.1)
        x, y = 92 + math.cos(turn) * 7.4, 44 + math.sin(turn) * 7.4
        a.put(a.rect(int(x), int(y), 1, 1), rgb("74332d") if i > 1 else rgb("1f5390"))
    # a glass with ink
    a.put(a.round(14, 15, 42, 14, 4), INK)
    a.tone(a.round(15, 16, 40, 12, 3), row("10131f 1c2436 2e3c54"), 0.6 - (a.y - 16) / 20)
    a.text(62, 16, "RAIN", rgb("a8c4a4"))
    a.text(62, 23, "MAKER 3", rgb("7a9a80"))
    a.save("machine")

    ink = []                                                # the ink rocks in its glass
    for k in range(8):
        i = Art(40, 12)
        inside = i.round(0, 0, 40, 12, 3)
        level = 4 + math.sin(2 * math.pi * k / 8) * (i.x - 20) / 20 * 2.6
        wet = inside & (i.y >= level)
        i.tone(wet, BLUE[:5], 0.62 - (i.y - level) / 14)
        i.put(wet & (i.y < level + 1), BLUE[5])
        i.put(i.rect(4, 2, 22, 1) | i.rect(29, 2, 3, 1), rgb("e6fbff"), 170)
        ink.append(i)
    sheet("ink", ink)

    knob = Art(15, 15)
    knob.put(knob.oval(7.5, 7.5, 7.5), INK)
    knob.tone(knob.oval(7.5, 7.5, 6.5), row("4a2025 74332d a83c36 d8604a f0a07c"), 0.95 - (knob.x + knob.y) / 26)
    knob.put(knob.rect(5, 4, 2, 2), rgb("ffe6d0"))
    knob.save("knob")

    out = []
    for k in range(13):
        n = Art(24, 24)
        turn = math.pi * (0.95 + k / 12 * 1.1)
        n.put(n.limb(12, 12, 12 + math.cos(turn) * 7.5, 12 + math.sin(turn) * 7.5, 0.75), rgb("a8322e"))
        n.put(n.oval(12, 12, 2), INK)
        n.put(n.rect(11, 11, 1, 1), BRASS[5])
        out.append(n)
    sheet("needle", out)

    out = []
    for color in ("5a2a26 8a3a30 b05a44", "1f5390 5cb0e2 e6fbff", "6d1a1c d8403a ffb09a"):
        l = Art(13, 13)
        l.put(l.oval(6.5, 6.5, 6.5), INK)
        l.tone(l.oval(6.5, 6.5, 5.5), row(color), 1.05 - (l.x + l.y) / 18)
        l.put(l.rect(4, 3, 2, 2), rgb("fff8ec"))
        out.append(l)
    sheet("lamp", out)

    # the plate: two rods, a block, the rubber under it. It has a blue bottom, from years of this
    p = Art(88, 76)
    for x in (16, 66):
        p.put(p.rect(x - 1, 0, 8, 42), INK)
        p.tone(p.rect(x, 0, 6, 42), IRON, np.select([p.x == x, p.x == x + 1, p.x == x + 2], [0.7, 1, 0.8], 0.36))
    p.put(p.round(2, 34, 84, 41, 4), INK)
    p.tone(p.round(3, 35, 82, 33, 3), IRON, 0.8 - (p.y - 35) / 33 * 0.5 + (p.y == 35) * 0.2 + grain(88, 76, 121) * 0.7)
    p.tone(p.rect(3, 67, 82, 7), BLUE[:4], 0.5 - (p.y - 67) / 12 + grain(88, 76, 123))
    p.put(p.rect(3, 67, 82, 1), INK)
    drop = p.oval(44, 54, 6, 6) | p.shape((44, 40), (49, 51), (39, 51))
    p.put(drop, IRON[1])
    p.put(np.roll(drop, 1, 1) & ~drop, IRON[6])
    rivet(p, 8, 50), rivet(p, 77, 50)
    p.save("plate")
    s = Art(96, 40)
    s.put(s.round(0, 0, 96, 40, 6), INK, 120)
    s.save("plate_shade")

    # the lever, an umbrella's handle: the pictures are its turn, from up to down
    out = []
    for k in range(12):
        t = Art(72, 104)
        turn = math.radians(-52 + k / 11 * 104)
        ox, oy = 12, 52
        def at(along, side):
            return ox + math.cos(turn) * along - math.sin(turn) * side, oy + math.sin(turn) * along + math.cos(turn) * side
        body = t.limb(*at(0, 0), *at(34, 0), 2.6)
        t.tone(body, IRON, 0.8 - (t.y - oy - math.tan(turn) * (t.x - ox)) / 9)
        wood = np.zeros((104, 72), bool)
        points = [at(30, 0), at(43, 0)] + [at(43 + 8 * math.sin(a0), 8 - 8 * math.cos(a0)) for a0 in np.linspace(0.3, math.pi * 1.15, 9)]
        for (p1, p2) in zip(points, points[1:]):
            wood |= t.limb(*p1, *p2, 3.4)
        t.tone(wood, row("4a2025 7a4028 a8623a d08a50 ecb880"), 0.72 - (t.y - points[1][1]) / 30 + (noise(72, 104, 3, 125) - 0.5) * 0.3)
        ring = t.limb(*at(28, 0), *at(31, 0), 3.8)
        t.tone(ring, BRASS, 0.8 - (t.y - at(29, 0)[1]) / 12)
        t.put(t.oval(ox, oy, 8), INK)
        t.tone(t.oval(ox, oy, 7), IRON, 0.85 - (t.y - oy + 7) / 18)
        t.put(t.oval(ox, oy, 2.4), INK)
        t.outline(INK)
        out.append(t)
    sheet("lever", out, 6)


def prints():
    """What the rubber leaves. No print is even: the ink is thin where the paper is low."""
    def one(name, big, color, dark, mark):
        a = Art(80, 40)
        edge = a.round(1, 1, 78, 38, 4) & ~a.round(3, 3, 74, 34, 3)
        a.put(edge, color)
        for shift in (0, 1):
            a.text(("middle", 49 + shift), 5, big[0], color, big=True, scale=(1, 2), gap=2)
            a.text(("middle", 49 + shift), 21, big[1], color, big=True, scale=(1, 2), gap=2)
        if mark == "drop":
            d = a.oval(16, 24, 7, 7) | a.shape((16, 7), (22.5, 21), (9.5, 21))
            a.put(d, color)
            a.put(a.oval(14, 25, 2, 3), (0, 0, 0), 0)
        elif mark == "sun":
            a.put(a.oval(16, 20, 5.5), color)
            for i in range(8):
                c, s = math.cos(i * math.pi / 4), math.sin(i * math.pi / 4)
                a.put(a.limb(16 + c * 8, 20 + s * 8, 16 + c * 10, 20 + s * 10, 0.7), color)
        m = a.there()
        thin = noise(80, 40, 6, 131)
        a.put(m & (thin > 0.5) & specks(80, 40, 0.35, 133), dark)
        a.put(m & (thin < 0.2) & specks(80, 40, 0.3, 135), (0, 0, 0), 0)
        a.put(m & specks(80, 40, 0.02, 137), (0, 0, 0), 0)
        a.put(~m & (noise(80, 40, 5, 139) > 0.6) & specks(80, 40, 0.012, 141) & a.round(1, 1, 78, 38, 4), color)
        a.save(name)
    one("print_fall", ("LET IT", "FALL"), rgb("1f5fae"), rgb("16335e"), "drop")
    one("print_stay", ("STAY", "OUT"), rgb("b03a30"), rgb("74201f"), "sun")


def words():
    """The name of the game, as large rubber letters."""
    a = Art(300, 74)
    c = rgb("e6f2f4")
    a.text(("middle", 150), 6, "WEATHER", c, big=True, scale=(4, 4), gap=1)
    a.text(("middle", 150), 42, "PERMITTING", c, big=True, scale=(4, 4), gap=1)
    thick = a.there()
    for dx, dy in ((1, 0), (2, 0), (0, 1), (1, 1), (2, 1)):
        thick |= np.roll(a.there(), (dy, dx), (0, 1))
    a.put(thick, c)
    m = a.there()
    a.put(m & specks(300, 74, 0.02, 151), (0, 0, 0), 0)
    a.put(m & (noise(300, 74, 5, 153) < 0.13) & specks(300, 74, 0.5, 155), (0, 0, 0), 0)
    a.save("title")
    b = Art(300, 74)
    b.px = a.px.copy()
    b.px[..., :3] = rgb("0e1424")
    b.save("title_dark")

    n = Art(40, 20)
    n.put(n.round(1, 1, 32, 15, 4) | n.shape((28, 6), (39, 12), (28, 13)), PAPER[5])
    n.text(("middle", 17), 5, "NEXT!", rgb("a8322e"), big=True, gap=0)
    n.outline(INK)
    n.save("next")
    f = Art(60, 110)
    pts = [(34, 0), (22, 26), (31, 29), (17, 58), (28, 60), (14, 108)]
    for (x1, y1), (x2, y2) in zip(pts, pts[1:]):
        f.put(f.limb(x1, y1, x2, y2, 2.4, 1.6), rgb("e6fbff"))
    f.put(f.limb(22, 40, 44, 62, 1.4, 0.6) | f.limb(44, 62, 50, 78, 0.8, 0.5), rgb("e6fbff"))
    f.outline(rgb("5cb0e2"))
    f.save("bolt")


def main():
    booth()
    desk()
    passport()
    machine()
    prints()
    words()


if __name__ == "__main__":
    main()
