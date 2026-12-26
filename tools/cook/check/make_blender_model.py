"""A small figure made in Blender itself and exported by Blender's own exporter with nothing set but the file name: a skeleton that is turned
and scaled as artists leave it, a skin bent by two bones at a time, a picture, a glowing material, a sword that hangs on a hand, a lamp that
swings without a bone, and three animations. tests/corpus/cook/blender.glb is what it wrote; cook_test.py cooks that file.

usage: python -m pip install bpy, then: python make_blender_model.py <out.glb> [<places.json>]
places.json: where Blender itself shows some corners of the figure during "Strike"
"""
import json
import math
import sys

import bpy
from mathutils import Euler, Vector

BONES = {   # name: head, tail, parent
    "hips": ((0, 0, 0.9), (0, 0, 1.1), None), "spine": ((0, 0, 1.1), (0, 0, 1.45), "hips"), "head": ((0, 0, 1.45), (0, 0, 1.75), "spine"),
    "arm.L": ((0.2, 0, 1.4), (0.45, 0, 1.4), "spine"), "hand.L": ((0.45, 0, 1.4), (0.7, 0, 1.4), "arm.L"),
    "arm.R": ((-0.2, 0, 1.4), (-0.45, 0, 1.4), "spine"), "hand.R": ((-0.45, 0, 1.4), (-0.7, 0, 1.4), "arm.R"),
    "leg.L": ((0.1, 0, 0.9), (0.1, 0.02, 0.45), "hips"), "foot.L": ((0.1, 0.02, 0.45), (0.1, 0, 0), "leg.L"),
    "leg.R": ((-0.1, 0, 0.9), (-0.1, 0.02, 0.45), "hips"), "foot.R": ((-0.1, 0.02, 0.45), (-0.1, 0, 0), "leg.R"),
}


def material(name, color, picture=None, glow=0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    surface = next(n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    surface.inputs["Base Color"].default_value = (*color, 1)
    if glow:
        surface.inputs["Emission Color"].default_value = (*color, 1)
        surface.inputs["Emission Strength"].default_value = glow
    if picture:
        node = m.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = picture
        m.node_tree.links.new(node.outputs["Color"], surface.inputs["Base Color"])
    return m


def tube(corners, faces, uvs, a, b, radius, rings=9, sides=10):
    """A rounded limb from a to b, with enough rings to bend."""
    a, b = Vector(a), Vector(b)
    along = (b - a).normalized()
    across = along.cross(Vector((0, 1, 0)) if abs(along.y) < 0.9 else Vector((1, 0, 0))).normalized()
    other = along.cross(across)
    first = len(corners)
    for r in range(rings):
        t = r / (rings - 1)
        wide = radius * math.sqrt(max(0.04, 1 - (2 * t - 1) ** 6))
        for s in range(sides):
            turn = 2 * math.pi * s / sides
            corners.append(a.lerp(b, t) + (across * math.cos(turn) + other * math.sin(turn)) * wide)
    for r in range(rings - 1):
        for s in range(sides):
            faces.append((first + r * sides + s, first + r * sides + (s + 1) % sides, first + (r + 1) * sides + (s + 1) % sides, first + (r + 1) * sides + s))
            uvs.append([(s / sides, r / rings), ((s + 1) / sides, r / rings), ((s + 1) / sides, (r + 1) / rings), (s / sides, (r + 1) / rings)])
    faces.append(tuple(first + s for s in reversed(range(sides))))
    uvs.append([(0.5, 0)] * sides)
    faces.append(tuple(first + (rings - 1) * sides + s for s in range(sides)))
    uvs.append([(0.5, 1)] * sides)


def weights_of(corner):
    """The two bones that are nearest, as painted weights would be."""
    found = []
    for name, (head, tail, _) in BONES.items():
        a, b = Vector(head), Vector(tail)
        t = max(0, min(1, (corner - a).dot(b - a) / (b - a).length_squared))
        found.append(((corner - a.lerp(b, t)).length + 0.02, name))
    found.sort()
    (near, one), (far, two) = found[:2]
    share = near ** -4 / (near ** -4 + far ** -4)
    return {one: share, two: 1 - share}


def new_object(name, corners, faces, uvs, materials, of_face=lambda i: 0):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(c) for c in corners], [], faces)
    layer = mesh.uv_layers.new(name="UVMap")
    for face, places in zip(mesh.polygons, uvs):
        face.material_index = of_face(face.index)
        face.use_smooth = True
        for loop, uv in zip(face.loop_indices, places):
            layer.data[loop].uv = uv
    for m in materials:
        mesh.materials.append(m)
    made = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(made)
    return made


def act(target, name, keys):
    """keys: {bone or None: [(frame, angles in degrees)]}. As somebody does who sets keys by hand and makes a new action for each animation."""
    target.animation_data_create()
    action = bpy.data.actions.new(name)
    action.use_fake_user = True
    target.animation_data.action = action
    for bone, moments in keys.items():
        one = target.pose.bones[bone] if bone else target
        one.rotation_mode = "XYZ"
        for frame, angles in moments:
            one.rotation_euler = Euler([math.radians(a) for a in angles])
            one.keyframe_insert("rotation_euler", frame=frame)
        one.rotation_euler = (0, 0, 0)
    return action


