"""The keeper and those he fights. Each is a function that gives back joints, pieces and clips for glb.write.

A clip is a function of the tick, with the same numbers as the rules: they are read from feel.lua. Poses are strong and held long,
with little in between, for from eighteen metres above one sees poses and not movement."""
import re
from math import sqrt
from pathlib import Path

from exact import add, around, back, between, cos, length, mix, out, pitch, roll, sin, soft, sub, then, times, towards, turn, turned, unit
from shapes import box, loft, moved, ring, rough, shaded, spike, stone, tube, varied

FEEL = (Path(__file__).resolve().parent.parent / "feel.lua").read_text(encoding="utf-8")
PLAIN = ("plain", None)


def feel(table, name):
    """One number of feel.lua, so that a clip is as long as the rules say."""
    body = re.search(r"^feel\." + table + r" = \{(.*?)^\}", FEEL, re.S | re.M)[1]
    return float(re.search(r"\b" + name + r" = (-?[\d.]+)", body)[1])


def hit_number(row, name):
    lines = re.findall(r"\{ windup.*?\}", re.search(r"^feel\.hits = \{(.*?)^\}", FEEL, re.S | re.M)[1], re.S)
    return float(re.search(r"\b" + name + r" = (-?[\d.]+)", lines[row - 1])[1])


class Pose:
    """How a skeleton stands: what is set here is relative to the parent, and `where` says where a joint is in the end."""

    def __init__(self, joints):
        self.joints, self.set = joints, {}

    def lean(self, joint, way, move=(0.0, 0.0, 0.0)):
        self.set[joint] = (add(self.joints[joint][1], move), way)

    def where(self, joint):
        parent, at = self.joints[joint]
        at, way = self.set.get(joint, (at, (0.0, 0.0, 0.0, 1.0)))
        if parent is None:
            return at, way
        outer, turn_ = self.where(parent)
        return add(outer, turned(turn_, at)), then(turn_, way)

    def put(self, joint, at, way):
        """Where it shall be in the figure, whatever its parent does."""
        parent = self.joints[joint][0]
        if parent:
            outer, turn_ = self.where(parent)
            at, way = turned(back(turn_), sub(at, outer)), then(back(turn_), way)
        self.set[joint] = (at, way)

    def limb(self, upper, lower, target, bend, foot=None):
        """Two bones that hang down (-y) at rest reach for a point. bend: the side to which the elbow or knee goes."""
        parent, at = self.joints[upper]
        outer, turn_ = self.where(parent)
        start = add(outer, turned(turn_, at))
        a, b = length(self.joints[lower][1]), self.reach[lower]
        way = sub(target, start)
        far = max(abs(a - b) + 0.01, min(a + b - 0.002, length(way)))
        way = unit(way)
        along = (a * a - b * b + far * far) / (2 * far)
        aside = sqrt(max(0.0, a * a - along * along))
        side = sub(bend, times(way, bend[0] * way[0] + bend[1] * way[1] + bend[2] * way[2]))
        elbow = add(start, add(times(way, along), times(unit(side), aside)))
        end = add(start, times(way, far))
        first = towards((0.0, -1.0, 0.0), sub(elbow, start))
        self.put(upper, start, first)
        self.put(lower, elbow, then(towards(sub(elbow, start), sub(end, elbow)), first))
        if foot:
            self.put(foot, end, self.where(parent)[1] if foot == "none" else (0.0, 0.0, 0.0, 1.0))
        return end

    reach = {}


