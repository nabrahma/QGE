"""Who moves: Tallow, the beetles, moths and spitters, and the ringer. Each frame is put together from curves and a few numbers for its pose."""
from math import sqrt

from brush import Canvas, clamp, mix, oval, rgb, smooth, turn

WAX, WAX_DARK, WAX_LIGHT = rgb("ece3cc"), rgb("b6a894"), rgb("fff8e6")
CLOAK, CLOAK_DARK, CLOAK_LIGHT = rgb("2b3550"), rgb("161c2e"), rgb("5b6f96")
INK, BRASS, BRASS_DARK = rgb("10131f"), rgb("d8a24a"), rgb("7d5426")


def lean(points, by, about=(128, 236)):
    """Pushed to the side, more the higher it is."""
    return [(x + (about[1] - y) * by, y) for x, y in points]


def rotated(points, x, y, degrees):
    """Up to 180 degrees, by a rational way around the circle, so no sine is asked for."""
    t = degrees / 360 * 3.141592653589793 / 2             # tan of a quarter of it, as a series
    t = t * (1 + t * t / 3 + 2 * t * t * t * t / 15)
    t = 2 * t / (1 - t * t)                                # and of a half
    sine, cosine = 2 * t / (1 + t * t), (1 - t * t) / (1 + t * t)
    return turn(points, x, y, sine, cosine)


