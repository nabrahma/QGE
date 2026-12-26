"""A small room whose light was baked in Blender, exported by Blender's own exporter with nothing set but the file name. It is what an artist
does by hand: a second UV map, a bake of the light alone into a picture, and that picture as the emission of the material.
tests/corpus/cook/baked.glb is what it wrote; cook_test.py cooks that file.

usage: python -m pip install bpy, then: python make_baked_model.py <out.glb>
"""
import sys

import bpy


def make(out):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 64
    scene.world = bpy.data.worlds.new("dark")

    # A floor of 6 metres and a wall behind it, one mesh.
    corners = [(-3, 3, 0), (3, 3, 0), (3, -3, 0), (-3, -3, 0), (-3, 3, 2.5), (3, 3, 2.5)]
    mesh = bpy.data.meshes.new("Room")
    mesh.from_pydata(corners, [], [(3, 2, 1, 0), (0, 1, 5, 4)])
    own = mesh.uv_layers.new(name="UVMap")
    for loop, uv in zip(own.data, [(0, 0), (6, 0), (6, 6), (0, 6), (0, 0), (6, 0), (6, 2.5), (0, 2.5)]):       # a picture that repeats
        loop.uv = uv
    light = mesh.uv_layers.new(name="Light")
    for loop, uv in zip(light.data, [(0.02, 0.02), (0.98, 0.02), (0.98, 0.6), (0.02, 0.6), (0.02, 0.64), (0.98, 0.64), (0.98, 0.98), (0.02, 0.98)]):
        loop.uv = uv
    room = bpy.data.objects.new("Room", mesh)
    scene.collection.objects.link(room)
    room.select_set(True)
    bpy.context.view_layer.objects.active = room

    lamp = bpy.data.lights.new("Candle", "POINT")
    lamp.energy, lamp.color, lamp.shadow_soft_size = 120, (1, 0.6, 0.3), 0.1
    stand = bpy.data.objects.new("Candle", lamp)
    stand.location = (1.2, 1, 1.4)
    scene.collection.objects.link(stand)

    checks = bpy.data.images.new("checks", 4, 4)
    checks.pixels = [v for y in range(4) for x in range(4) for v in ((0.8, 0.8, 0.8, 1) if (x + y) % 2 else (0.5, 0.45, 0.4, 1))]
    checks.pack()
    baked = bpy.data.images.new("baked light", 64, 64)

    stone = bpy.data.materials.new("stone")
    stone.use_nodes = True
    nodes, links = stone.node_tree.nodes, stone.node_tree.links
    surface = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    picture = nodes.new("ShaderNodeTexImage")
    picture.image = checks
    links.new(picture.outputs["Color"], surface.inputs["Base Color"])
    where, second = nodes.new("ShaderNodeTexImage"), nodes.new("ShaderNodeUVMap")
    where.image, second.uv_map = baked, "Light"
    links.new(second.outputs["UV"], where.inputs["Vector"])
    mesh.materials.append(stone)

    # Only the light, not the colour of the stone. Half of it, so that what is brighter than 1 fits into the picture: the strength brings it back.
    nodes.active = where
    lamp.energy /= 2
    mesh.uv_layers.active = light
    bpy.ops.object.bake(type="DIFFUSE", pass_filter={"DIRECT", "INDIRECT"}, margin=2)
    mesh.uv_layers.active = own
    baked.pack()
    links.new(where.outputs["Color"], surface.inputs["Emission Color"])
    surface.inputs["Emission Strength"].default_value = 2

    bpy.ops.export_scene.gltf(filepath=out)                   # "without settings"


if __name__ == "__main__":
    make(sys.argv[1])
