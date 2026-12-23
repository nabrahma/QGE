"""Makes a small .glb model for the tests: a figure with a skeleton and two animations, and next to it what else artists do.

usage: python make_test_model.py <out.glb>

It is awkward on purpose, the way files from Blender are: the skeleton stands turned and scaled in the scene, its bones are
listed out of order, the model does not rest in the pose it was bound in, a blade hangs on the hand, mirrored and stretched,
a wheel turns without any skeleton, and the second animation starts at half a second.
"""
import json
import math
import struct
import sys
import zlib


def png(width, height, rgba):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    rows = b"".join(b"\0" + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


# ---- 4 by 4 matrices, as lists of rows ----
def multiply(a, b):
    return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def place(at=(0, 0, 0), turn=(0, 0, 0, 1), scale=(1, 1, 1)):
    x, y, z, w = turn
    rows = [[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)],
            [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
            [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]]
    return [[rows[r][c] * scale[c] for c in range(3)] + [at[r]] for r in range(3)] + [[0, 0, 0, 1]]


def inverse(m):
    a = [row[:] + [float(r == c) for c in range(4)] for r, row in enumerate(m)]
    for c in range(4):
        best = max(range(c, 4), key=lambda r: abs(a[r][c]))
        a[c], a[best] = a[best], a[c]
        a[c] = [v / a[c][c] for v in a[c]]
        for r in range(4):
            if r != c:
                a[r] = [v - a[r][c] * w for v, w in zip(a[r], a[c])]
    return [row[4:] for row in a]


def turn(axis, degrees):
    half = math.radians(degrees) / 2
    length = math.sqrt(sum(v * v for v in axis))
    return tuple(v / length * math.sin(half) for v in axis) + (math.cos(half),)


# ---- the file ----
class Glb:
    def __init__(self):
        self.data = b""
        self.json = {"asset": {"version": "2.0", "generator": "QGE make_test_model.py"}, "buffers": [{}], "bufferViews": [], "accessors": []}

    def view(self, data):
        self.data += b"\0" * (-len(self.data) % 4)
        self.json["bufferViews"].append({"buffer": 0, "byteOffset": len(self.data), "byteLength": len(data)})
        self.data += data
        return len(self.json["bufferViews"]) - 1

    def numbers(self, items, kind, component="f", normalized=False):
        """items: a list of tuples, or of numbers for SCALAR. component: a letter of struct."""
        flat = [v for item in items for v in (item if isinstance(item, (tuple, list)) else (item,))]
        accessor = {"bufferView": self.view(struct.pack(f"<{len(flat)}{component}", *flat)), "count": len(items), "type": kind,
                    "componentType": {"f": 5126, "B": 5121, "H": 5123, "I": 5125}[component]}
        if normalized:
            accessor["normalized"] = True
        if kind == "VEC3" and component == "f":
            accessor["min"], accessor["max"] = [min(i[k] for i in items) for k in range(3)], [max(i[k] for i in items) for k in range(3)]
        self.json["accessors"].append(accessor)
        return len(self.json["accessors"]) - 1

    def bytes(self):
        self.data += b"\0" * (-len(self.data) % 4)
        self.json["buffers"][0]["byteLength"] = len(self.data)
        text = json.dumps(self.json, separators=(",", ":")).encode()
        text += b" " * (-len(text) % 4)
        return (struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(self.data)) + struct.pack("<I4s", len(text), b"JSON") + text
                + struct.pack("<I4s", len(self.data), b"BIN\0") + self.data)


def box(low, high):
    """24 corners with normals and picture places, 36 indices."""
    positions, normals, uvs, indices = [], [], [], []
    for axis in range(3):
        for side in (0, 1):
            u, v = (axis + 1) % 3, (axis + 2) % 3
            first = len(positions)
            for a, b in ((0, 0), (1, 0), (1, 1), (0, 1)):
                corner = [0.0] * 3
                corner[axis], corner[u], corner[v] = (low, high)[side][axis], (low, high)[a][u], (low, high)[b][v]
                positions.append(tuple(corner))
                normals.append(tuple(float((k == axis) * (2 * side - 1)) for k in range(3)))
                uvs.append((float(a), float(b)))
            order = (0, 1, 2, 0, 2, 3) if side else (0, 2, 1, 0, 3, 2)
            indices += [first + i for i in order]
    return positions, normals, uvs, indices


