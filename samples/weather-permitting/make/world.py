"""The strip at the top: the queue, the wall, and the valley that has been without rain for 212 days."""
import numpy as np

from pixels import *

W, H, UP = 480, 162, 64                                     # UP: how much of it is sky above the picture, for when the camera looks up
TOWN = 200                                                  # where the valley begins
GROUND = UP + 74


def sky():
    a = Art(W, H)
    v = a.y / H
    haze = noise(W, H, 40, 3) * 0.16 - 0.08 + (noise(W, H, 12, 4) - 0.5) * 0.05
    a.tone(a.rect(0, 0, W, H), row("5d4a4c 7b6358 9d8064 c0a075 dcc08d ebd7a8"), v * 1.15 + haze)
    sun = a.oval(392, UP + 26, 13)
    a.put(sun, rgb("f6e8c0"))
    glow = np.hypot(a.x - 392, a.y - UP - 26)
    a.tone(~sun & (glow < 26), row("dcc08d ebd7a8 f3e3b8"), 1 - (glow - 13) / 13 + 0.1)
    a.save("sky_dry")

    a = Art(W, H)
    folds = noise(W, H, 34, 8) * 0.5 + noise(W, H, 13, 9) * 0.3 + noise(W, H, 6, 10) * 0.12
    bands = np.sin(a.y / 9 + folds * 7) * 0.07
    a.tone(a.rect(0, 0, W, H), row("161c30 1f2a45 2d3d5e 41567a 5d7698 86a0b8"), v * 0.82 + folds * 0.45 - 0.12 + bands)
    # no weather without a visa: the rain ends at the wall
    a.px[a.x < 186, 3] = 0
    a.save("sky_rain")


def hills(a, g):
    x = a.x
    for k, (base, high, cell, dry, wet) in enumerate(((52, 22, 46, "a98d70 b99c7b c7aa86", "43606f 4d6d78 5a7c80"), (62, 15, 30, "8d7260 9c806a aa8e73", "2f5a57 3b6b5b 4a7d5f"))):
        top = UP + base - noise(W, 1, cell, 20 + k)[0] * high
        m = a.y >= top[None, :]
        shade = (a.y - top) / 26 + (noise(W, H, 5, 30 + k) - 0.5) * 0.5
        a.tone(m, row(dry), 1 - shade)
        b = Art(W, H)
        b.tone(m, row(wet), 1 - shade)
        turned = m & (noise(W, H, 7, 40 + k) * 0.6 + a.bayer * 0.4 < g)
        a.px[turned] = b.px[turned]


def house(a, x, w, high, roof, seed, g):
    ground = GROUND + 6
    top = ground - high
    wall = a.rect(x, top, w, high)
    grain = noise(W, H, 3, seed) * 0.35
    a.tone(wall, row("5d4640 7e6453 a08468 c0a481"), 0.75 - (a.x - x) / w * 0.45 + grain - 0.15)
    a.put(a.rect(x + w - 1, top, 1, high), rgb("4a3734"))
    r = a.shape((x - 3, top + 1), (x + w + 3, top + 1), (x + w - 3, top - roof), (x + 4, top - roof))
    a.tone(r, row("3a2329 5f3033 8a4a3d ab6a4c"), 0.8 - (a.y - top + roof) / roof * 0.35 - (a.x - x) / w * 0.3)
    a.put(r & ((a.y - top) % 3 == 0), rgb("4a2a2e"))
    if seed % 2:
        a.tone(a.rect(x + w - 9, top - roof - 5, 4, 8), row("4a3734 7e6453"), 0.6)
        a.put(a.rect(x + w - 10, top - roof - 6, 6, 1), rgb("3a2329"))
    lit = rgb("f8d98a") if g > 0.4 else rgb("2f2430")
    for wx in range(x + 4, x + w - 5, 9):
        a.put(a.rect(wx - 1, top + 5, 6, 7), rgb("3a2829"))
        a.put(a.rect(wx, top + 6, 4, 5), lit)
        a.put(a.rect(wx + 2, top + 6, 1, 5), rgb("3a2829"))
        a.put(a.rect(wx - 1, top + 12, 6, 1), rgb("8f7360"))
        if g > 0.75:
            for i in range(-1, 5):
                a.put(a.rect(wx + i, top + 11 - (i % 2), 1, 1), rgb(("d8504a", "f2c14e", "93c353")[i % 3]))
    d = x + w // 2 + 2
    a.put(a.rect(d, ground - 11, 6, 11), rgb("2b1c22"))
    a.put(a.rect(d + 1, ground - 10, 4, 10), rgb("5b3a34"))