# ---- Tallow: 256 x 256, his feet at 128, 240, and he looks to the right ----
def tallow(head=(0, 0), nod=0, slope=0, feet=((-13, 0), (13, 0)), hem=(0, 0, 0), arm=None, staff=None, shut=False, low=0, tall=1.0):
    """head: where it moves to. nod: degrees. slope: how far he leans. feet: from the middle, the second number lifts them. hem: how far the
    cloak trails behind at its end, how high, and how wide it is open. arm: where the hand is, from the shoulder. staff: degrees of the snuffer in it."""
    c = Canvas(256, 256)
    x, ground = 128, 240
    neck = (x + slope * 70 + head[0] * 0.5, 170 + low + head[1] * 0.6)
    hips = (x + slope * 25, 214 + low * 0.6)

    def snuffer(hand, degrees):
        pole = rotated([(hand[0], hand[1] + 30), (hand[0], hand[1] - 46)], *hand, degrees)
        c.stroke(pole, (6, 6), BRASS_DARK)
        c.stroke([(px - 1, py - 1) for px, py in pole], (2.5, 2.5), BRASS)
        bell = [(hand[0] - 5, hand[1] - 72), (hand[0] + 5, hand[1] - 72), (hand[0] + 14, hand[1] - 42), (hand[0] - 14, hand[1] - 42)]
        c.fill(smooth(rotated(bell, *hand, degrees), steps=5), BRASS_DARK)
        small = [(hand[0] - 3, hand[1] - 69), (hand[0] + 3, hand[1] - 69), (hand[0] + 6, hand[1] - 46), (hand[0] - 10, hand[1] - 46)]
        c.fill(smooth(rotated(small, *hand, degrees), steps=5), BRASS)

    for fx, fy in feet:                                    # legs, and shoes that point forwards
        fx, fy = x + fx, ground - fy
        c.stroke([(hips[0] + (fx - x) * 0.4, hips[1] - 6), ((hips[0] + fx) / 2 + 4, (hips[1] + fy) / 2), (fx, fy - 4)], (11, 9, 9), INK)
        c.fill(smooth([(fx - 7, fy - 9), (fx + 5, fy - 10), (fx + 14, fy - 3), (fx + 12, fy), (fx - 7, fy)]), INK)
    if staff is not None and arm is None:                  # on his back
        snuffer((neck[0] - 14, neck[1] + 26), staff)
    trail, lift, wide = hem
    back = (hips[0] - 34 - trail - wide, hips[1] + 12 - lift)
    front = (hips[0] + 25 + wide * 0.6, hips[1] + 10 - lift * 0.2)
    cloak = smooth([(neck[0] - 17, neck[1] - 4), (neck[0] + 17, neck[1] - 4), (neck[0] + 25, neck[1] + 18), (*front, 1), (hips[0] + 11, front[1] - 4), (hips[0] - 2, front[1] + 3, 1),
                    (hips[0] - 14, (front[1] + back[1]) / 2 - 3), (*back, 1), (neck[0] - 29 - trail * 0.4, (neck[1] + back[1]) / 2 + 2)])
    c.fill(cloak, lambda y: mix(CLOAK, CLOAK_DARK, clamp((y - neck[1]) / 60)))
    c.stroke(smooth([(neck[0] + 17, neck[1] - 2), (neck[0] + 23, neck[1] + 18), (front[0] - 2, front[1] - 3)], False), (3, 1.5), CLOAK_LIGHT, 0.7)
    c.stroke(smooth([(neck[0] - 6, neck[1] + 6), (neck[0] - 12 - trail * 0.2, neck[1] + 28), (back[0] + 16, back[1] - 6)], False), (1, 3), CLOAK_DARK, 0.8)

    # The head: a candle that has burnt for a while. Wax runs down on both sides.
    hx, hy = x + slope * 95 + head[0], 128 + low + head[1]
    def on_head(points): return rotated(points, hx, hy + 30, nod)                                       # noqa: E301,E704
    k = tall
    outline = [(hx - 33, hy + 8), (hx - 31, hy - 22 * k), (hx - 20, hy - 38 * k), (hx - 2, hy - 34 * k), (hx + 17, hy - 39 * k), (hx + 30, hy - 23 * k), (hx + 33, hy + 6), (hx + 34, hy + 24),
               (hx + 28, hy + 33), (hx + 23, hy + 25), (hx + 12, hy + 34), (hx - 4, hy + 33), (hx - 15, hy + 37), (hx - 21, hy + 30), (hx - 27, hy + 42), (hx - 34, hy + 34)]
    shape = smooth(on_head(outline))
    c.fill(shape, WAX)
    plain = Canvas(256, 256)
    plain.fill(shape, WAX)
    c.fill(smooth(on_head([(hx - 40, hy - 40), (hx - 22, hy - 30), (hx - 24, hy + 4), (hx - 14, hy + 26), (hx + 14, hy + 30), (hx + 36, hy + 28), (hx + 30, hy + 50), (hx - 40, hy + 50)])), WAX_DARK, 0.75, plain)
    c.stroke(smooth(on_head([(hx + 14, hy - 34 * k), (hx + 26, hy - 20 * k), (hx + 29, hy + 4)]), False), (2, 6), WAX_LIGHT, 0.9, plain)
    c.stroke(on_head([(hx - 1, hy - 33 * k), (hx - 1, hy - 45 * k)]), (5, 4), INK)                            # the wick
    c.wick = on_head([(hx - 1, hy - 44 * k)])[0]
    if shut:
        for ex in (4, 21):
            c.stroke(smooth(on_head([(hx + ex - 7, hy + 5), (hx + ex, hy + 9), (hx + ex + 6, hy + 4)]), False), (3, 3), INK)
    else:
        c.fill(on_head(oval(hx + 3, hy + 4, 7.5, 12.5)), INK)
        c.fill(on_head(oval(hx + 21, hy + 4, 6, 12)), INK)
    if arm is not None:
        shoulder = (neck[0] + 6, neck[1] + 10)
        hand = (shoulder[0] + arm[0], shoulder[1] + arm[1])
        if staff is not None:
            snuffer(hand, staff)
        bend = ((shoulder[0] + hand[0]) / 2 - arm[1] * 0.12, (shoulder[1] + hand[1]) / 2 + abs(arm[0]) * 0.12)
        c.stroke(smooth([shoulder, bend, hand], False), (13, 9), CLOAK)
        c.fill(oval(*hand, 6.5), WAX)
    return c


WAVE = (0.0, 0.71, 1.0, 0.71, 0.0, -0.71, -1.0, -0.71)     # a sine, eight times around