def make():
    g = Glb()
    figure, hips, spine, arm, hand, blade, body, lamp, holder, wheel = range(10)
    nodes = [
        {"name": "Armature", "translation": [0.3, 0.1, -0.2], "rotation": turn((1, 0, 0), -90), "scale": [0.5, 0.5, 0.5], "children": [hips, body]},
        {"name": "hips", "translation": [0, 0, 2], "rotation": turn((1, 0, 0), 80), "children": [spine]},
        {"name": "spine", "translation": [0, 1, 0], "rotation": turn((0, 0, 1), 10), "children": [arm]},
        {"name": "arm.L", "translation": [0.5, 0.8, 0], "rotation": turn((0, 1, 1), -35), "children": [hand]},
        {"name": "hand.L", "translation": [0.9, 0, 0], "children": [blade]},
        {"name": "blade", "translation": [0.2, 0, 0], "rotation": turn((0, 0, 1), 45), "scale": [-0.1, 1.5, 0.2], "mesh": 1},
        {"name": "body", "mesh": 0, "skin": 0},
        {"name": "lamp", "mesh": 2},
        {"name": "holder", "translation": [-1, 0.5, 0], "rotation": turn((0, 1, 0), 30), "scale": [2, 2, 2], "children": [wheel]},
        {"name": "wheel", "translation": [0, 0, 0.25], "scale": [0.5, 0.5, 0.5], "mesh": 3},
    ]
    stand = place((1.5, 0, 0.5), turn((0, 1, 0), 45), (0.5, 0.5, 0.5))
    nodes[lamp]["matrix"] = [stand[r][c] for c in range(4) for r in range(4)]

    # Where the bones were when the body was bound to them: straight, not as they rest above.
    figure_at = place((0.3, 0.1, -0.2), turn((1, 0, 0), -90), (0.5, 0.5, 0.5))
    bound = {hips: multiply(figure_at, place((0, 0, 2), turn((1, 0, 0), 90)))}
    bound[spine] = multiply(bound[hips], place((0, 1, 0)))
    bound[arm] = multiply(bound[spine], place((0.5, 0.8, 0)))
    bound[hand] = multiply(bound[arm], place((0.9, 0, 0)))
    bones = [spine, hand, hips, arm]                       # not in the order of the tree
    binds = [inverse(bound[b]) for b in bones]
    skin = {"name": "Armature", "joints": bones, "inverseBindMatrices": g.numbers([[m[r][c] for c in range(4) for r in range(4)] for m in binds], "MAT4")}

    # A box around each bone, in the space of the scene. Its two ends follow two bones.
    def limb(bone, low, high, neighbour):
        positions, normals, uvs, indices = box(low, high)
        m = bound[bone]
        places = [tuple(sum(m[r][k] * (p + (1,))[k] for k in range(4)) for r in range(3)) for p in positions]
        turned = [tuple(sum(m[r][k] * n[k] for k in range(3)) * 2 for r in range(3)) for n in normals]   # the figure has half its size
        near = [max(abs(a - b) for a, b in zip(p, low)) < 0.3 for p in positions]
        joints = [(bones.index(bone), bones.index(neighbour), 0, 0) for _ in positions]
        weights = [(0.625, 0.375, 0.0, 0.0) if n else (1.0, 0.0, 0.0, 0.0) for n in near]
        return places, turned, uvs, indices, joints, weights

    def join(limbs):
        all_of = [[], [], [], [], [], []]
        for one in limbs:
            first = len(all_of[0])
            for i, part in enumerate(one):
                all_of[i] += [first + v for v in part] if i == 3 else part
        return all_of

    trunk = join([limb(hips, (-0.4, 0, -0.2), (0.4, 1, 0.2), spine), limb(spine, (-0.5, 0, -0.25), (0.5, 0.9, 0.25), hips), limb(arm, (0, -0.1, -0.1), (0.9, 0.1, 0.1), spine)])
    fist = limb(hand, (0, -0.15, -0.15), (0.3, 0.15, 0.15), arm)
    body_primitives = [
        {"attributes": {"POSITION": g.numbers(trunk[0], "VEC3"), "NORMAL": g.numbers(trunk[1], "VEC3"), "TEXCOORD_0": g.numbers(trunk[2], "VEC2"),
                        "JOINTS_0": g.numbers(trunk[4], "VEC4", "B"), "WEIGHTS_0": g.numbers(trunk[5], "VEC4")}, "indices": g.numbers(trunk[3], "SCALAR", "H"), "material": 0},
        {"attributes": {"POSITION": g.numbers(fist[0], "VEC3"), "NORMAL": g.numbers(fist[1], "VEC3"),
                        "JOINTS_0": g.numbers(fist[4], "VEC4", "H"), "WEIGHTS_0": g.numbers([tuple(round(w * 255) for w in item) for item in fist[5]], "VEC4", "B", True)},
         "indices": g.numbers(fist[3], "SCALAR", "B"), "material": 1},
    ]
    positions, normals, uvs, indices = box((-1, 0, -1), (1, 1, 1))
    blade_corners = [positions[i] for i in indices]        # no indices and no normals, so every triangle is flat
    lamp_colors = [(65535, 32768, 0) if p[1] > 0.5 else (65535, 65535, 65535) for p in positions]
    around = box((-0.5, -0.5, -0.1), (0.5, 0.5, 0.1))
    meshes = [
        {"name": "body", "primitives": body_primitives},
        {"name": "blade", "primitives": [{"attributes": {"POSITION": g.numbers(blade_corners, "VEC3")}, "material": 2}]},
        {"name": "lamp", "primitives": [{"attributes": {"POSITION": g.numbers(positions, "VEC3"), "NORMAL": g.numbers(normals, "VEC3"),
                                                        "COLOR_0": g.numbers(lamp_colors, "VEC3", "H", True)}, "indices": g.numbers(indices, "SCALAR", "I"), "material": 3}]},
        {"name": "wheel", "primitives": [{"attributes": {"POSITION": g.numbers(around[0], "VEC3"), "NORMAL": g.numbers(around[1], "VEC3"), "TEXCOORD_0": g.numbers(around[2], "VEC2")},
                                          "indices": g.numbers(around[3], "SCALAR", "H"), "material": 0}]},
    ]
    materials = [
        {"name": "skin", "pbrMetallicRoughness": {"baseColorFactor": [1, 0.8, 0.6, 1], "baseColorTexture": {"index": 0}}},
        {"name": "ember", "pbrMetallicRoughness": {"baseColorFactor": [0.1, 0.1, 0.1, 1]}, "emissiveFactor": [1, 0.5, 0.25],
         "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 4}}},
        {"name": "steel", "alphaMode": "MASK", "doubleSided": True, "pbrMetallicRoughness": {"baseColorFactor": [0.5, 0.5, 0.6, 1]}},
        {"name": "light", "extensions": {"KHR_materials_unlit": {}}},
    ]
    rgba = bytes(v for y in range(4) for x in range(4) for v in (255 if (x + y) % 2 else 40, 60 * x, 60 * y, 255))
    g.json["images"] = [{"name": "checks", "mimeType": "image/png", "bufferView": g.view(png(4, 4, rgba))}]
    g.json["textures"] = [{"source": 0}]

    # ---- animations ----
    def cubic(keys):                                       # (value, slope): the same slope on both sides
        return [v for value, slope in keys for v in (slope, value, slope)]

    def animation(name, moves):
        samplers, channels = [], []
        for node, path, kind, times, values in moves:
            samplers.append({"input": g.numbers(times, "SCALAR"), "output": g.numbers(values, "VEC4" if path == "rotation" else "VEC3"), "interpolation": kind})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})
        return {"name": name, "samplers": samplers, "channels": channels}

    still = (0.0, 0.0, 0.0, 0.0)
    walk = animation("Walk", [
        (arm, "rotation", "LINEAR", [0, 0.25, 0.5, 0.75, 1], [turn((0, 1, 1), -35), turn((0, 0, 1), 70), tuple(-v for v in turn((1, 0, 0), 90)), turn((0, 0, 1), -70), turn((0, 1, 1), -35)]),
        (hips, "translation", "CUBICSPLINE", [0, 0.5, 1], cubic([((0, 0, 2), (0, 0, 1.0)), ((0.1, 0.2, 2.2), (0, 0.5, 0)), ((0, 0, 2), (0, 0, 1.0))])),
        (spine, "rotation", "CUBICSPLINE", [0, 0.4, 1], cubic([(turn((0, 0, 1), 10), still), (turn((0, 1, 0), 40), (0.1, 0.0, 0.2, 0.0)), (turn((0, 0, 1), 10), still)])),
        (wheel, "rotation", "LINEAR", [0, 1 / 3, 2 / 3, 1], [turn((0, 0, 1), a) for a in (0, 120, 240, 360)]),
    ])
    strike = animation("Strike", [
        (arm, "rotation", "LINEAR", [0.5, 0.7, 1.0], [turn((0, 1, 1), -35), turn((0, 0, 1), 100), turn((0, 0, 1), -40)]),
        (hand, "scale", "STEP", [0.5, 0.8], [(1, 1, 1), (1.5, 1.5, 1.5)]),
        (figure, "translation", "LINEAR", [0.5, 1.0], [(0.3, 0.1, -0.2), (0.3, 0.1, 0.8)]),
    ])
    g.json.update({"scene": 0, "scenes": [{"nodes": [figure, lamp, holder]}], "nodes": nodes, "meshes": meshes, "skins": [skin], "materials": materials,
                   "animations": [walk, strike], "extensionsUsed": ["KHR_materials_emissive_strength", "KHR_materials_unlit"]})
    return g.bytes()


if __name__ == "__main__":
    with open(sys.argv[1], "wb") as out:
        out.write(make())
