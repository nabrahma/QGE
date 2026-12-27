"""Who wants to come in: a small rain cloud, and those behind it. And the people who wait for it."""
import math

import numpy as np

from pixels import *

# Where the puffs of a cloud are and how large, for one that is 100 wide and stands on 0.
PUFFS = ((-34, -13, 14), (-20, -25, 17), (2, -32, 21), (22, -23, 17), (36, -12, 13), (-8, -13, 18), (14, -12, 18), (-24, -9, 12), (28, -8, 11))


def cloud(w, h, size, t, colors=CLOUD, floor=None, line=INK, seed=0, heavy=0.0):
    """t: 0 to 1, once around. Every puff breathes at its own time. The puffs melt into each other, and the light falls on what comes of it."""
    a = Art(w, h)
    cx, base = w / 2, (h - 4 if floor is None else floor)
    k = size / 100
    r = np.random.default_rng(300 + seed)
    puffs = [(x, y, rad, i * 0.37) for i, (x, y, rad) in enumerate(PUFFS)]
    for x, y, rad in PUFFS[:5]:                             # small ones on the edge of the large ones
        for n in range(5):
            turn = r.uniform(math.pi * 1.02, math.pi * 1.98)
            puffs.append((x + math.cos(turn) * rad * 0.8, y + math.sin(turn) * rad * 0.8, rad * r.uniform(0.28, 0.42), r.random()))
    total, there = np.zeros((h, w)), np.zeros((h, w), bool)
    for px, py, rad, own in puffs:
        wob = math.sin(2 * math.pi * (t + own))
        x0, y0, r0 = cx + (px + math.cos(2 * math.pi * (t + own * 0.7)) * 0.9) * k, base + (py + wob * 1.4) * k, (rad + wob * 0.7) * k
        d = ((a.x + 0.5 - x0) ** 2 + (a.y + 0.5 - y0) ** 2) / (r0 * r0)
        there |= d <= 1
        total += np.sqrt(np.clip(1.12 - d, 0, 1)) ** 5 * r0 ** 5
    height = total ** 0.2
    m = there & (a.y < base)
    gy, gx = np.gradient(height)
    lit = (0.62 + gy * 0.46 + gx * 0.24) / np.sqrt(1 + 0.55 * (gx * gx + gy * gy))
    low = np.clip((a.y - base + 26 * k) / (26 * k), 0, 1)
    value = lit * 0.86 - low ** 1.5 * 0.4 + 0.06 - heavy * 0.1 + (noise(w, h, max(2, int(7 * k)), 90 + seed) - 0.5) * 0.14
    a.tone(m, colors, value, soft=0.8)
    a.outline(line)
    return a