def tallow_frames():
    """Eight in a row. things/hero.lua has the numbers of the first and how many there are."""
    frames = []
    for i in range(8):                                     # 0: stands and breathes
        b = WAVE[i]
        frames.append(tallow(head=(0, b * 1.6), hem=(2 + b * 2, 0, 0), staff=-38))
    for i in range(8):                                     # 8: runs. A foot goes forwards in the air and back on the ground
        def foot(at):
            at %= 8
            return (22 - at * 11, 0) if at < 4 else (-22 + (at - 4) * 11, (9, 15, 11, 3)[at - 4])
        b = WAVE[i * 2 % 8]
        frames.append(tallow(head=(4, 2 + b * 2.5), nod=6, slope=0.2, feet=(foot(i + 4), foot(i)), hem=(22 + b * 5, 14 + WAVE[(i * 2 + 3) % 8] * 5, 0), staff=-55))
    frames += [tallow(head=(2, -3), nod=-5, slope=0.08, feet=((-15, 12), (12, 21)), hem=(4, -7, -3), staff=-32, tall=1.04),           # 16: up
               tallow(head=(2, -1), nod=0, slope=0.06, feet=((-13, 11), (11, 17)), hem=(6, 2, 2), staff=-36),
               tallow(head=(1, 0), nod=4, slope=0.04, feet=((-13, 9), (11, 15)), hem=(8, 14, 9), staff=-42),                       # 18: down
               tallow(head=(1, 1), nod=7, slope=0.02, feet=((-14, 7), (12, 14)), hem=(8, 27, 15), staff=-48),
               tallow(head=(0, 10), nod=9, slope=0.05, low=13, feet=((-19, 0), (18, 0)), hem=(8, -3, 11), staff=-45, tall=0.93),    # 20: lands
               tallow(head=(0, 5), nod=4, slope=0.02, low=6, feet=((-16, 0), (15, 0)), hem=(5, 2, 5), staff=-40),
               tallow(head=(-7, 0), nod=-8, slope=-0.02, feet=((10, 22), (14, 3)), hem=(3, 22, 7), arm=(23, -12)),                  # 22: slides down a wall, which is in front of him
               tallow(head=(-7, 1), nod=-6, slope=-0.02, feet=((9, 20), (14, 5)), hem=(5, 27, 9), arm=(23, -12))]
    frames += [tallow(head=(18, 10), nod=24, slope=0.42, low=9, feet=((-34, 13), (-20, 6)), hem=(41, 25, -5), staff=-80, tall=0.9),                          # 24: dashes
               tallow(head=(20, 11), nod=26, slope=0.45, low=10, feet=((-36, 16), (-22, 9)), hem=(48, 29, -7), staff=-82, tall=0.9),
               tallow(head=(10, 6), nod=14, slope=0.28, low=5, feet=((-26, 7), (6, 5)), hem=(30, 18, 0), staff=-70, tall=0.96),
               tallow(head=(-14, 4), nod=-20, slope=-0.24, feet=((-8, 13), (20, 17)), hem=(-16, 16, 9), arm=(16, -16), shut=True),    # 27: hurt
               tallow(head=(-4, 12), nod=22, low=17, feet=((-19, 0), (16, 0)), hem=(4, -4, 8), shut=True, tall=0.8),                 # 28: goes out
               tallow(head=(4, 34), nod=38, low=30, feet=((-22, 0), (19, 0)), hem=(6, -12, 17), shut=True, tall=0.55),
               tallow(head=(-1, 13), nod=6, low=15, feet=((6, 2), (22, 2)), hem=(5, -4, 9), shut=True),                              # 30: rests
               tallow(head=(-1, 14), nod=7, low=16, feet=((6, 2), (22, 2)), hem=(5, -4, 9), shut=True)]
    frames += [tallow(head=(-7, 1), nod=-9, slope=-0.08, feet=((-19, 0), (15, 0)), hem=(-4, 2, 3), arm=(-25, -17), staff=-118),       # 32: strikes ahead
               tallow(head=(9, 3), nod=9, slope=0.2, feet=((-21, 0), (22, 0)), hem=(17, 9, 3), arm=(34, 1), staff=74),
               tallow(head=(10, 4), nod=11, slope=0.22, feet=((-22, 0), (23, 0)), hem=(21, 11, 3), arm=(33, 15), staff=112),
               tallow(head=(5, 3), nod=6, slope=0.12, feet=((-19, 0), (18, 0)), hem=(12, 5, 2), arm=(21, 18), staff=138),
               tallow(head=(-2, 5), nod=-4, feet=((-16, 0), (15, 0)), low=5, hem=(3, 0, 5), arm=(24, 12), staff=62),                 # 36: upwards
               tallow(head=(1, -3), nod=-14, feet=((-13, 0), (13, 0)), hem=(4, -4, 0), arm=(13, -45), staff=2, tall=1.03),
               tallow(head=(-1, -1), nod=-12, feet=((-14, 0), (13, 0)), hem=(6, 0, 3), arm=(-11, -40), staff=-42),
               tallow(head=(4, -5), nod=16, slope=0.06, feet=((-22, 24), (16, 29)), hem=(9, 24, 14), arm=(13, 22), staff=178)]      # 39: down, in the air
    return frames