def tree(a, x, ground, g):
    wood = row("2b1f24 4a3733 6f5447")
    for (x1, y1, x2, y2, r1, r2) in ((0, 0, 1, -16, 2.6, 1.8), (1, -14, -8, -25, 1.6, 0.7), (1, -16, 9, -28, 1.5, 0.6), (0, -11, 7, -17, 1.0, 0.5), (-4, -20, -3, -30, 0.8, 0.5), (5, -23, 13, -25, 0.8, 0.4), (-1, -9, -7, -13, 0.8, 0.4)):
        m = a.limb(x + x1, ground + y1, x + x2, ground + y2, r1, r2)
        a.tone(m, wood, 0.7 - (a.x - x) / 9 * 0.4)
    if g > 0.25:
        part = min(1, (g - 0.25) / 0.65)
        for i, (cx, cy, r) in enumerate(((-7, -26, 7), (2, -31, 8), (10, -27, 7), (-1, -23, 7), (6, -20, 5), (-10, -19, 4))):
            m = a.oval(x + cx, ground + cy, r * part, r * part * 0.85)
            a.tone(m, GREEN, 0.62 - (a.y - ground - cy) / r * 0.26 - (a.x - x - cx) / r * 0.14 + (noise(W, H, 3, 60 + i) - 0.5) * 0.5)


