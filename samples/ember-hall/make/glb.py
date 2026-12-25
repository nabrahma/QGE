"""Makes a .glb: one mesh, one skeleton, its clips. The same input gives the same bytes."""
import json
import struct

from exact import add, cross, sub, turned, unit

HZ = 30                                                     # the cook looks at a clip this often, so that is how often it is written


def corner(p):
    return tuple(struct.unpack("<f", struct.pack("<f", v + 0.0))[0] for v in p)


class File:
    def __init__(self):
        self.data = bytearray()
        self.views, self.accessors = [], []

    def put(self, code, kind, rows, target=None, bounds=False):
        """One accessor. code: f, H, I or B."""
        wide = {"SCALAR": 1, "VEC3": 3, "VEC4": 4, "MAT4": 16}[kind]
        numbers = [n for row in rows for n in row]
        while len(self.data) % 4:
            self.data.append(0)
        view = {"buffer": 0, "byteOffset": len(self.data), "byteLength": len(numbers) * struct.calcsize(code)}
        if target:
            view["target"] = target
        self.data += struct.pack(f"<{len(numbers)}{code}", *numbers)
        self.views.append(view)
        accessor = {"bufferView": len(self.views) - 1, "componentType": {"f": 5126, "H": 5123, "I": 5125, "B": 5121}[code], "count": len(rows), "type": kind}
        if bounds:
            packed = [corner(row) for row in rows]
            accessor["min"], accessor["max"] = [min(c) for c in zip(*packed)], [max(c) for c in zip(*packed)]
        assert len(numbers) == wide * len(rows)
        self.accessors.append(accessor)
        return len(self.accessors) - 1


def made(name, pieces, joints=None, clips=()):
    """The bytes of the file. pieces: (piece, material, joint). A material is (name, glow) and its colour lies in the corners.
    joints: name -> (parent or None, place in the parent). clips: (name, ticks, pose) with pose(tick) -> {joint: (place, turn)}."""
    file = File()
    order = list(joints or {})
    world = {}
    for joint in order:
        parent, at = joints[joint]
        world[joint] = add(world[parent], at) if parent else at
    primitives, materials = [], []
    for material in dict.fromkeys(material for _, material, _ in pieces):
        corners, normals, colors, bones = [], [], [], []
        most = max(c for piece, of, _ in pieces if of == material for _, paints in piece for p in paints for c in p)     # a byte is little for a dark colour
        for piece, of, joint in pieces:
            if of != material:
                continue
            for points, paints in piece:
                if joint:
                    points = [add(p, world[joint]) for p in points]
                for i in range(1, len(points) - 1):
                    three = (points[0], points[i], points[i + 1])
                    across = cross(sub(three[1], three[0]), sub(three[2], three[0]))
                    if across[0] ** 2 + across[1] ** 2 + across[2] ** 2 < 1e-14:
                        continue
                    normal = unit(across)
                    corners += three
                    normals += [normal] * 3
                    colors += [(*(max(0.0, min(1.0, c / most)) for c in p), 1.0) for p in (paints[0], paints[i], paints[i + 1])]
                    bones += [(order.index(joint) if joint else 0, 0, 0, 0)] * 3
        attributes = {"POSITION": file.put("f", "VEC3", corners, 34962, bounds=True), "NORMAL": file.put("f", "VEC3", normals, 34962),
                      "COLOR_0": file.put("f", "VEC4", colors, 34962)}
        if joints:
            attributes["JOINTS_0"] = file.put("B", "VEC4", bones, 34962)
            attributes["WEIGHTS_0"] = file.put("f", "VEC4", [(1.0, 0.0, 0.0, 0.0)] * len(corners), 34962)
        indices = file.put("I", "SCALAR", [(i,) for i in range(len(corners))], 34963)
        primitives.append({"attributes": attributes, "indices": indices, "material": len(materials)})
        look = {"name": material[0], "pbrMetallicRoughness": {"baseColorFactor": [min(1.0, most)] * 3 + [1], "metallicFactor": 0, "roughnessFactor": 1}}
        if material[1]:
            look["emissiveFactor"] = list(material[1])
        materials.append(look)
    gltf = {"asset": {"version": "2.0", "generator": "QGE samples/ember-hall/make"}, "scene": 0}
    nodes = [{"name": name, "mesh": 0}]
    roots = [0]
    if joints:
        for joint in order:
            node = {"name": joint, "translation": list(corner(joints[joint][1]))}
            children = [1 + order.index(j) for j in order if joints[j][0] == joint]
            if children:
                node["children"] = children
            nodes.append(node)
        roots += [1 + i for i, joint in enumerate(order) if joints[joint][0] is None]
        nodes[0]["skin"] = 0
        bind = [(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -world[j][0], -world[j][1], -world[j][2], 1) for j in order]
        gltf["skins"] = [{"joints": [1 + i for i in range(len(order))], "inverseBindMatrices": file.put("f", "MAT4", bind)}]
    gltf["scenes"] = [{"nodes": roots}]
    gltf["nodes"] = nodes
    gltf["meshes"] = [{"name": name, "primitives": primitives}]
    gltf["materials"] = materials
    animations = []
    for clip, ticks, pose in clips:
        frames = [pose(tick) for tick in range(0, ticks + 1, 60 // HZ)]
        times = file.put("f", "SCALAR", [(i / HZ,) for i in range(len(frames))], bounds=True)
        channels, samplers = [], []
        for i, joint in enumerate(order):
            places = [f.get(joint, (None, None))[0] or joints[joint][1] for f in frames]
            turns = [f.get(joint, (None, None))[1] or (0.0, 0.0, 0.0, 1.0) for f in frames]
            for k in range(1, len(turns)):                  # the short way from one to the next
                if sum(a * b for a, b in zip(turns[k - 1], turns[k])) < 0:
                    turns[k] = tuple(-n for n in turns[k])
            for what, rows, kind in (("translation", places, "VEC3"), ("rotation", turns, "VEC4")):
                samplers.append({"input": times, "output": file.put("f", kind, rows), "interpolation": "LINEAR"})
                channels.append({"sampler": len(samplers) - 1, "target": {"node": 1 + i, "path": what}})
        animations.append({"name": clip, "channels": channels, "samplers": samplers})
    if animations:
        gltf["animations"] = animations
    gltf["accessors"], gltf["bufferViews"], gltf["buffers"] = file.accessors, file.views, [{"byteLength": len(file.data)}]
    text = json.dumps(gltf, separators=(",", ":"), ensure_ascii=True).encode()
    text += b" " * (-len(text) % 4)
    body = bytes(file.data) + b"\0" * (-len(file.data) % 4)
    return struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(body)) + struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(body), 0x004E4942) + body