# ---- a beetle that carries a stone: 192 x 160, its feet at 96, 148 ----
SHELL, SHELL_DARK, SHELL_LIGHT, FLESH = rgb("5d6f63"), rgb("2c3834"), rgb("a9bf9e"), rgb("1b1a24")


def beetle(step, tuck=0.0):
    c = Canvas(192, 160)
    x, ground, bob = 96, 148, (0, 2, 0, -1)[step % 4]
    for i, at in enumerate((-38, -14, 12, 36)):            # legs, two and two in turn
        swing = (WAVE[(step * 2 + (i % 2) * 4) % 8]) * 9 * (1 - tuck)
        up = max(0.0, WAVE[(step * 2 + (i % 2) * 4 + 2) % 8]) * 7
        c.stroke(smooth([(x + at, ground - 34 + bob), (x + at + swing * 0.6 - 6, ground - 20), (x + at + swing, ground - up)], False), (10, 5), FLESH)
    head = (x + 60 - tuck * 26, ground - 38 + bob + tuck * 8)
    c.fill(smooth([(head[0] - 26, head[1] - 12), (head[0] - 2, head[1] - 19), (head[0] + 17, head[1] - 8), (head[0] + 19, head[1] + 10), (head[0] - 2, head[1] + 20), (head[0] - 26, head[1] + 12)]), FLESH)
    c.stroke(smooth([(head[0] + 12, head[1] + 12), (head[0] + 27, head[1] + 12), (head[0] + 24, head[1] + 25)], False), (7, 2), FLESH)
    for ex in (2, 14):
        c.fill(oval(head[0] + ex, head[1] - 2, 3.6, 5.5), rgb("ffcf70"))
    shell = smooth([(x - 66, ground - 24 + bob), (x - 60, ground - 66 + bob), (x - 28, ground - 101 + bob), (x + 14, ground - 104 + bob), (x + 45, ground - 74 + bob), (x + 55, ground - 30 + bob), (x + 16, ground - 21 + bob), (x - 30, ground - 19 + bob)])
    c.fill(shell, lambda y: mix(SHELL, SHELL_DARK, clamp((y - ground + 96) / 74)))
    only = Canvas(192, 160)
    only.fill(shell, SHELL)
    for line in ([(x - 36, ground - 104), (x - 22, ground - 60), (x - 34, ground - 14)], [(x + 8, ground - 110), (x + 15, ground - 62), (x + 4, ground - 14)]):
        c.stroke(smooth([(px, py + bob) for px, py in line], False), (3, 5), SHELL_DARK, 0.9, only)
    c.stroke(smooth([(x - 44, ground - 84 + bob), (x - 24, ground - 99 + bob), (x + 12, ground - 101 + bob), (x + 36, ground - 80 + bob)], False), (2, 6, 7, 2), SHELL_LIGHT, 0.85, only)
    for px, py, r in ((-47, -60, 7), (-8, -78, 9), (28, -58, 6), (-10, -44, 5)):                    # moss
        c.fill(oval(x + px, ground + py + bob, r, r * 0.7), SHELL_LIGHT, 0.5, only)
    return c


# ---- a moth: 192 x 160, its middle at 96, 80 ----
WING, WING_DARK, WING_LIGHT = rgb("8d7fa6"), rgb("473d62"), rgb("d8c9ea")


