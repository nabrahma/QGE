"""The slow reference for tools/cook/model.cpp: places every corner of a .glb straight from the file, and every corner of the
cooked blob from the blob, and measures how far apart they are. It shares no code with the cook tool.

usage: python model_reference.py <model.glb> <model.blob>
"""
import json
import math
import struct
import sys

from make_test_model import inverse, multiply, place


# ---- the file ----
class File:
    def __init__(self, data):
        length, = struct.unpack_from("<I", data, 12)
        self.json = json.loads(data[20:20 + length])
        self.bin = data[28 + length:]
        self.read = {}

    def numbers(self, index):
        if index in self.read:
            return self.read[index]
        a = self.json["accessors"][index]
        v = self.json["bufferViews"][a["bufferView"]]
        letter = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}[a["componentType"]]
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
        size = struct.calcsize(letter) * width
        step, start = v.get("byteStride", size), v.get("byteOffset", 0) + a.get("byteOffset", 0)
        items = [struct.unpack_from(f"<{width}{letter}", self.bin, start + i * step) for i in range(a["count"])]
        if a.get("normalized"):
            most = {"B": 255, "H": 65535, "b": 127, "h": 32767}[letter]
            items = [tuple(max(x / most, -1) for x in item) for item in items]
        self.read[index] = items
        return items


def turned_by(m, normal):
    """A normal of a surface that m moves. What m makes flat has none, and gets the same one everywhere."""
    try:
        back = inverse(m)
        return unit([sum(back[c][r] * normal[c] for c in range(3)) for r in range(3)])
    except ZeroDivisionError:
        return (0.0, 1.0, 0.0)


def slerp(a, b, t):
    cosine = sum(x * y for x, y in zip(a, b))
    if cosine < 0:
        b, cosine = tuple(-x for x in b), -cosine
    if cosine > 0.999999:
        mixed = [x + (y - x) * t for x, y in zip(a, b)]
    else:
        angle = math.acos(cosine)
        mixed = [(math.sin((1 - t) * angle) * x + math.sin(t * angle) * y) / math.sin(angle) for x, y in zip(a, b)]
    return unit(mixed)


def unit(v):
    length = math.sqrt(sum(x * x for x in v))
    return tuple(x / length for x in v)


def sample(times, values, kind, path, t):
    t = min(max(t, times[0]), times[-1])
    k = max(i for i in range(len(times)) if times[i] <= t)
    cubic = kind == "CUBICSPLINE"
    if k == len(times) - 1 or kind == "STEP":
        return values[k * 3 + 1] if cubic else values[k]
    length = times[k + 1] - times[k]
    s = (t - times[k]) / length
    if cubic:
        a, out, into, b = values[k * 3 + 1], values[k * 3 + 2], values[k * 3 + 3], values[k * 3 + 4]
        return tuple((2 * s**3 - 3 * s**2 + 1) * a[i] + length * (s**3 - 2 * s**2 + s) * out[i] + (3 * s**2 - 2 * s**3) * b[i] + length * (s**3 - s**2) * into[i] for i in range(len(a)))
    if path == "rotation":
        return slerp(unit(values[k]), unit(values[k + 1]), s)
    return tuple(x + (y - x) * s for x, y in zip(values[k], values[k + 1]))