def town(g):
    """g: 0 is dust, 1 is a week of rain."""
    a = Art(W, H)
    hills(a, g)
    r = np.random.default_rng(5)
    house(a, 318, 30, 26, 12, 71, g)
    house(a, 352, 22, 19, 10, 72, g)
    house(a, 288, 24, 21, 11, 73, g)
    # the ground: dust with cracks, then grass
    line = GROUND + (np.sin(np.arange(W) / 17) * 1.6 + np.sin(np.arange(W) / 5.3) * 0.6)
    m = a.y >= line[None, :]
    deep = (a.y - line) / (H - GROUND)
    a.tone(m, row("5d443d 7e6250 a5876a c4a780 d9c096"), 0.86 - deep * 0.62 + (noise(W, H, 6, 12) - 0.5) * 0.4)
    # dried mud breaks into plates: a pixel that is as far from one middle as from the next one is a crack. Seen from the side they are flat
    mids = np.random.default_rng(13).random((120, 2)) * (W - TOWN, H - GROUND + 8) + (TOWN, GROUND - 4)
    far = np.sort(np.hypot((a.x[..., None] - mids[:, 0]) / 1.9, a.y[..., None] - mids[:, 1]), -1)
    cracks = far[..., 1] - far[..., 0] < 0.55
    a.put(m & cracks & (deep > 0.1), rgb("5a4038"))
    a.put(m & np.roll(cracks, 1, 0) & ~cracks & (deep > 0.14), rgb("e0c89e"))
    wet = Art(W, H)
    wet.tone(m, row("1f2b2b 21493a 2f6440 4a8a48 7fb552"), 0.9 - deep * 0.72 + (noise(W, H, 5, 12) - 0.5) * 0.45)
    turned = m & (noise(W, H, 6, 14) * 0.55 + a.bayer * 0.45 < g * 1.12)
    a.px[turned] = wet.px[turned]
    tree(a, 446, GROUND + 5, g)
    # the well
    wx = 268
    a.tone(a.rect(wx, GROUND - 2, 18, 11), row("4a4048 6d6066 948488 b8a8a4"), 0.85 - (a.x - wx) / 18 * 0.6 + (noise(W, H, 3, 15) - 0.5) * 0.4)
    a.put(a.rect(wx - 1, GROUND - 3, 20, 2), rgb("c4b4ac"))
    a.put(a.rect(wx - 1, GROUND - 1, 20, 1), rgb("4a4048"))
    for px in (wx + 1, wx + 15):
        a.put(a.rect(px, GROUND - 17, 2, 14), rgb("573a31"))
    a.tone(a.shape((wx - 3, GROUND - 16), (wx + 21, GROUND - 16), (wx + 9, GROUND - 25)), row("4a2025 74332d a35340"), 0.7 - (a.x - wx) / 40)
    if g > 0.5:
        a.put(a.rect(wx + 1, GROUND - 3, 16, 1), BLUE[3])
    # rows of corn: sticks, then plants
    for i, cx in enumerate(range(207, 262, 5)):
        for rowy in (0, 6):
            x0, base = cx + (2 if rowy else 0), GROUND + 7 + rowy
            tall = int(6 + r.integers(0, 3) + g * 9)
            lean = int(r.integers(-1, 2))
            for j in range(tall):
                bend = lean * (j > tall * 0.6) if g < 0.4 else 0
                color = GREEN[2 + (j > tall // 2)] if g > 0.3 else rgb("8a6a4c" if j % 3 else "6d5040")
                a.put(a.rect(x0 + bend, base - j, 1, 1), color)
                if g > 0.35 and j % 3 == 1:
                    side = 1 if (j // 3 + i) % 2 else -1
                    for k in range(1, 1 + int(1 + 2 * g)):
                        a.put(a.rect(x0 + side * k, base - j - k // 2, 1, 1), GREEN[3 + (k > 1)])
            if g > 0.8:
                a.put(a.rect(x0 - 1, base - tall, 3, 2), rgb("f2c14e"))
                a.put(a.rect(x0, base - tall - 1, 1, 1), rgb("f8e6a4"))
    # grass and flowers at the front
    if g > 0.2:
        for i in range(150):
            x0, y0 = int(r.integers(TOWN, W)), int(r.integers(GROUND + 9, H - 1))
            tall = int((1 + r.integers(0, 4)) * g)
            late = r.random() * 0.5 + 0.4
            for j in range(tall):
                a.put(a.rect(x0, y0 - j, 1, 1), GREEN[3 + (j == tall - 1)])
            if g > late and i % 3 == 0:
                c = rgb(("d8504a", "f2c14e", "f1e6c6", "c86aa8")[i // 3 % 4])
                a.put(a.rect(x0 - 1, y0 - tall - 1, 3, 1), c)
                a.put(a.rect(x0, y0 - tall - 2, 1, 3), c)
                a.put(a.rect(x0, y0 - tall - 1, 1, 1), rgb("fbf5df"))
    return a


COLUMN = 8


def valley(stages=14):
    """One row for each stage, cut into columns, so that the rain can walk over it."""
    import PIL.Image
    wide = W - TOWN
    all_of_it = np.concatenate([town(k / (stages - 1)).px[UP:, TOWN:] for k in range(stages)])
    PIL.Image.fromarray(all_of_it).save(IMAGES / f"valley@{wide // COLUMN}x{stages}.png", optimize=True)


def outside():
    a = Art(W, H)
    far = UP + 58 - noise(W, 1, 38, 50)[0] * 12
    left = a.x < 190
    a.tone(left & (a.y >= far[None, :]), row("7b6660 8d7568 a08672"), 0.7 - (a.y - far) / 30 + (noise(W, H, 6, 51) - 0.5) * 0.4)
    line = GROUND + 4 + np.sin(np.arange(W) / 21) * 1.5
    a.tone(left & (a.y >= line[None, :]), row("33282e 4a3b3e 65524e 81695c"), 0.9 - (a.y - line) / 22 + (noise(W, H, 5, 52) - 0.5) * 0.4)
    # the rope that a queue needs
    for i, px in enumerate(range(6, 172, 27)):
        a.put(a.rect(px, GROUND - 6, 2, 15), INK)
        a.put(a.rect(px, GROUND - 6, 1, 14), BRASS[3])
        a.put(a.rect(px - 1, GROUND - 8, 4, 3), BRASS[2])
        a.put(a.rect(px, GROUND - 8, 1, 1), BRASS[5])
        a.put(a.rect(px - 2, GROUND + 8, 6, 2), INK)
        for k in range(26):
            if px + k + 2 < 172:
                a.put(a.rect(px + k + 1, int(GROUND - 5 + 5 * (1 - ((k - 13) / 13) ** 2)), 1, 2), rgb("8a2f35" if k % 5 else "5c2028"))
    return a


def wall():
    """The control tower. Its own picture, for what comes over it passes behind."""
    a = Art(W, H)
    x, w, top = 172, 32, UP + 12
    body = a.rect(x, top, w, H - top)
    a.tone(body, row("2f2a35 443d48 5e5660 7c727a 9a8f92"), 0.8 - (a.x - x) / w * 0.55 + (noise(W, H, 5, 54) - 0.5) * 0.35 - (a.y - top) / 300)
    a.put(body & ((a.y - top) % 13 == 12), rgb("352f3b"))
    a.put(body & ((a.y - top) % 13 == 0), rgb("7c727a"))
    a.put(body & specks(W, H, 0.012, 55), rgb("2f2a35"))
    a.put(a.rect(x + w - 1, top, 1, H - top), INK)
    a.put(a.rect(x, top, 1, H - top), rgb("a99c9b"))
    a.tone(a.rect(x - 4, top - 5, w + 6, 6), row("3f3946 6d6470 a99c9b"), 0.8 - (a.x - x) / w * 0.5)
    a.put(a.rect(x - 4, top + 1, w + 6, 1), INK)
    a.put(a.rect(x - 4, top - 6, w + 6, 1), INK)
    # a sign, a window with somebody's lamp behind it, a loudspeaker
    a.put(a.rect(x + 2, top + 5, w - 4, 15), INK)
    a.put(a.rect(x + 3, top + 6, w - 6, 13), rgb("e2d1a9"))
    a.text(("middle", x + w // 2), top + 7, "WEATHER", rgb("4a2025"), gap=0)
    a.text(("middle", x + w // 2), top + 13, "CONTROL", rgb("4a2025"), gap=0)
    a.put(a.rect(x + 11, top + 26, 14, 11), INK)
    a.tone(a.rect(x + 12, top + 27, 12, 9), row("8a5a2c e3bb62 f8e6a4"), 1 - (a.y - top - 27) / 12)
    a.put(a.rect(x + 17, top + 27, 1, 9), INK)
    a.put(a.rect(x + 12, top + 31, 12, 1), INK)
    horn = a.shape((x, top + 30), (x - 9, top + 24), (x - 9, top + 39), (x, top + 33))
    a.put(a.limb(x - 1, top + 31.5, x + 4, top + 31.5, 1.6), INK)
    a.tone(horn, BRASS, 0.8 - (a.y - top - 25) / 18)
    a.put(a.rect(x - 10, top + 23, 1, 17), INK)
    return a


def ledge():
    """The iron edge between the world and the desk."""
    a = Art(W, 10)
    a.tone(a.rect(0, 0, W, 10), IRON, np.select([a.y == 0, a.y == 1, a.y < 6, a.y < 8], [0.72, 0.62, 0.42, 0.3], 0.02) + (noise(W, 10, 9, 57) - 0.5) * 0.18, soft=0.7)
    a.put(a.rect(0, 9, W, 1), INK)
    a.put((a.y == 1) & specks(W, 10, 0.12, 58), IRON[6])
    a.put((a.y > 2) & (a.y < 6) & (noise(W, 10, 5, 59) > 0.8), LEATHER[1])
    for x in range(8, W, 32):
        a.put(a.rect(x, 3, 3, 3), INK)
        a.put(a.rect(x, 3, 2, 2), IRON[5])
    a.save("ledge")


def main():
    sky()
    both = outside()
    both.save("outside")
    wall().part(160, 0, 56, H).save("wall")
    valley()
    ledge()


if __name__ == "__main__":
    main()