def clips_of(joints, reach, poses):
    """poses: name -> (ticks, function(pose, tick))."""
    def one(fill):
        def at(tick):
            pose = Pose(joints)
            pose.reach = reach
            fill(pose, tick)
            return pose.set
        return at
    return [(name, 2 * int((ticks + 1) // 2), one(fill)) for name, (ticks, fill) in poses.items()]


def step(part, stride, lift, stands=0.55):
    """Where a foot is in its circle: on the ground from front to back, then through the air to the front. part: 0 to 1."""
    part %= 1
    if part < stands:
        return stride / 2 - stride * part / stands, 0.0
    air = (part - stands) / (1 - stands)
    return -stride / 2 + stride * soft(air), lift * sin(180 * air)


# ---- the keeper: a hood, a cloak and a long staff with a lamp ----
STAFF = 1.95


def keeper():
    cloak, light, dark, wood, iron = "#3458a8", "#5580d8", "#1b2338", "#4a5262", "#3a4252"
    joints = {
        "root": (None, (0.0, 0.0, 0.0)), "hips": ("root", (0.0, 0.8, 0.0)), "skirt": ("hips", (0.0, 0.05, 0.0)), "chest": ("hips", (0.0, 0.14, 0.0)),
        "head": ("chest", (0.0, 0.42, 0.03)), "cape": ("chest", (0.0, 0.36, -0.13)), "tail": ("cape", (0.0, -0.46, -0.03)),
        "arm.l": ("chest", (0.21, 0.3, 0.0)), "fore.l": ("arm.l", (0.0, -0.3, 0.0)), "arm.r": ("chest", (-0.21, 0.3, 0.0)), "fore.r": ("arm.r", (0.0, -0.3, 0.0)),
        "leg.l": ("hips", (0.11, -0.04, 0.0)), "shin.l": ("leg.l", (0.0, -0.36, 0.0)), "leg.r": ("hips", (-0.11, -0.04, 0.0)), "shin.r": ("leg.r", (0.0, -0.36, 0.0)),
        "staff": ("root", (0.3, 0.05, 0.1)), "lamp": ("staff", (0.0, STAFF - 0.14, 0.0)),
    }
    reach = {"fore.l": 0.3, "fore.r": 0.3, "shin.l": 0.36, "shin.r": 0.36}
    pieces = []

    def on(joint, piece, seed=1):
        pieces.append((varied(piece, 0.07, seed), PLAIN, joint))

    skirt = [ring(0.14, 0.17, 0.14, 9), ring(-0.02, 0.21, 0.18, 9), ring(-0.28, 0.29, 0.27, 9), ring(-0.54, 0.38, 0.36, 9)]
    skirt[3] = [(x, y + (0.07 if k % 2 else -0.03), z) for k, (x, y, z) in enumerate(skirt[3])]               # a ragged hem
    on("skirt", shaded(loft(skirt, cloak), -0.5, 0.1, 0.45), 2)
    on("hips", loft([ring(0.02, 0.2, 0.17, 9), ring(0.1, 0.2, 0.17, 9)], dark), 3)                              # the belt
    on("chest", shaded(loft([ring(-0.02, 0.17, 0.14, 8), ring(0.2, 0.22, 0.17, 8), ring(0.36, 0.19, 0.15, 8), ring(0.44, 0.09, 0.09, 8)], cloak), -0.1, 0.4, 0.7), 4)
    collar = [ring(0.1, 0.36, 0.3, 10, z=-0.02), ring(0.28, 0.29, 0.23, 10, z=-0.01), ring(0.45, 0.13, 0.13, 10)]
    collar[0] = [(x, y + (0.05 if k % 2 else -0.04), z) for k, (x, y, z) in enumerate(collar[0])]
    on("chest", shaded(loft(collar, light), 0.05, 0.4, 0.62), 5)
    on("head", shaded(loft([ring(-0.05, 0.14, 0.14, 8), ring(0.07, 0.235, 0.23, 8, z=0.01), ring(0.22, 0.25, 0.25, 8, z=0.0), ring(0.36, 0.18, 0.19, 8, z=-0.05),
                            ring(0.47, 0.08, 0.09, 8, z=-0.14), ring(0.52, 0.015, 0.02, 8, z=-0.24)], light), -0.1, 0.3, 0.72), 6)
    on("head", moved(loft([ring(-0.12, 0.09, 0.07, 6), ring(0.0, 0.165, 0.1, 6), ring(0.13, 0.1, 0.06, 6)], "#070911"), (0, 0.13, 0.2), pitch(-8)), 7)    # nobody sees his face
    for side in (-1, 1):
        on("head", box((side * 0.062 - 0.022, 0.13, 0.27), (side * 0.062 + 0.022, 0.155, 0.312), "#b9d4ff"), 8)
    on("cape", shaded(loft([[(0.17, 0.0, 0.02), (0.17, 0.0, -0.04), (-0.17, 0.0, -0.04), (-0.17, 0.0, 0.02)],
                            [(0.27, -0.48, 0.03), (0.25, -0.48, -0.05), (-0.25, -0.48, -0.05), (-0.27, -0.48, 0.03)]], cloak), -0.5, 0, 0.62), 9)
    for k, (long, next_) in enumerate(((0.3, 0.42), (0.42, 0.31), (0.31, 0.45), (0.45, 0.28))):               # one cloth with a torn end
        x0, x1 = -0.26 + 0.13 * k, -0.13 + 0.13 * k
        on("tail", shaded(loft([[(x1, 0.03, 0.02), (x1, 0.03, -0.04), (x0, 0.03, -0.04), (x0, 0.03, 0.02)],
                                [(x1 * 1.12, -next_, 0.0), (x1 * 1.12, -next_, -0.03), (x0 * 1.12, -long, -0.03), (x0 * 1.12, -long, 0.0)]], cloak), -0.45, 0.02, 0.4, 0.66), 10 + k)
    for side in ("l", "r"):
        on(f"arm.{side}", tube((0, 0.03, 0), (0, -0.31, 0), 0.085, 0.075, cloak, 6), 14)
        on(f"fore.{side}", shaded(loft([ring(-0.24, 0.115, 0.115, 6), ring(-0.1, 0.085, 0.085, 6), ring(0.02, 0.07, 0.07, 6)], light), -0.3, 0.02, 0.6, 0.9), 15)
        on(f"fore.{side}", box((-0.05, -0.34, -0.05), (0.05, -0.23, 0.05), dark), 16)
        on(f"leg.{side}", tube((0, 0, 0), (0, -0.37, 0), 0.085, 0.07, dark, 5), 17)
        on(f"shin.{side}", tube((0, 0.02, 0), (0, -0.3, 0), 0.075, 0.075, "#333c50", 6), 18)
        on(f"shin.{side}", box((-0.07, -0.4, -0.08), (0.07, -0.27, 0.15), "#333c50", 0.8), 19)
    on("staff", tube((0, 0, 0), (0, STAFF - 0.3, 0), 0.032, 0.036, wood, 5), 20)
    on("staff", tube((0, 0.55, 0), (0, 0.72, 0), 0.044, 0.044, iron, 5), 21)
    top = STAFF - 0.3
    on("staff", loft([ring(top, 0.05, 0.05, 6), ring(top + 0.05, 0.13, 0.13, 6), ring(top + 0.08, 0.13, 0.13, 6)], iron), 22)       # the lantern
    for k in range(3):
        x, z = 0.115 * cos(k * 120 + 30), 0.115 * sin(k * 120 + 30)
        on("staff", tube((x, top + 0.07, z), (x, top + 0.3, z), 0.016, 0.016, iron, 4), 23)
    on("staff", loft([ring(top + 0.29, 0.15, 0.15, 6), ring(top + 0.33, 0.13, 0.13, 6), ring(top + 0.44, 0.02, 0.02, 6)], iron), 24)

    def stand(p, lean, high, staff_turn, staff_pitch, grip, feet, both=0.0, blow=0.0, look=0.0, swing=0.0):
        """lean: degrees forwards. high: 1 as he is, less when he crouches. The staff: beside the way he looks, 0 upright, 90 level,
        grip metres above the ground. feet: (x, y, z) of both. both: how much the other hand holds it, too. blow: how the wind of his
        way lifts the cloak. swing: how he turns in the hips."""
        level = abs(sin(staff_pitch))
        x, z = sin(staff_turn), cos(staff_turn)
        p.lean("root", turn(0))
        p.lean("hips", then(turn(swing * 0.4), pitch(lean * 0.45)), (0.0, 0.8 * (high - 1), -0.1 * sin(lean)))
        p.lean("chest", then(turn(swing * 0.6), pitch(lean * 0.55)))
        p.lean("head", then(turn(-swing * 0.7 + look), pitch(-lean * 0.55 - 4)))
        p.lean("skirt", pitch(-lean * 0.3 + blow * 0.35))
        p.lean("cape", pitch(8 + max(0.0, -lean * 0.4) + blow * 0.8))
        p.lean("tail", pitch(4 + blow * 0.5))
        at = (mix(0.42, x * 0.12, level), grip, mix(0.14, z * 0.12, level))
        way = then(turn(staff_turn), pitch(staff_pitch))
        p.put("staff", at, way)
        p.lean("lamp", then(pitch(-staff_pitch)))                                    # the flame stands upright, however the staff is held
        first = add(at, turned(way, (0.0, mix(1.0 - grip, 0.62, level), 0.0)))
        second = add(at, turned(way, (0.0, mix(0.7, 0.22, level), 0.0)))
        chest, facing = p.where("chest")
        p.limb("arm.l", "fore.l", first, turned(facing, (0.7, -0.5, -0.5)))
        rest = add(chest, turned(facing, (-0.3, -0.12, 0.12 - swing * 0.008)))
        p.limb("arm.r", "fore.r", between(rest, second, both), turned(facing, (-0.7, -0.5, -0.5)))
        for side, foot in zip("lr", feet):
            p.limb(f"leg.{side}", f"shin.{side}", (foot[0], foot[1] + 0.05, foot[2]), (0.0, 0.0, 1.0))

    WAIT = ((0.13, 0.0, 0.08), (-0.14, 0.0, -0.08))
    WIDE = ((0.17, 0.0, 0.26), (-0.18, 0.0, -0.26))

    def idle(p, t):
        breath = sin(t * 3)
        stand(p, 2 + breath, 1 + 0.012 * breath, 72, 13, 0.12, WAIT, blow=3 * sin(t * 3 - 60))

    def run(p, t):
        part, bob = t / 28, sin(t * 360 / 14 - 40)
        feet = []
        for shift, x in ((0.0, 0.1), (0.5, -0.1)):
            z, y = step(part + shift, 0.95, 0.24, 0.33)
            feet.append((x, y, z - 0.06))
        stand(p, 17, 0.98 + 0.03 * bob, 52, 32 + 3 * bob, 0.24 + 0.03 * bob, feet, blow=30 + 8 * sin(t * 360 / 14), swing=11 * sin(t * 360 / 28))

    def dash(p, t):
        a = out(t / 4)
        stand(p, mix(17, 46, a), mix(0.95, 0.84, a), 180, 62, 0.7, ((0.12, mix(0.0, 0.1, a), 0.5 * a), (-0.12, 0.16 * a, -0.62 * a)), blow=52 * a, both=0.0)

    def flat(row, side):
        windup, active, recover, loose = (hit_number(row, n) for n in ("windup", "active", "recover", "loose"))

        def hit(p, t):
            swung = t - windup
            if swung <= 0:
                b = out(t / windup)
                stand(p, -7 * b, 1 - 0.07 * b, side * mix(60, 130, b), 86, 0.72, WIDE if side > 0 else tuple((-x, y, z) for x, y, z in WIDE),
                      both=1, blow=6, swing=side * 34 * b)
            else:
                d = around(swung / (active + 1))
                r = soft((swung - active - loose) / (recover - loose))
                at = side * mix(130, -90, d)
                stand(p, 18 * (1 - r), mix(0.93, 0.98, r), at, mix(86, 60, r), 0.72, (WIDE if side > 0 else tuple((-x, y, z) for x, y, z in WIDE)),
                      both=1 - r, blow=mix(26, 6, swung / 12), swing=side * mix(34, -38, d) * (1 - 0.6 * r))
        return windup + active + recover, hit

    def heavy():
        windup, active, recover, loose = (hit_number(3, n) for n in ("windup", "active", "recover", "loose"))

        def hit(p, t):
            swung = t - windup
            if swung <= 0:
                b = out(t / windup)
                stand(p, -18 * b, 1 + 0.03 * b, 0, mix(20, -58, b), mix(0.3, 1.05, b), ((0.15, 0.0, 0.2), (-0.16, 0.0, -0.24)), both=b, blow=4)
            else:
                d = out(swung / 3)
                r = soft((swung - active - loose) / (recover - loose))
                stand(p, mix(-18, 40, d) * (1 - r), mix(1.03, 0.76, d) + 0.22 * r, 0, mix(-58, 100, d) - 60 * r, mix(1.05, 0.5, d) - 0.2 * r,
                      ((0.17, 0.0, mix(0.2, 0.5, d) - 0.3 * r), (-0.17, 0.0, -0.36)), both=1 - r, blow=mix(44, 8, swung / 16))
        return windup + active + recover, hit

    def throw(p, t):
        windup = feel("ember", "windup")
        d = out((t - windup) / 4)
        stand(p, mix(-14, 24, d), mix(1.0, 0.94, d), 10, mix(-38, 74, d), mix(0.85, 0.62, d), WIDE, both=0.6, blow=mix(4, 24, d), swing=mix(26, -22, d))

    def hurt(p, t):
        a = 1 - out(t / 16)
        stand(p, -34 * a, 1 - 0.1 * a, 40, mix(12, 38, a), 0.16, ((0.2, 0.0, 0.3 * a + 0.05), (-0.18, 0.0, -0.12)), blow=-6 * a, look=16 * a)

    def die(p, t):
        knees, down = out(t / 14), soft((t - 14) / 16)
        stand(p, mix(10, 24, knees) + 58 * down, mix(1.0, 0.5, knees) - 0.24 * down, 70, mix(10, 92, out((t - 6) / 20)), mix(0.12, 0.05, down),
              ((0.14, 0.0, -0.1 - 0.3 * knees), (-0.15, 0.0, -0.2 - 0.3 * knees)), blow=mix(20, -6, t / 30))

    return joints, pieces, clips_of(joints, reach, {
        "idle": (120, idle), "run": (28, run), "dash": (feel("keeper", "dash"), dash), "hit1": flat(1, 1), "hit2": flat(2, -1), "hit3": heavy(),
        "throw": (feel("ember", "windup") + feel("ember", "recover"), throw), "hurt": (16, hurt), "die": (40, die)})


# ---- the husk: thin and bent, one arm hangs, the other one strikes ----
def husk():
    bone, pale, limb, dark = "#74869c", "#9aaabc", "#5f7188", "#262d3a"
    joints = {
        "root": (None, (0.0, 0.0, 0.0)), "hips": ("root", (0.0, 0.76, 0.0)), "chest": ("hips", (0.0, 0.16, 0.0)), "head": ("chest", (0.0, 0.46, 0.08)),
        "jaw": ("head", (0.0, 0.02, 0.05)),
        "arm.l": ("chest", (0.24, 0.36, 0.0)), "fore.l": ("arm.l", (0.0, -0.42, 0.0)), "claw": ("fore.l", (0.0, -0.48, 0.0)),
        "arm.r": ("chest", (-0.22, 0.36, 0.0)), "fore.r": ("arm.r", (0.0, -0.34, 0.0)),
        "leg.l": ("hips", (0.12, -0.02, 0.0)), "shin.l": ("leg.l", (0.0, -0.38, 0.0)), "leg.r": ("hips", (-0.12, -0.02, 0.0)), "shin.r": ("leg.r", (0.0, -0.38, 0.0)),
    }
    reach = {"fore.l": 0.48, "fore.r": 0.4, "shin.l": 0.38, "shin.r": 0.38}
    pieces = []

    def on(joint, piece, seed=1):
        pieces.append((varied(rough(piece, 0.012, seed), 0.09, seed), PLAIN, joint))

    on("hips", loft([ring(-0.08, 0.11, 0.09, 6), ring(0.04, 0.16, 0.11, 6), ring(0.14, 0.08, 0.07, 6)], limb), 1)
    for k, (x, z, long) in enumerate(((0.09, 0.1, 0.34), (-0.06, 0.11, 0.42), (0.0, -0.11, 0.46), (0.13, -0.05, 0.3), (-0.14, -0.04, 0.36))):        # what is left of a coat
        on("hips", shaded(loft([[(x + 0.075, 0.03, z + 0.02), (x + 0.075, 0.03, z - 0.02), (x - 0.075, 0.03, z - 0.02), (x - 0.075, 0.03, z + 0.02)],
                                [(x + 0.03, -long, z * 1.7 + 0.01), (x + 0.03, -long, z * 1.7 - 0.01), (x - 0.03, -long, z * 1.7 - 0.01), (x - 0.03, -long, z * 1.7 + 0.01)]], dark), -0.5, 0, 0.5), 2 + k)
    on("chest", loft([ring(-0.08, 0.06, 0.055, 6), ring(0.12, 0.07, 0.065, 6), ring(0.4, 0.08, 0.08, 6)], limb), 8)          # the spine
    for k, (y, wide) in enumerate(((0.1, 0.15), (0.2, 0.19), (0.3, 0.215))):                                                 # ribs
        on("chest", loft([ring(y - 0.032, wide * 0.94, wide * 0.68, 7, z=0.01), ring(y + 0.012, wide, wide * 0.74, 7, z=0.01), ring(y + 0.036, wide * 0.8, wide * 0.55, 7, z=0.01)], bone), 9 + k)
    on("chest", loft([ring(0.33, 0.24, 0.12, 6), ring(0.4, 0.27, 0.13, 6), ring(0.47, 0.1, 0.09, 6)], bone), 13)             # shoulders
    for k, (y, long) in enumerate(((0.14, 0.12), (0.27, 0.17), (0.4, 0.2))):
        on("chest", spike((0, y, -0.1), (0, y + 0.08, -0.1 - long), 0.035, pale), 14 + k)
    on("head", loft([ring(-0.02, 0.075, 0.08, 7, z=-0.02), ring(0.08, 0.14, 0.15, 7, z=0.01), ring(0.2, 0.155, 0.165, 7), ring(0.3, 0.1, 0.12, 7, z=-0.02)], pale), 18)
    for side in (-1, 1):
        on("head", box((side * 0.062 - 0.036, 0.11, 0.1), (side * 0.062 + 0.036, 0.185, 0.166), "#0b0d13"), 19)
        on("head", spike((side * 0.09, 0.24, -0.04), (side * 0.17, 0.42, -0.16), 0.036, limb), 20)                           # as if it had a crown once
    on("jaw", box((-0.065, -0.1, -0.02), (0.065, -0.015, 0.1), pale, 1.0, 0.02), 21)
    on("arm.l", tube((0, 0.03, 0), (0, -0.43, 0), 0.052, 0.042, bone, 5), 22)
    on("fore.l", tube((0, 0.02, 0), (0, -0.46, 0), 0.046, 0.062, bone, 5), 23)
    on("claw", loft([ring(-0.09, 0.05, 0.05, 6), ring(-0.02, 0.095, 0.08, 6), ring(0.06, 0.05, 0.05, 6)], limb), 24)
    for k, (x, z) in enumerate(((-0.075, 0.03), (-0.025, 0.07), (0.03, 0.07), (0.08, 0.02))):
        on("claw", spike((x * 0.8, -0.05, z * 0.8), (x * 1.7, -0.34, z * 2.4), 0.028, pale), 25 + k)
    on("arm.r", tube((0, 0.03, 0), (0, -0.35, 0), 0.044, 0.036, bone, 5), 30)
    on("fore.r", tube((0, 0.02, 0), (0, -0.36, 0), 0.036, 0.03, bone, 5), 31)
    on("fore.r", spike((0, -0.34, 0), (0.03, -0.5, 0.04), 0.03, limb), 32)
    for side in ("l", "r"):
        on(f"leg.{side}", tube((0, 0.02, 0), (0, -0.39, 0), 0.06, 0.045, bone, 5), 33)
        on(f"shin.{side}", tube((0, 0.03, 0), (0, -0.37, 0), 0.05, 0.034, bone, 5), 34)
        on(f"shin.{side}", box((-0.045, -0.42, -0.05), (0.045, -0.35, 0.15), limb, 0.75), 35)

    def stand(p, lean, side, arm, feet, low=0.0, jaw=0.0, wide=0.0, twist=0.0):
        """arm: 180 hangs down, 0 points up, 90 forwards. low: metres that it goes down in the knees."""
        p.lean("root", turn(0))
        p.lean("hips", then(turn(twist * 0.4), pitch(lean * 0.4), roll(side * 0.6)), (0.0, -low, -0.18 * sin(lean)))
        p.lean("chest", then(turn(twist * 0.6), pitch(lean * 0.6), roll(side * 0.6)))
        p.lean("head", then(pitch(-lean * 0.62 + 6), roll(-side * 0.8)))
        p.lean("jaw", pitch(jaw))
        chest, facing = p.where("chest")
        shoulder = add(chest, turned(facing, joints["arm.l"][1]))
        way = (sin(16 + wide) * 0.8, cos(arm), sin(arm))
        far = mix(0.86, 0.8, wide / 40)
        p.limb("arm.l", "fore.l", add(shoulder, times(unit(way), far)), turned(facing, (0.8, -0.1, -0.6)))
        p.lean("claw", pitch(mix(-20, 24, jaw / 30)))
        other = add(chest, turned(facing, joints["arm.r"][1]))
        p.limb("arm.r", "fore.r", add(other, (-0.1, -0.66, 0.02 + 0.2 * sin(lean) + 0.01 * side)), (-0.5, 0.0, -1.0))
        for name, foot in zip("lr", feet):
            p.limb(f"leg.{name}", f"shin.{name}", (foot[0], foot[1] + 0.05, foot[2]), (0.2 if name == "l" else -0.2, 0.0, 1.0))

    WAIT = ((0.17, 0.0, 0.1), (-0.16, 0.0, -0.1))
    WIDE = ((0.2, 0.0, 0.3), (-0.2, 0.0, -0.3))

    def idle(p, t):
        breath = sin(t * 4)
        stand(p, 28 + 2 * breath, 3 * sin(t * 2), 166 + 3 * breath, WAIT, 0.05 + 0.01 * breath, 6)

    def run(p, t):                                          # it drags one leg
        a = t * 360 / 30
        z1, y1 = step(t / 30, 0.8, 0.2, 0.5)
        z2, y2 = step(t / 30 + 0.46, 0.66, 0.08, 0.4125)
        stand(p, 32 + 5 * sin(2 * a), 10 * sin(a), 156 + 16 * sin(a), ((0.13, y1, z1), (-0.15, y2, z2)), 0.07 + 0.035 * sin(2 * a), 10, twist=12 * sin(a))

    def rise(p, t):
        up = out(t / feel("husk", "arrive"))
        stand(p, mix(64, 26, up), 0, mix(60, 168, up), WAIT, mix(0.3, 0.05, up), mix(30, 6, up), wide=30 * (1 - up))

    def announce(p, t):
        up = out(t / 12)
        tremble = 2.5 * sin(t * 90) * max(0.0, (t - 14) / 16)
        stand(p, mix(28, -20, up), mix(0, -6, up), mix(164, -26, up) + tremble, WIDE, mix(0.05, 0.1, up), mix(6, 30, up), wide=24 * up, twist=mix(0, 26, up))

    def attack(p, t):
        rest = feel("husk", "rest")
        down, home = out(t / 4), soft((t - rest * 0.6) / (rest * 0.4))
        stand(p, mix(mix(-20, 62, down), 28, home), mix(-6, 0, down), mix(mix(-26, 138, down), 166, home), WIDE,
              mix(mix(0.1, 0.24, down), 0.05, home), mix(mix(30, 0, down), 6, home), wide=12 * (1 - home), twist=mix(mix(26, -24, down), 0, home))

    def hurt(p, t):
        a = 1 - out(t / 24)
        stand(p, 28 - 66 * a, 15 * a, 164 - 100 * a, ((0.22, 0.0, 0.24 * a), (-0.18, 0.0, -0.2)), 0.06 + 0.06 * a, 6 + 28 * a, wide=34 * a, twist=-22 * a)

    def die(p, t):
        a = out(t / 14)
        stand(p, mix(-30, 78, a), 12 * a, mix(100, 150, a), ((0.2, 0.0, 0.1), (-0.2, 0.0, -0.2)), 0.08 + 0.44 * a, 34)

    return joints, pieces, clips_of(joints, reach, {
        "idle": (90, idle), "run": (30, run), "rise": (feel("husk", "arrive"), rise), "announce": (feel("husk", "announce"), announce),
        "attack": (feel("husk", "rest"), attack), "hurt": (40, hurt), "die": (18, die)})


# ---- the spitter: round, with a head that is too large and a mouth that glows ----
def spitter():
    bone, pale, limb, dark = "#8797a8", "#b7c4d0", "#66768a", "#10131b"
    joints = {
        "root": (None, (0.0, 0.0, 0.0)), "body": ("root", (0.0, 0.42, 0.0)), "head": ("body", (0.0, 0.3, 0.06)), "jaw": ("head", (0.0, 0.1, -0.12)),
        "mouth": ("head", (0.0, 0.17, 0.26)),
        "leg.l": ("body", (0.26, -0.1, 0.02)), "shin.l": ("leg.l", (0.0, -0.19, 0.0)), "leg.r": ("body", (-0.26, -0.1, 0.02)), "shin.r": ("leg.r", (0.0, -0.19, 0.0)),
    }
    reach = {"shin.l": 0.19, "shin.r": 0.19}
    pieces = []

    def on(joint, piece, seed=1):
        pieces.append((varied(rough(piece, 0.018, seed), 0.09, seed), PLAIN, joint))

    on("body", shaded(loft([ring(-0.3, 0.2, 0.2, 9), ring(-0.14, 0.42, 0.4, 9), ring(0.08, 0.46, 0.44, 9), ring(0.28, 0.32, 0.32, 9), ring(0.38, 0.14, 0.16, 9)], bone), -0.3, 0.2, 0.55), 1)
    # The head is one large bowl with a lid: whoever sees it from above sees where it looks.
    on("head", loft([ring(0.12, 0.45, 0.45, 10), ring(0.28, 0.5, 0.49, 10), ring(0.46, 0.42, 0.42, 10, z=-0.03), ring(0.6, 0.2, 0.22, 10, z=-0.07)], pale), 2)
    on("jaw", loft([ring(-0.2, 0.2, 0.2, 10, z=0.1), ring(-0.09, 0.4, 0.4, 10, z=0.12), ring(-0.01, 0.45, 0.44, 10, z=0.13)], bone), 3)
    on("head", loft([ring(0.06, 0.34, 0.34, 8), ring(0.14, 0.38, 0.38, 8)], dark), 4)                                        # the throat
    for k in range(7):
        a = -90 + (k - 3) * 22
        x, z = 0.42 * cos(a), -0.42 * sin(a)
        on("head", spike((x, 0.15, z), (x * 0.98, 0.02, z * 0.98), 0.036, "#dfe6ee"), 5 + k)
    for side in (-1, 1):
        on("head", box((side * 0.27 - 0.055, 0.29, 0.3), (side * 0.27 + 0.055, 0.37, 0.42), dark), 12)
    for k, (x, y, z, long) in enumerate(((0.0, 0.52, -0.22, 0.34), (0.24, 0.44, -0.2, 0.24), (-0.24, 0.44, -0.2, 0.26), (0.0, 0.3, -0.42, 0.26))):
        on("head", spike((x, y, z), (x * 1.6, y + long * 0.75, z - long * 0.8), 0.08, limb, 5), 13 + k)                       # cold chimneys
    for side in ("l", "r"):
        on(f"leg.{side}", tube((0, 0.06, 0), (0, -0.2, 0), 0.12, 0.09, limb, 6), 18)
        on(f"shin.{side}", loft([ring(-0.21, 0.13, 0.15, 6, z=0.04), ring(-0.12, 0.1, 0.12, 6, z=0.02), ring(0.02, 0.08, 0.08, 6)], limb), 19)

    def stand(p, lean, side, open_, feet, low=0.0, swell=0.0):
        p.lean("root", turn(0))
        p.lean("body", then(pitch(lean * 0.5), roll(side * 0.7)), (0.0, -low, 0.0))
        p.lean("head", then(pitch(lean * 0.6 - open_ * 0.4), roll(side * 0.5)), (0.0, 0.05 * swell, 0.04 * swell))
        p.lean("jaw", pitch(open_))
        for name, foot in zip("lr", feet):
            p.limb(f"leg.{name}", f"shin.{name}", (foot[0], foot[1] + 0.03, foot[2]), (0.4 if name == "l" else -0.4, 0.0, 1.0))

    WAIT = ((0.28, 0.0, 0.06), (-0.28, 0.0, 0.0))

    def idle(p, t):
        breath = sin(t * 4)
        stand(p, 5 + 2 * breath, 2 * sin(t * 2), 5 + 3 * breath, WAIT, 0.02 * breath, breath)

    def run(p, t):
        a = t * 360 / 24
        z1, y1 = step(t / 24, 0.46, 0.13, 0.48)
        z2, y2 = step(t / 24 + 0.5, 0.46, 0.13, 0.48)
        stand(p, 8 + 4 * sin(2 * a), 11 * sin(a), 6 + 4 * sin(2 * a), ((0.27, y1, z1), (-0.27, y2, z2)), -0.03 * abs(sin(a)))

    def rise(p, t):
        up = out(t / feel("spitter", "arrive"))
        stand(p, mix(-30, 5, up), 0, mix(40, 5, up), WAIT, mix(0.1, 0, up))

    def announce(p, t):
        up = out(t / 14)
        stand(p, mix(6, -30, up), 1.5 * sin(t * 90) * up, mix(5, 44, up), ((0.32, 0.0, 0.16), (-0.32, 0.0, -0.1)), mix(0, 0.07, up), 1.4 * up)

    def attack(p, t):
        rest = feel("spitter", "rest")
        down, home = out(t / 3), out(t / rest)
        stand(p, mix(mix(-30, 46, down), 6, home), 0, mix(48, 5, soft(t / 20)), ((0.32, 0.0, 0.16), (-0.32, 0.0, -0.1)), mix(0.1, 0, home), 1 - home)

    def hurt(p, t):
        a = 1 - out(t / 30)
        stand(p, -46 * a + 5, 17 * a, 5 + 30 * a, ((0.32, 0.0, 0.2 * a), (-0.3, 0.0, 0.0)), 0.04 * a)

    def die(p, t):
        a = out(t / 14)
        stand(p, mix(-30, 24, a), 20 * a, mix(20, 60, a), ((0.36, 0.0, 0.1), (-0.36, 0.0, 0.0)), 0.2 * a)

    return joints, pieces, clips_of(joints, reach, {
        "idle": (90, idle), "run": (24, run), "rise": (feel("spitter", "arrive"), rise), "announce": (feel("spitter", "announce"), announce),
        "attack": (feel("spitter", "rest"), attack), "hurt": (40, hurt), "die": (18, die)})


# ---- the warden: wide, with a shield of stone that it lifts over its head ----
def warden():
    rock, light, limb, dark, slab = "#76869a", "#9aa9ba", "#5d6c80", "#12151d", "#64748a"
    joints = {
        "root": (None, (0.0, 0.0, 0.0)), "hips": ("root", (0.0, 0.78, 0.0)), "chest": ("hips", (0.0, 0.2, 0.0)), "head": ("chest", (0.0, 0.92, 0.14)),
        "arm.l": ("chest", (0.72, 0.72, 0.0)), "fore.l": ("arm.l", (0.0, -0.56, 0.0)), "arm.r": ("chest", (-0.72, 0.72, 0.0)), "fore.r": ("arm.r", (0.0, -0.56, 0.0)),
        "leg.l": ("hips", (0.32, -0.02, 0.0)), "shin.l": ("leg.l", (0.0, -0.36, 0.0)), "leg.r": ("hips", (-0.32, -0.02, 0.0)), "shin.r": ("leg.r", (0.0, -0.36, 0.0)),
        "shield": ("root", (0.0, 1.0, 0.95)),
    }
    reach = {"fore.l": 0.56, "fore.r": 0.56, "shin.l": 0.36, "shin.r": 0.36}
    pieces = []

    def on(joint, piece, seed=1):
        pieces.append((varied(rough(piece, 0.02, seed), 0.1, seed), PLAIN, joint))

    on("hips", loft([ring(-0.18, 0.36, 0.26, 8), ring(0.1, 0.46, 0.32, 8), ring(0.24, 0.42, 0.3, 8)], limb), 1)
    for k, x in enumerate((-0.27, 0.0, 0.27)):                                                                               # plates in front and behind
        for z in (0.27, -0.31):
            on("hips", box((x - 0.12, -0.42, z - 0.03), (x + 0.12, 0.06, z + 0.05), dark if x else limb, 1.0, 0.03), 2 + k)
    on("chest", shaded(loft([ring(0.0, 0.44, 0.31, 8), ring(0.3, 0.62, 0.42, 8), ring(0.66, 0.74, 0.47, 8), ring(0.92, 0.5, 0.36, 8), ring(0.98, 0.26, 0.24, 8)], rock), 0, 0.8, 0.6), 6)
    for side in (-1, 1):
        on("chest", rough(moved(stone(0.62, 0.46, 0.66, light, 7 + side, 7), (side * 0.68, 0.66, 0.0), roll(side * -14)), 0.02, 8), 9)          # shoulders like boulders
    for k, (x, y, z) in enumerate(((0.2, 0.62, -0.42), (-0.24, 0.5, -0.42), (0.0, 0.82, -0.36))):
        on("chest", spike((x, y, z), (x * 1.3, y + 0.3, z - 0.24), 0.11, limb, 5), 11 + k)
    on("head", loft([ring(-0.06, 0.17, 0.18, 7), ring(0.12, 0.24, 0.25, 7, z=0.02), ring(0.3, 0.2, 0.22, 7), ring(0.4, 0.09, 0.1, 7, z=-0.03)], light), 15)
    on("head", box((-0.15, 0.1, 0.18), (0.15, 0.17, 0.285), dark), 16)                                                      # a slit to look through
    on("head", box((-0.035, 0.12, 0.17), (0.035, 0.44, 0.25), rock, 0.7), 17)
    for side in ("l", "r"):
        on(f"arm.{side}", tube((0, 0.08, 0), (0, -0.56, 0), 0.19, 0.16, limb, 6), 18)
        on(f"fore.{side}", loft([ring(-0.52, 0.21, 0.21, 7), ring(-0.2, 0.23, 0.23, 7), ring(0.06, 0.15, 0.15, 7)], rock), 19)
        on(f"fore.{side}", rough(box((-0.17, -0.74, -0.17), (0.17, -0.48, 0.17), limb, 1.0, 0.05), 0.02, 3), 20)
        on(f"leg.{side}", tube((0, 0.05, 0), (0, -0.36, 0), 0.22, 0.19, limb, 6), 21)
        on(f"shin.{side}", loft([ring(-0.42, 0.27, 0.3, 7, z=0.05), ring(-0.26, 0.23, 0.24, 7, z=0.02), ring(0.04, 0.19, 0.19, 7)], rock), 22)
    # The shield lies on its back here: its face looks up, and what is towards the warden is below.
    rim = [(0.8, 0.34), (0.8, -0.34), (0.5, -0.66), (-0.5, -0.66), (-0.8, -0.34), (-0.8, 0.34), (-0.5, 0.66), (0.5, 0.66)]
    on("shield", loft([[(x * 0.96, 0.0, z * 0.96) for x, z in rim], [(x * 1.06, 0.08, z * 1.06) for x, z in rim], [(x * 1.06, 0.19, z * 1.06) for x, z in rim], [(x * 0.93, 0.25, z * 0.93) for x, z in rim]], slab), 23)
    on("shield", loft([[(x * 0.62, 0.2, z * 0.62) for x, z in rim], [(x * 0.62, 0.3, z * 0.62) for x, z in rim], [(x * 0.52, 0.34, z * 0.52) for x, z in rim]], light), 24)
    on("shield", loft([ring(0.3, 0.17, 0.17, 6), ring(0.42, 0.13, 0.13, 6), ring(0.47, 0.05, 0.05, 6)], slab), 25)
    for k in range(4):
        x, z = 0.62 * (1 if k in (0, 3) else -1), 0.42 * (1 if k < 2 else -1)
        on("shield", box((x - 0.055, 0.2, z - 0.055), (x + 0.055, 0.3, z + 0.055), dark), 26)

    def stand(p, lean, side, lift, feet, low=0.0, nod=0.0):
        """lift: 0 holds the shield in front of it, 1 over its head, less than 0 is on the ground."""
        p.lean("root", turn(0))
        p.lean("hips", then(pitch(lean * 0.35), roll(side * 0.6)), (0.0, -low, -0.3 * sin(lean)))
        p.lean("chest", then(pitch(lean * 0.65), roll(side * 0.6)))
        p.lean("head", then(pitch(-lean * 0.5 + nod), roll(-side)))
        if lift < 0:
            a = -lift / 0.35
            y, z, tilt = mix(1.05, 0.02, a), mix(0.86, 1.25, a), mix(78, 6, a)
        else:
            y, z, tilt = mix(1.05, 2.72, lift), mix(0.86, 0.16, lift), mix(78, 0, lift)
        way = then(roll(side), pitch(tilt))
        at = (0.0, y - low * 0.5, z)
        p.put("shield", at, way)
        chest, facing = p.where("chest")
        for name, s in (("l", 1), ("r", -1)):
            hand = add(at, turned(way, (s * 0.62, -0.04, 0.0)))
            p.limb(f"arm.{name}", f"fore.{name}", hand, turned(facing, (s * 1.0, -0.4, -0.6)))
        for name, foot in zip("lr", feet):
            p.limb(f"leg.{name}", f"shin.{name}", (foot[0], foot[1] + 0.06, foot[2]), (0.3 if name == "l" else -0.3, 0.0, 1.0))

    WAIT = ((0.4, 0.0, 0.12), (-0.4, 0.0, -0.06))
    WIDE = ((0.48, 0.0, 0.24), (-0.48, 0.0, -0.18))

    def idle(p, t):
        breath = sin(t * 3)
        stand(p, 4 + 1.5 * breath, 0, 0.02 * breath, WAIT, 0.02 + 0.015 * breath)

    def run(p, t):
        a = t * 360 / 54
        z1, y1 = step(t / 54, 0.9, 0.2, 0.6)
        z2, y2 = step(t / 54 + 0.5, 0.9, 0.2, 0.6)
        stand(p, 7 + 2 * sin(2 * a), 6 * sin(a), 0.03 * sin(2 * a), ((0.36, y1, z1), (-0.36, y2, z2)), 0.05 + 0.03 * sin(2 * a))

    def announce(p, t):
        up = out(t / 30)
        shake = sin(t * 90) * max(0.0, (t - 36) / 24)
        stand(p, -15 * up, 1.6 * shake, up, WIDE, 0.04 + 0.05 * up, -18 * up)

    def attack(p, t):
        rest = feel("warden", "rest")
        down, home = out(t / 4), soft((t - rest * 0.65) / (rest * 0.35))
        stand(p, mix(mix(-15, 40, down), 5, home), 0, mix(1, mix(-0.35, 0, home), down), WIDE, mix(mix(0.09, 0.24, down), 0.03, home), 12 * down * (1 - home))

    def hurt(p, t):
        a = 1 - out(t / 16)
        stand(p, 4 - 14 * a, 5 * a, 0.1 * a, WAIT, 0.03, 14 * a)

    def die(p, t):
        a = soft(t / 24)
        stand(p, mix(-10, 58, a), 12 * a, -0.35 * a, WIDE, 0.4 * a, 30 * a)

    def aim(p, t):
        a = out(t / 20)
        stand(p, mix(5, -22, a), 1.5 * sin(t * 90) * a, 0.08 * a, ((0.45, 0.0, 0.34), (-0.45, 0.0, -0.4)), 0.12 * a, 10 * a)

    def charge(p, t):
        a = t * 360 / 20
        z1, y1 = step(t / 20, 1.0, 0.24)
        z2, y2 = step(t / 20 + 0.5, 1.0, 0.24)
        stand(p, 34 + 3 * sin(2 * a), 7 * sin(a), -0.04, ((0.36, y1, z1), (-0.36, y2, z2)), 0.1, -8)

    def dazed(p, t):
        a = t * 3
        stand(p, 26 + 4 * sin(2 * a), 8 * sin(a), -0.24, WIDE, 0.16, 20 + 8 * sin(a))

    def call(p, t):
        up = out(t / 15)
        stand(p, -20 * up, 2.5 * sin(t * 45) * up, up, WIDE, 0.05, -26 * up)

    return joints, pieces, clips_of(joints, reach, {
        "idle": (120, idle), "run": (54, run), "announce": (feel("warden", "announce"), announce), "attack": (feel("warden", "rest"), attack),
        "hurt": (16, hurt), "die": (30, die), "aim": (feel("elder", "announce_run"), aim), "charge": (20, charge), "dazed": (120, dazed),
        "call": (feel("elder", "call") + 1, call)})


ALL = {"keeper": keeper, "husk": husk, "spitter": spitter, "warden": warden}


def promises():
    """(what, where, whether it is true): the moments in which a picture has to agree with the rules."""
    made = {name: make() for name, make in ALL.items()}

    def at(figure, clip, tick, joint):
        """As the engine shows it: a file has every second tick, and what is between two of them goes the short way."""
        joints, _, clips = made[figure]
        fill = next(fill for name, _, fill in clips if name == clip)
        pose, first, second = Pose(joints), fill(int(tick) // 2 * 2), fill((int(tick) + 1) // 2 * 2)
        for name, (place, way) in first.items():
            place2, way2 = second[name]
            side = 1 if sum(a * b for a, b in zip(way, way2)) >= 0 else -1
            way = tuple(a + b * side for a, b in zip(way, way2))
            pose.set[name] = (between(place, place2, 0.5), tuple(n / sqrt(sum(n * n for n in way)) for n in way))
        return pose.where(joint)[0]

    windup = hit_number(3, "windup")
    back_, down = at("keeper", "hit3", windup, "lamp"), at("keeper", "hit3", windup + 3, "lamp")
    yield "before the heavy hit the lamp is behind him and high", back_, back_[2] < -0.5 and back_[1] > 1.2
    yield "three ticks later it is on the ground before him", down, down[2] > 1.4 and down[1] < 0.5
    for row, side in ((1, 1), (2, -1)):
        windup, active = hit_number(row, "windup"), hit_number(row, "active")
        for swung in range(1, int(active) + 1):                                        # the light in the air is drawn there by strike.lua
            x, _, z = at("keeper", f"hit{row}", windup + swung, "lamp")
            true = side * mix(130, -90, around(swung / (active + 1)))
            yield f"hit {row}, {swung} ticks after the windup: the lamp is where its light is", (x, z, true), x * sin(true) + z * cos(true) > 0.85 * sqrt(x * x + z * z) > 0.85
    up, blow, head = at("husk", "announce", feel("husk", "announce"), "claw"), at("husk", "attack", 4, "claw"), at("husk", "announce", feel("husk", "announce"), "head")
    yield "the claw of a husk is above its head before the blow", up, up[1] > head[1] + 0.2
    yield "and low before it when it strikes", blow, blow[2] > 0.7 and blow[1] < 0.7
    high, ground = at("warden", "announce", feel("warden", "announce"), "shield"), at("warden", "attack", 4, "shield")
    yield "the shield of a warden is over its head before the blow", high, high[1] > 2.4
    yield "and on the ground after it", ground, ground[1] < 0.2 and ground[2] > 1