def small_things():
    # the applicant, as it is in the booth: 112 x 76, eight pictures of breathing
    sheet("nimbus", [cloud(112, 78, 100, k / 8, floor=70) for k in range(8)])
    # its eyes, drawn over it: open, half, shut, wide, glad, pressed shut
    out = []
    for k in range(6):
        e = Art(48, 22)
        for x in (12, 34):
            if k in (0, 1, 3):
                r = 6 if k == 3 else 5
                e.put(e.oval(x, 11, r, r + 1), rgb("f4f8f4"))
                e.put(e.oval(x, 11, r + 1, r + 2) & ~e.oval(x, 11, r, r + 1), INK)
                pupil = 2.6 if k == 3 else 3
                e.put(e.oval(x + 1, 12, pupil, pupil + 0.6), rgb("15111b"))
                e.put(e.rect(x, 9, 2, 2), rgb("ffffff"))
                if k == 1:
                    e.put(e.oval(x, 11, 6, 7) & (e.y < 10), CLOUD[2])
                    e.put(e.oval(x, 11, 6, 7) & (e.y == 10), INK)
            elif k == 2:
                e.put(e.rect(x - 5, 12, 10, 1) | e.rect(x - 6, 11, 1, 1) | e.rect(x + 5, 11, 1, 1), INK)
            elif k == 4:
                for i in range(-5, 6):
                    e.put(e.rect(x + i, 9 + abs(i) // 2, 1, 2), INK)
            else:
                for i in range(6):
                    s = 1 if x < 20 else -1
                    e.put(e.rect(x + s * (i - 3), 8 + i // 2, 1, 2) | e.rect(x + s * (i - 3), 14 - i // 2, 1, 2), INK)
        out.append(e)
    sheet("eyes", out)
    # the mouth: small, worried, open, glad
    out = []
    for k in range(4):
        e = Art(16, 10)
        if k == 0:
            e.put(e.rect(5, 4, 6, 1), INK)
        elif k == 1:
            for i, dy in enumerate((1, 0, 0, 1, 1, 0, 0, 1)):
                e.put(e.rect(4 + i, 4 + dy, 1, 1), INK)
        elif k == 2:
            e.put(e.oval(8, 5, 3.4, 4), INK)
            e.put(e.oval(8, 6.4, 2, 1.8), rgb("a3404a"))
        else:
            e.put(e.oval(8, 3, 6, 6) & (e.y >= 3), INK)
            e.put(e.oval(8, 7.4, 3, 2) & (e.y >= 5), rgb("c8606a"))
        out.append(e)
    sheet("mouth", out)
    # the same one outside, seen from far, with its eyes; and as it grows over the valley
    def far(size, w, h, t):
        c = cloud(w, h, size, t)
        for x in (-3, 3):
            c.put(c.rect(w // 2 + x - 1, h - 13, 2, 3), INK)
        return c
    sheet("nimbus_far", [far(30, 36, 28, k / 8) for k in range(8)])
    GROWN = row("141a2c 202b45 32425f 4b5f80 6f87a5 9db3c8")
    sheet("nimbus_grown", [cloud(256, 148, 232, k / 6, colors=GROWN, floor=136, heavy=0.5) for k in range(6)], 3)
    out = []
    for k in range(24):
        p = k / 23
        colors = [tuple(int(a + (b - a) * p) for a, b in zip(one, two)) for one, two in zip(CLOUD, GROWN)]
        out.append(cloud(256, 148, 30 * (232 / 30) ** p, k / 8, colors=colors, floor=136, heavy=0.5 * p))
    sheet("nimbus_swell", out, 6)


def twister(w, h, t, eyes=True, scale=1.0):
    a = Art(w, h)
    cx = w / 2
    dust = row("3a2f38 5b4c52 83716c ab9a86 d2c3a2")
    n = max(16, int(15 * scale))
    top, high = 4 * scale, h - 8 * scale
    for i in range(n - 1, -1, -1):
        p = i / (n - 1)                                     # 0 at its foot
        y = top + high * (1 - p)
        sway = math.sin(2 * math.pi * (t + p * 0.8)) * (2.5 + 3 * p) * scale
        rx, ry = (4 + 25 * p ** 1.3) * scale, (2.2 + 4.2 * p) * scale
        m = a.oval(cx + sway, y, rx, ry)
        swirl = np.sin((a.x - cx - sway) / rx * 2.4 + (a.y - y) / ry * 0.9 + 2 * math.pi * (t * 2 + i * 0.31))
        a.tone(m, dust, 0.52 - (a.x - cx - sway) / rx * 0.22 + swirl * 0.24, soft=0.7)
        a.put(m & ~a.oval(cx + sway, y - 1.2 * scale, rx, ry), rgb("3a2f38"))
    a.outline(INK)
    if eyes:
        sway = math.sin(2 * math.pi * (t + 0.62 * 0.8)) * 4 * scale
        for x in (-8, 8):
            ex, ey = cx + sway + x * scale, top + high * 0.3
            a.put(a.oval(ex, ey, 5.2 * scale, 6 * scale), INK)
            a.put(a.oval(ex, ey, 4.2 * scale, 5 * scale), rgb("f8f4e4"))
            a.put(a.oval(ex + 0.8, ey + 0.6, 2 * scale, 2.6 * scale), INK)
    return a


def queue():
    sheet("twister", [twister(100, 94, k / 8, scale=1.35) for k in range(8)])
    sheet("twister_far", [twister(38, 44, k / 8, scale=0.5) for k in range(8)])
    # one with snow, a bank of fog, a thunderhead: they wait
    out = []
    snow = row("6d7690 98a4b8 c2ccd6 e4eaee ffffff")
    for k in range(8):
        a = Art(40, 44)
        a.paste(cloud(40, 30, 32, k / 8, colors=snow, seed=2), 0, 0)
        for i in range(9):
            y = 27 + (i * 5 + k * 2) % 16
            a.put(a.rect(8 + (i * 7) % 25 + (k + i) // 3 % 2, y, 1 + i % 2, 1 + i % 2), rgb("f4f8fa"))
        out.append(a)
    sheet("snow_far", out)
    out = []
    for k in range(8):
        a = Art(56, 30)
        for i, (x, y, w0) in enumerate(((6, 8, 32), (2, 12, 44), (8, 16, 42), (0, 20, 50), (10, 24, 34))):
            shift = round(math.sin(2 * math.pi * (k / 8 + i * 0.23)) * 2)
            m = a.round(x + 2 + shift, y, w0, 5, 2.4)
            a.tone(m, row("8c8890 aaa6a8 c8c2bc dcd6c8"), 0.75 - (a.y - y) / 9 - i * 0.07)
        for x in (24, 31):
            a.put(a.rect(x, 13, 2, 3), INK)
        a.outline(rgb("4a4450"))
        out.append(a)
    sheet("fog_far", out)
    out = []
    dark = row("17141f 262334 3a364c 544f68 7a748c")
    for k in range(8):
        a = Art(52, 64)
        top = cloud(52, 34, 46, k / 8, colors=dark, seed=4)
        a.paste(top, 0, 0)
        if k in (2, 3):
            pts = ((26, 30), (21, 40), (27, 41), (20, 56), (32, 38), (26, 37), (31, 30))
            a.put(a.shape(*pts), rgb("fff4b0" if k == 2 else "e3bb62"))
        for x in (20, 30):
            a.put(a.rect(x, 20, 4, 2), rgb("f8e6a4"))
        out.append(a)
    sheet("thunder_far", out)


def people():
    """Six of them, eight pictures each: 0 and 1 wait, 2 looks up, 3 holds out a hand, 4 to 7 are glad."""
    looks = (("a35340", "e0a87c", "3a2329", "skirt"), ("4a6078", "c98d62", "e8e0d0", "hat"), ("7a5b8c", "8a5a40", "2a1c20", "plain"),
             ("b88a3a", "e8b890", "8a4a2a", "small"), ("4f7a5a", "d8a078", "5a3a2c", "skirt"), ("8a3a4a", "a87050", "1c1820", "small"))
    out = []
    for coat, skin, hair, kind in looks:
        coat, skin, hair = rgb(coat), rgb(skin), rgb(hair)
        dark = tuple(int(c * 0.66) for c in coat)
        for k in range(8):
            a = Art(20, 26)
            tall = 13 if kind == "small" else 17
            glad = k >= 4
            up = (0, 2, 4, 1)[k - 4] if glad else 0
            foot = 24 - up
            head = foot - tall + (1 if k in (0, 1) else 0)
            step = (1, 0, -1, 0)[k - 4] if glad else 0
            a.put(a.rect(8 - (step == 1), foot - 4, 2, 4) | a.rect(11 + (step == -1), foot - 4, 2, 4), rgb("2b2229"))
            wide = 7 if kind == "skirt" else 6
            body = a.shape((8, head + 4), (13, head + 4), (10.5 + wide / 2, foot - 3), (10.5 - wide / 2, foot - 3))
            a.put(body, coat)
            a.put(body & (a.x >= 12), dark)
            a.put(a.rect(8, head, 5, 5), skin)
            a.put(a.rect(8, head - 1, 5, 2) | a.rect(7 if kind != "hat" else 8, head, 1, 3), hair)
            if kind == "hat":
                a.put(a.rect(6, head, 9, 1) | a.rect(8, head - 3, 5, 3), rgb("cbb58d"))
            if k in (2, 3) or glad:
                a.put(a.rect(12, head + 1, 1, 1), INK)
                if k in (2, 3):
                    a.put(a.rect(13, head + 1, 1, 1), skin)
            else:
                a.put(a.rect(12, head + 3, 1, 1), INK)
            arm = foot - tall + 6
            if k < 3:
                a.put(a.rect(7, arm, 1, 5), dark)
                a.put(a.rect(13, arm, 1, 5), dark)
            elif k == 3:
                a.put(a.rect(13, arm, 4, 1), dark)
                a.put(a.rect(16, arm - 1, 2, 1), skin)
                a.put(a.rect(7, arm, 1, 5), dark)
            else:
                s = (0, 1, 2, 1)[k - 4]
                for i in range(5):
                    a.put(a.rect(13 + i // 2, arm - i, 1, 1), dark)
                    a.put(a.rect(7 - i // 2, arm - i, 1, 1), dark)
                a.put(a.rect(15 + s // 2, arm - 5, 1, 1), skin)
                a.put(a.rect(5 - s // 2, arm - 5, 1, 1), skin)
            a.outline(rgb("2b1f28"))
            out.append(a)
    sheet("people", out, 8)


def main():
    small_things()
    queue()
    people()


if __name__ == "__main__":
    main()