def moth(step):
    c = Canvas(192, 160)
    x, y = 96, 84
    up = (1.0, 0.35, -0.55, 0.2)[step % 4]
    for side, tone, dark in ((-1, WING_DARK, FLESH), (1, WING, WING_DARK)):                      # the far wing first
        tip = (x - 12 + side * 6 - 46, y - 58 * up - 4 + side * 3)
        wing = smooth([(x + 4, y - 6), (x - 6 + side * 5, y - 38 * up - 8), (*tip, 1), (x - 46 + side * 5, y - 22 * up + 6), (x - 52 + side * 4, y + 10 - 8 * up, 1), (x - 24, y + 14)])
        c.fill(wing, lambda row, tone=tone, dark=dark: mix(tone, dark, clamp((row - y + 40) / 80)))
        if side == 1:
            only = Canvas(192, 160)
            only.fill(wing, tone)
            c.fill(oval(x - 26, y - 24 * up - 1, 10, 9), WING_LIGHT, 0.9, only)
            c.fill(oval(x - 26, y - 24 * up - 1, 4.5, 4.5), FLESH, 1.0, only)
    c.fill(smooth([(x - 26, y + 16), (x - 8, y - 9), (x + 18, y - 13), (x + 31, y - 1), (x + 22, y + 13), (x, y + 15)]), rgb("cbbfd6"))
    c.fill(smooth([(x - 28, y + 17), (x - 8, y + 5), (x + 20, y + 8), (x + 22, y + 13), (x, y + 16)]), rgb("7d7194"))
    for dy in (0, 5):
        c.stroke(smooth([(x + 24, y - 9), (x + 36, y - 25 + dy), (x + 52, y - 29 + dy * 2)], False), (4, 1.5), rgb("cbbfd6"))
    c.fill(oval(x + 20, y - 2, 6.5, 7.5), FLESH)
    c.fill(oval(x + 22, y - 4, 2, 2.6), rgb("ff8a5c"))
    return c


# ---- a mushroom that spits: 160 x 192, it stands at 80, 180 ----
CAP, CAP_DARK, CAP_LIGHT = rgb("3f7d78"), rgb("1d4248"), rgb("9fe0c4")


def spitter(swollen):
    c = Canvas(160, 192)
    x, ground = 80, 180
    c.fill(smooth([(x - 17, ground), (x - 12, ground - 40), (x - 15, ground - 66), (x + 15, ground - 66), (x + 13, ground - 38), (x + 18, ground)]), rgb("9aa79a"))
    c.fill(smooth([(x - 17, ground), (x - 12, ground - 40), (x - 15, ground - 66), (x - 3, ground - 66), (x - 2, ground - 36), (x - 5, ground)]), rgb("5e6f6c"))
    w, h = 44 + swollen * 15, 47 + swollen * 25
    top = ground - 58
    cap = smooth([(x - w, top + 4), (x - w * 0.86, top - h * 0.62), (x - w * 0.3, top - h), (x + w * 0.34, top - h), (x + w * 0.88, top - h * 0.6), (x + w, top + 4), (x + w * 0.4, top + 14), (x - w * 0.4, top + 14)])
    c.fill(cap, lambda y: mix(CAP, CAP_DARK, clamp((y - top + h) / (h + 12))))
    only = Canvas(160, 192)
    only.fill(cap, CAP)
    for px, py, r in ((-0.5, -0.45, 8), (0.05, -0.75, 9), (0.55, -0.42, 7), (0.05, -0.28, 5)):
        c.fill(oval(x + px * w, top + py * h, r + swollen * 3, r * 0.8 + swollen * 3), CAP_LIGHT, 0.55 + swollen * 0.4, only)
    c.fill(oval(x, top - h - 1, 13 + swollen * 4, 5 + swollen * 3), CAP_DARK)
    for ex in (-13, 13):
        c.fill(oval(x + ex, ground - 40, 4, 6.5 - swollen * 3), FLESH)
    return c


# ---- the ringer: 512 x 448, he stands at 256, 424 and looks to the right. A bell is his head ----
COAT, COAT_DARK, COAT_LIGHT = rgb("4a2f38"), rgb("1f1420"), rgb("9a6a5c")
BELL, BELL_DARK, BELL_LIGHT = rgb("a87b3c"), rgb("4c3118"), rgb("f0cf86")