def corners_of_file(f, animation=None, t=0.0):
    """{material name: [(three places, three normals) of each triangle]}, in the order of the scene."""
    j = f.json
    nodes = [dict(n) for n in j["nodes"]]
    for channel in animation["channels"] if animation else []:
        s = animation["samplers"][channel["sampler"]]
        path = channel["target"]["path"]
        if path != "weights" and "node" in channel["target"]:
            nodes[channel["target"]["node"]][path] = sample([x[0] for x in f.numbers(s["input"])], f.numbers(s["output"]), s.get("interpolation", "LINEAR"), path, t)
    world, order = {}, []

    def walk(i, above):
        n = nodes[i]
        if "matrix" in n and not any(k in n for k in ("translation", "rotation", "scale")):
            own = [[n["matrix"][c * 4 + r] for c in range(4)] for r in range(4)]
        else:
            own = place(n.get("translation", (0, 0, 0)), unit(n.get("rotation", (0, 0, 0, 1))), n.get("scale", (1, 1, 1)))
        world[i] = multiply(above, own)
        order.append(i)
        for child in n.get("children", []):
            walk(child, world[i])
    for root in j["scenes"][j.get("scene", 0)]["nodes"]:
        walk(root, place())

    out = {}
    for i in order:
        n = nodes[i]
        if "mesh" not in n:
            continue
        skin = None
        if "skin" in n:
            s = j["skins"][n["skin"]]
            binds = [[[m[c * 4 + r] for c in range(4)] for r in range(4)] for m in f.numbers(s["inverseBindMatrices"])]
            skin = [multiply(world[bone], bind) for bone, bind in zip(s["joints"], binds)]
        for p in j["meshes"][n["mesh"]]["primitives"]:
            a = p["attributes"]
            positions = f.numbers(a["POSITION"])
            normals = f.numbers(a["NORMAL"]) if "NORMAL" in a else None
            places, turned = [], []
            for k, position in enumerate(positions):
                if skin:
                    pulls = [(w, b) for w, b in zip(f.numbers(a["WEIGHTS_0"])[k], f.numbers(a["JOINTS_0"])[k]) if w > 0]
                    total = sum(w for w, _ in pulls)
                    m = [[sum(w * skin[b][r][c] for w, b in pulls) / total for c in range(4)] for r in range(3)] + [[0, 0, 0, 1]]
                else:
                    m = world[i]
                places.append(tuple(sum(m[r][c] * (position + (1,))[c] for c in range(4)) for r in range(3)))
                if normals:
                    turned.append(turned_by(m, normals[k]))
            indices = [x[0] for x in f.numbers(p["indices"])] if "indices" in p else range(len(positions))
            name = j["materials"][p["material"]].get("name", f"material {p['material'] + 1}") if "material" in p else "none"
            triangles = out.setdefault(name, [])
            for k in range(0, len(indices) // 3 * 3, 3):
                three = indices[k:k + 3]
                triangles.append(([places[x] for x in three], [turned[x] for x in three] if turned else None))
    return out


# ---- the blob ----
def packed_sizes(w, h):
    """Width and height of every level of a packed picture, down to where the shorter side is 1."""
    sizes = [(w, h)]
    while min(sizes[-1]) > 1:
        sizes.append((sizes[-1][0] // 2, sizes[-1][1] // 2))
    return sizes


def packed_bytes(w, h):
    return sum((a + 3) // 4 * ((b + 3) // 4) * 16 for a, b in packed_sizes(w, h))


class Blob:
    def __init__(self, data):
        magic, kind, _, total, _, cpu, _, _, _ = struct.unpack_from("<IIIIQIIII", data)
        assert (magic, kind, total) == (0x42454751, 4, len(data))
        self.data = m = data[40:40 + cpu]
        head = struct.unpack_from("<13I6f", m)
        (_, vertices, indices, parts, images, joints, clips), self.at, self.low, self.high = head[:7], head[7:13], head[13:16], head[16:19]
        def items(form, where, count):
            return [struct.unpack_from("<" + form, m, where + i * struct.calcsize("<" + form)) for i in range(count)]
        def text(raw):
            return raw.split(b"\0")[0].decode()
        self.vertices = [{"position": v[0:3], "normal": v[3:7], "uv": v[7:9], "joints": v[9:13], "weights": v[13:17], "color": v[17], "light_uv": (v[18] / 65535, v[19] / 65535)} for v in items("3f4b2f4B4BI2H", self.at[0], vertices)]
        self.indices = [v[0] for v in items("I", self.at[1], indices)]
        self.parts = [{"first": p[0], "count": p[1], "color": p[2:6], "glow": p[6:9], "image": p[9], "light": p[10], "flags": p[11], "name": text(p[12])} for p in items("II4f3f2iI32s", self.at[2], parts)]
        self.images = [(w, h, m[at:at + (packed_bytes(w, h) if packed else w * h * 4)], packed) for w, h, at, packed, _, _ in items("6I", self.at[3], images)]
        self.joints = [{"parent": j[0], "bind": j[1:13], "at": j[13:16], "turn": j[16:20], "scale": j[20:23], "name": text(j[23])} for j in items("i12f3f4f3f32s", self.at[4], joints)]
        self.clips = [{"name": text(c[0]), "frames": c[1], "poses": c[2]} for c in items("32sII", self.at[5], clips)]

    def corners(self, clip=None, frame=0):
        skin, world = [], []
        for i, joint in enumerate(self.joints):
            if clip:
                p = struct.unpack_from("<3f4hf", self.data, clip["poses"] + (frame * len(self.joints) + i) * 24)
                own = place(p[0:3], unit(p[3:7]), (p[7],) * 3)
            else:
                own = place(joint["at"], joint["turn"], joint["scale"])
            world.append(multiply(world[joint["parent"]], own) if joint["parent"] >= 0 else own)
            b = joint["bind"]
            skin.append(multiply(world[i], [list(b[0:4]), list(b[4:8]), list(b[8:12]), [0, 0, 0, 1]]))
        places, normals = [], []
        for v in self.vertices:
            m = place()
            if self.joints:
                assert sum(v["weights"]) == 255
                m = [[sum(w / 255 * skin[j][r][c] for w, j in zip(v["weights"], v["joints"])) for c in range(4)] for r in range(4)]
            places.append(tuple(sum(m[r][c] * (v["position"] + (1,))[c] for c in range(4)) for r in range(3)))
            normals.append(turned_by(m, v["normal"]))
        out = {}
        for part in self.parts:
            three = [self.indices[k:k + 3] for k in range(part["first"], part["first"] + part["count"], 3)]
            out[part["name"]] = [([places[x] for x in t], [normals[x] for x in t]) for t in three]
        return out


def distance(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def compare(file, blob, at_rest=False):
    """The largest distance between two corners, and the largest between two normals. A mirrored triangle has its corners in another order."""
    assert file.keys() == {name[:31] for name in blob.keys()} or list(file) == list(blob), (list(file), list(blob))
    far = bent = 0.0
    for name in file:
        assert len(file[name]) == len(blob[name]), name
        wrong = 0
        for (places, normals), (got, got_normals) in zip(file[name], blob[name]):
            ways = [(0, 1, 2), (0, 2, 1)]
            apart = [max(distance(places[i], got[w[i]]) for i in range(3)) for w in ways]
            way = ways[apart[1] < apart[0]]
            far = max(far, min(apart))
            if normals:
                bent = max(bent, max(distance(normals[i], got_normals[way[i]]) for i in range(3)))
            # At rest the front of a triangle is where its normals point, also after a mirror. Bending may turn a few around.
            a, b, c = got
            front = [(b[(k + 1) % 3] - a[(k + 1) % 3]) * (c[(k + 2) % 3] - a[(k + 2) % 3]) - (b[(k + 2) % 3] - a[(k + 2) % 3]) * (c[(k + 1) % 3] - a[(k + 1) % 3]) for k in range(3)]
            wrong += at_rest and sum(x * sum(n[k] for n in got_normals) for k, x in enumerate(front)) < -1e-12
        assert wrong <= len(file[name]) // 50, f"{wrong} triangles of {name} show their back"
    return far, bent


def check(glb, blob, times=5):
    """Compares the pose at rest and `times` moments of every animation. Returns (moments, largest distance, largest bend of a normal)."""
    f, b = File(glb), Blob(blob)
    moments = 1
    far, bent = compare(corners_of_file(f), b.corners(), at_rest=True)
    for animation, clip in zip(f.json.get("animations", []), b.clips):
        keys = [t[0] for c in animation["channels"] for t in f.numbers(animation["samplers"][c["sampler"]]["input"])]
        start, end = min(keys), max(keys)
        for i in range(times):
            frame = round((clip["frames"] - 1) * i / (times - 1))
            t = start + (end - start) * frame / max(clip["frames"] - 1, 1)
            one = compare(corners_of_file(f, animation, t), b.corners(clip, frame))
            far, bent, moments = max(far, one[0]), max(bent, one[1]), moments + 1
    return moments, far, bent


if __name__ == "__main__":
    print("%d moments, at most %.6f m apart, normals %.4f" % check(open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read()))