def make(out, places):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene                                 # 24 frames a second, as every new file has it
    picture = bpy.data.images.new("cloth", 32, 32)
    picture.pixels = [v for y in range(32) for x in range(32) for v in ((0.7, 0.2, 0.15, 1) if (x // 4 + y // 4) % 2 else (0.85, 0.75, 0.5, 1))]
    picture.pack()
    cloth, skin, steel, ember = material("cloth", (1, 1, 1), picture), material("skin", (0.8, 0.5, 0.35)), material("steel", (0.6, 0.65, 0.7)), material("ember", (1, 0.4, 0.1), glow=5)

    data = bpy.data.armatures.new("Armature")
    figure = bpy.data.objects.new("Armature", data)
    scene.collection.objects.link(figure)
    bpy.context.view_layer.objects.active = figure
    bpy.ops.object.mode_set(mode="EDIT")
    for name, (head, tail, parent) in BONES.items():
        bone = data.edit_bones.new(name)
        bone.head, bone.tail = head, tail
        bone.parent = data.edit_bones[parent] if parent else None
    bpy.ops.object.mode_set(mode="OBJECT")

    corners, faces, uvs, bare = [], [], [], set()
    for name, radius in (("hips", 0.16), ("spine", 0.19), ("head", 0.12), ("arm.L", 0.06), ("hand.L", 0.05), ("arm.R", 0.06), ("hand.R", 0.05), ("leg.L", 0.08), ("foot.L", 0.07), ("leg.R", 0.08), ("foot.R", 0.07)):
        start = len(faces)
        tube(corners, faces, uvs, BONES[name][0], BONES[name][1], radius)
        if name in ("head", "hand.L", "hand.R"):
            bare |= set(range(start, len(faces)))
    body = new_object("Body", corners, faces, uvs, [cloth, skin], lambda i: int(i in bare))
    for bone in BONES:
        body.vertex_groups.new(name=bone)
    for vertex in body.data.vertices:
        for bone, share in weights_of(vertex.co).items():
            body.vertex_groups[bone].add([vertex.index], share, "REPLACE")
    body.parent = figure
    body.modifiers.new("Armature", "ARMATURE").object = figure

    corners, faces, uvs = [], [], []
    tube(corners, faces, uvs, (0, 0, 0), (0, 0, 0.8), 0.03, rings=3, sides=4)
    sword = new_object("Sword", corners, faces, uvs, [steel])
    sword.parent, sword.parent_type, sword.parent_bone = figure, "BONE", "hand.R"
    sword.rotation_euler = (math.radians(90), 0, 0)

    corners, faces, uvs = [], [], []
    tube(corners, faces, uvs, (0, 0, 0), (0, 0, -0.3), 0.08, rings=4, sides=8)
    lamp = new_object("Lamp", corners, faces, uvs, [ember])
    lamp.location = (0.9, 0, 1.6)

    figure.rotation_euler, figure.scale, figure.location = (0, 0, math.radians(90)), (1.1, 1.1, 1.1), (0.1, 0, 0)       # nobody pressed Apply

    act(figure, "Idle", {"spine": [(1, (0, 0, 0)), (24, (4, 0, 0)), (48, (0, 0, 0))], "arm.L": [(1, (0, 0, -70)), (48, (0, 0, -70))], "arm.R": [(1, (0, 0, 70)), (48, (0, 0, 70))]})
    act(figure, "Walk", {"leg.L": [(1, (30, 0, 0)), (13, (-30, 0, 0)), (25, (30, 0, 0))], "leg.R": [(1, (-30, 0, 0)), (13, (30, 0, 0)), (25, (-30, 0, 0))],
                               "foot.L": [(1, (0, 0, 0)), (7, (-40, 0, 0)), (13, (0, 0, 0)), (25, (0, 0, 0))], "foot.R": [(1, (0, 0, 0)), (13, (0, 0, 0)), (19, (-40, 0, 0)), (25, (0, 0, 0))],
                               "arm.L": [(1, (-25, 0, -70)), (13, (25, 0, -70)), (25, (-25, 0, -70))], "arm.R": [(1, (25, 0, 70)), (13, (-25, 0, 70)), (25, (25, 0, 70))]})
    strike = act(figure, "Strike", {"arm.R": [(1, (0, 0, 70)), (5, (0, 0, -50)), (9, (60, 40, 30)), (17, (0, 0, 70))], "hand.R": [(1, (0, 0, 0)), (5, (0, 0, -80)), (9, (0, 0, 0)), (17, (0, 0, 0))],
                                          "spine": [(1, (0, 0, 0)), (5, (0, -20, 0)), (9, (10, 30, 0)), (17, (0, 0, 0))]})
    act(lamp, "Swing", {None: [(1, (-20, 0, 0)), (20, (20, 0, 0)), (39, (-20, 0, 0))]})
    lamp.rotation_euler = (0, 0, 0)

    bpy.ops.export_scene.gltf(filepath=out)                   # "without settings"

    if places:
        lamp.animation_data.action = None
        figure.animation_data.action = strike
        shown = {}
        for frame in (1, 5, 9, 13, 17):                       # at 24 a second. A blob has 30, so these are its frames 0, 5, 10, 15 and 20
            scene.frame_set(frame)
            graph = bpy.context.evaluated_depsgraph_get()
            here = []
            for one in (body, sword):
                seen = one.evaluated_get(graph)
                mesh = seen.to_mesh()
                here += [[round(v, 4) for v in (p.x, p.z, -p.y)] for p in (seen.matrix_world @ v.co for v in list(mesh.vertices)[::5])]                  # glTF has y up
                seen.to_mesh_clear()
            shown[(frame - 1) // 4 * 5] = here
        with open(places, "w", encoding="utf-8", newline="\n") as f:
            json.dump(shown, f, separators=(",", ":"))


if __name__ == "__main__":
    make(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