def ringer(low=0, slope=0.0, nod=0, hands=((-92, 0), (96, 0)), feet=((-50, 0), (52, 0)), eye=1.0, cracked=0.0):
    """hands: from the shoulders' middle, how far out and how far up from where they hang."""
    c = Canvas(512, 448)
    x, ground = 256, 424
    chest = (x + slope * 180, 236 + low)
    for i, (fx, fy) in enumerate(feet):
        tone = COAT_DARK if i == 0 else mix(COAT_DARK, COAT, 0.4)
        c.stroke(smooth([(x + fx * 0.6, 330 + low * 0.7), (x + fx * 1.05 + 8, 370 + low * 0.3 - fy * 0.5), (x + fx, ground - 14 - fy)], False), (56, 34), tone)
        c.fill(smooth([(x + fx - 28, ground - 24 - fy), (x + fx + 20, ground - 28 - fy), (x + fx + 46, ground - 8 - fy), (x + fx + 42, ground - fy), (x + fx - 28, ground - fy)]), tone)

    def arm(hand, tone, light):
        side = 1 if hand[0] > 0 else -1
        shoulder = (chest[0] + side * 64, chest[1] - 26)
        end = (chest[0] + hand[0], chest[1] + 116 - hand[1])
        elbow = ((shoulder[0] + end[0]) / 2 + side * 26, (shoulder[1] + end[1]) / 2 + 12)
        c.stroke(smooth([shoulder, elbow, end], False), (52, 40), tone)
        c.fill(smooth([(end[0] - 32, end[1] - 20), (end[0] + 8, end[1] - 32), (end[0] + 34, end[1] - 8), (end[0] + 28, end[1] + 26), (end[0] - 12, end[1] + 31), (end[0] - 35, end[1] + 10)]), light)
        for k in (-14, 2, 17):
            c.stroke([(end[0] + k, end[1] + 6), (end[0] + k + 1, end[1] + 29)], (4, 3), COAT_DARK, 0.8)

    arm(hands[0], COAT_DARK, mix(COAT, COAT_DARK, 0.4))
    body = smooth([(chest[0] - 82, chest[1] - 46), (chest[0] - 30, chest[1] - 76), (chest[0] + 34, chest[1] - 76), (chest[0] + 86, chest[1] - 42), (x + 88, chest[1] + 66), (x + 74, 372 + low * 0.4, 1), (x + 34, 352 + low * 0.4), (x + 8, 378 + low * 0.4, 1),
                   (x - 28, 354 + low * 0.4), (x - 76, 374 + low * 0.4, 1), (x - 92, chest[1] + 60)])
    c.fill(body, lambda y: mix(COAT, COAT_DARK, clamp((y - chest[1] + 40) / 150)))
    only = Canvas(512, 448)
    only.fill(body, COAT)
    c.stroke(smooth([(chest[0] + 66, chest[1] - 60), (chest[0] + 82, chest[1] - 6), (x + 84, chest[1] + 74), (x + 68, 372)], False), (4, 12, 8, 3), COAT_LIGHT, 0.7, only)
    for k in (-34, 4):
        c.stroke(smooth([(chest[0] + k, chest[1] - 50), (chest[0] + k - 8, chest[1] + 30), (x + k - 2, 366)], False), (3, 8), COAT_DARK, 0.7, only)
    c.stroke(smooth([(x - 90, chest[1] + 70), (x, chest[1] + 86), (x + 88, chest[1] + 72)], False), (13, 13), BELL_DARK, 1.0, only)                 # a rope for a belt
    hx, hy = chest[0] + 8, chest[1] - 60
    def on(points): return rotated(points, hx, hy, nod)                                                # noqa: E301,E704
    bell = smooth(on([(hx - 20, hy - 124), (hx + 20, hy - 124), (hx + 46, hy - 96), (hx + 54, hy - 38), (hx + 84, hy + 6), (hx + 86, hy + 20), (hx, hy + 28), (hx - 86, hy + 20), (hx - 84, hy + 6), (hx - 54, hy - 38), (hx - 46, hy - 96)]))
    c.stroke(smooth(on([(hx - 12, hy - 122), (hx - 14, hy - 146), (hx + 14, hy - 146), (hx + 12, hy - 122)]), False), (9, 9), BELL_DARK)
    c.fill(bell, lambda y: mix(BELL, BELL_DARK, clamp((y - hy + 120) / 190)))
    only = Canvas(512, 448)
    only.fill(bell, BELL)
    c.fill(smooth(on([(hx - 100, hy - 130), (hx - 30, hy - 120), (hx - 36, hy - 40), (hx - 58, hy + 30), (hx - 110, hy + 30)])), BELL_DARK, 0.6, only)
    c.stroke(smooth(on([(hx + 26, hy - 112), (hx + 40, hy - 74), (hx + 45, hy - 34), (hx + 70, hy + 4)]), False), (4, 13, 12, 5), BELL_LIGHT, 0.85, only)
    for dy in (-2, 12):
        c.stroke(smooth(on([(hx - 84, hy + dy - 6), (hx, hy + dy + 4), (hx + 84, hy + dy - 6)]), False), (3, 5, 3), BELL_DARK, 0.9, only)
    c.fill(on(oval(hx + 20, hy - 46, 27, 20)), rgb("140c0c"))                                                         # one eye, that glows
    if eye > 0:
        c.fill(on(oval(hx + 25, hy - 46, 12, 12 * eye)), rgb("ffb040"))
        c.fill(on(oval(hx + 28, hy - 47, 5, 6.5 * eye)), rgb("fff0c0"))
    if cracked:
        line = [(hx - 34, hy - 108), (hx - 22, hy - 84), (hx - 36, hy - 66), (hx - 20, hy - 40), (hx - 30, hy - 16)]
        c.stroke(on(line), (6 * cracked, 2, 5 * cracked, 2, 5 * cracked), rgb("ffb040"), 1.0, only)
    arm(hands[1], COAT, COAT_LIGHT)
    return c


def ringer_frames(cracked):
    k = dict(cracked=cracked)
    return [ringer(low=0, **k), ringer(low=3, hands=((-94, -4), (98, -4)), **k), ringer(low=6, hands=((-95, -7), (99, -7)), **k), ringer(low=3, hands=((-94, -4), (98, -4)), **k),              # 0: breathes
            ringer(low=6, slope=0.08, nod=5, feet=((-66, 0), (64, 12)), hands=((-112, 12), (84, 10)), **k), ringer(low=0, slope=0.08, nod=3, feet=((-20, 0), (18, 0)), hands=((-92, 0), (96, 0)), **k),   # 4: walks
            ringer(low=6, slope=0.08, nod=5, feet=((64, 0), (-62, 12)), hands=((-84, 10), (112, 12)), **k), ringer(low=0, slope=0.08, nod=3, feet=((18, 0), (-20, 0)), hands=((-92, 0), (96, 0)), **k),
            ringer(low=34, slope=-0.1, nod=-9, hands=((-108, 20), (84, 12)), feet=((-66, 0), (62, 0)), **k), ringer(low=-10, slope=0.04, nod=-6, hands=((-100, 196), (92, 200)), **k),           # 8: ducks before he leaps, 9: in the air
            ringer(low=52, slope=0.12, nod=12, hands=((-116, 6), (138, 2)), feet=((-80, 0), (76, 0)), **k), ringer(low=-4, nod=-14, hands=((-64, 226), (70, 232)), eye=0.35, **k),            # 10: has landed, 11: rings
            ringer(low=0, nod=14, hands=((-60, 212), (66, 218)), eye=0.35, **k), ringer(low=16, slope=-0.2, nod=-12, hands=((-128, 30), (62, 74)), feet=((-70, 0), (48, 0)), **k),           # 13: is about to run
            ringer(low=26, slope=0.34, nod=20, hands=((-60, 40), (146, 66)), feet=((-86, 10), (72, 0)), **k), ringer(low=72, slope=0.1, nod=32, hands=((-104, -12), (118, -10)), feet=((-78, 0), (78, 0)), eye=0.0, **k)]      # 14: runs, 15: on his knees


ALL = {"tallow@8x5": (tallow_frames, 8), "beetle@4x2": (lambda: [beetle(i) for i in range(4)] + [beetle(0, t) for t in (0.5, 1.0, 1.0, 0.5)], 4),
       "moth@4x1": (lambda: [moth(i) for i in range(4)], 4), "spitter@4x1": (lambda: [spitter(s) for s in (0.0, 0.35, 0.8, 1.0)], 4),
       "ringer@4x4": (lambda: ringer_frames(0.0), 4), "ringer_cracked@4x4": (lambda: ringer_frames(1.0), 4)}


def sheet(frames, columns):
    w, h = frames[0].w, frames[0].h
    c = Canvas(w * columns, h * ((len(frames) + columns - 1) // columns))
    for i, f in enumerate(frames):
        f.bleed()
        for y in range(h):
            at = i % columns * w * 4
            c.rows[i // columns * h + y][at:at + w * 4] = f.rows[y]
    return c
