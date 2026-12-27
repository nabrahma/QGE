"""Figures from simple parts, for scripts that `qge blender` runs: `import qge`. It keeps to the few things of Blender that stay the same from
version to version, and all of bpy is there beside it.

As in Blender: x is to the figure's left, z is up, it looks along -y, and one unit is a metre. A part hangs on one bone and never bends, which is
what a figure of 20 to 60 pixels needs, and what low-poly figures have anyway.

    import qge
    f = qge.Figure(skin="#c26e56", cloth="#3f5aa6")
    f.bone("hips", (0, 0, 0.9))
    f.bone("chest", (0, 0, 1.1), "hips")
    f.limb("chest", (0, 0, 1.1), (0, 0, 1.4), 0.16, 0.2, "cloth")
    f.pair("arm", (0.25, 0, 1.4), "chest")                                    # arm.l and arm.r
    f.pair_limb("arm", (0.25, 0, 1.4), (0.3, 0, 1.0), 0.06, 0.05, "skin")
    f.clip("wave", 1.0, {0: {"arm.l": 0}, 0.5: {"arm.l": (160, 0, 20)}, 1: {"arm.l": 0}})
"""
import math

import bpy
from mathutils import Euler, Matrix, Vector

FPS = 30
_figures = []


def linear(byte):
    v = byte / 255
    return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4


def material(name, color, glow=0):
    """color: "#3f5aa6", exactly as in style.txt."""
    text = color.lstrip("#")
    if len(text) != 6:
        raise ValueError(f"{name}: a colour is written #rrggbb, not {color}")
    rgba = [linear(int(text[i:i + 2], 16)) for i in (0, 2, 4)] + [1]
    new = bpy.data.materials.new(name)
    if hasattr(new, "use_nodes") and not new.node_tree:
        new.use_nodes = True
    shader = next(n for n in new.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    shader.inputs["Base Color"].default_value = rgba
    shader.inputs["Roughness"].default_value = 1
    if glow:
        shader.inputs["Emission Color"].default_value = rgba
        shader.inputs["Emission Strength"].default_value = glow
    new.diffuse_color = rgba
    return new


class Figure:
    def __init__(self, name="figure", **colors):
        self.name, self.colors = name, {n: material(n, c) for n, c in colors.items()}
        self.bones, self.order, self.parts, self.clips, self.done = {}, [], [], [], False
        _figures.append(self)

    # ---- bones ----
    def bone(self, name, at, parent=None):
        """`at` is the place it turns around."""
        if name in self.bones:
            raise ValueError(f"there are two bones called {name}")
        if parent is not None and parent not in self.bones:
            raise ValueError(f"{name}: there is no bone {parent}. There are {', '.join(self.order) or 'none'}")
        self.bones[name] = (Vector(at), parent)
        self.order.append(name)

    def pair(self, name, at, parent=None):
        """name.l at `at`, and name.r on the other side. A parent that has two sides itself is taken from the same side."""
        for side, sign in ((".l", 1), (".r", -1)):
            above = parent + side if parent is not None and parent + side in self.bones else parent
            self.bone(name + side, (at[0] * sign, at[1], at[2]), above)

    # ---- parts ----
    def mesh(self, bone, corners, faces, color, smooth=True):
        if bone not in self.bones:
            raise ValueError(f"there is no bone {bone}. There are {', '.join(self.order) or 'none'}")
        if color not in self.colors:
            raise ValueError(f"there is no colour {color}. There are {', '.join(self.colors) or 'none'}: Figure(skin=\"#c26e56\")")
        self.parts.append((bone, [Vector(c) for c in corners], [list(f) for f in faces], color, smooth))

    def ball(self, bone, at, size, color, sides=12):
        """size: a radius, or three of them."""
        r = (size,) * 3 if isinstance(size, (int, float)) else size
        rings = max(sides // 2, 3)
        corners = [(at[0], at[1], at[2] - r[2])]
        for i in range(1, rings):
            up = -math.pi / 2 + math.pi * i / rings
            corners += [(at[0] + r[0] * math.cos(up) * math.cos(2 * math.pi * k / sides), at[1] + r[1] * math.cos(up) * math.sin(2 * math.pi * k / sides),
                         at[2] + r[2] * math.sin(up)) for k in range(sides)]
        corners.append((at[0], at[1], at[2] + r[2]))
        self.mesh(bone, corners, _skin(rings - 1, sides), color)

    def limb(self, bone, a, b, thick_a, thick_b, color, sides=10):
        """A round piece from a to b, with round ends."""
        a, b = Vector(a), Vector(b)
        way = b - a
        if way.length < 1e-6:
            raise ValueError("a limb needs two places that are not the same")
        way.normalize()
        side = way.orthogonal().normalized()
        other = way.cross(side)
        rows = [(a - way * thick_a * s, thick_a * c) for s, c in ((0.9, 0.45), (0.5, 0.87))] + [(a, thick_a), (b, thick_b)]
        rows += [(b + way * thick_b * s, thick_b * c) for s, c in ((0.5, 0.87), (0.9, 0.45))]
        corners = [a - way * thick_a]
        for middle, r in rows:
            corners += [middle + (side * math.cos(2 * math.pi * k / sides) + other * math.sin(2 * math.pi * k / sides)) * r for k in range(sides)]
        corners.append(b + way * thick_b)
        self.mesh(bone, corners, _skin(len(rows), sides), color)

    def box(self, bone, at, size, color, turn=(0, 0, 0), taper=1.0):
        """at: its middle. size: width, depth, height. turn: degrees around x, y, z. taper: how much narrower it is at the top."""
        move = Matrix.Translation(Vector(at)) @ Euler([math.radians(t) for t in turn]).to_matrix().to_4x4()
        corners = [move @ Vector((x * size[0] / 2 * (taper if z > 0 else 1), y * size[1] / 2 * (taper if z > 0 else 1), z * size[2] / 2))
                   for z in (-1, 1) for y in (-1, 1) for x in (-1, 1)]
        self.mesh(bone, corners, [(0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4), (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5)], color, False)

    def pair_limb(self, bone, a, b, thick_a, thick_b, color, sides=10):
        for side, sign in ((".l", 1), (".r", -1)):
            self.limb(bone + side, (a[0] * sign, a[1], a[2]), (b[0] * sign, b[1], b[2]), thick_a, thick_b, color, sides)

    def pair_ball(self, bone, at, size, color, sides=12):
        """On bone.l and bone.r, or both on the one bone, as eyes are."""
        for side, sign in ((".l", 1), (".r", -1)):
            self.ball(bone + side if bone + side in self.bones else bone, (at[0] * sign, at[1], at[2]), size, color, sides)

    def pair_box(self, bone, at, size, color, turn=(0, 0, 0), taper=1.0):
        for side, sign in ((".l", 1), (".r", -1)):
            self.box(bone + side if bone + side in self.bones else bone, (at[0] * sign, at[1], at[2]), size, color, (turn[0], turn[1] * sign, turn[2] * sign), taper)

    # ---- animations ----
    def clip(self, name, seconds, keys):
        """keys: {0: pose, 0.5: pose, 1: pose}, from the start to the end. A pose is {"arm.l": swing} or {"arm.l": (swing, turn, tilt)} in degrees, and
        {"hips": {"swing": 10, "move": (0, 0, -0.1)}} also moves. swing takes what hangs down forward and what stands up back; turn is around z, to the
        left; tilt leans to the left. A bone that a pose does not name is as it was modelled. For a loop the last pose is the first one."""
        for at, pose in keys.items():
            for bone in pose:
                if bone not in self.bones:
                    raise ValueError(f"clip {name}: there is no bone {bone}. There are {', '.join(self.order)}")
        if not keys or min(keys) != 0 or max(keys) != 1:
            raise ValueError(f"clip {name}: the keys go from 0 to 1")
        self.clips.append((name, seconds, keys))

    def finish(self):
        if self.done:
            return
        self.done = True
        rig = bpy.data.objects.new(self.name + " bones", bpy.data.armatures.new(self.name + " bones"))
        bpy.context.scene.collection.objects.link(rig)
        bpy.context.view_layer.objects.active = rig
        bpy.ops.object.mode_set(mode="EDIT")
        for name in self.order:
            at, parent = self.bones[name]
            new = rig.data.edit_bones.new(name)
            new.head, new.tail = at, at + Vector((0, 0, 0.1))
            if parent is not None:
                new.parent = rig.data.edit_bones[parent]
        bpy.ops.object.mode_set(mode="OBJECT")

        corners, faces, slots, smooth, groups = [], [], [], [], {}
        names = list(self.colors)
        for bone, places, sides, color, soft in self.parts:
            first = len(corners)
            corners += places
            faces += [[first + i for i in face] for face in sides]
            slots += [names.index(color)] * len(sides)
            smooth += [soft] * len(sides)
            groups.setdefault(bone, []).extend(range(first, len(corners)))
        data = bpy.data.meshes.new(self.name)
        data.from_pydata(corners, [], faces)
        for name in names:
            data.materials.append(self.colors[name])
        for face, slot, soft in zip(data.polygons, slots, smooth):
            face.material_index, face.use_smooth = slot, soft
        data.validate()
        body = bpy.data.objects.new(self.name, data)
        bpy.context.scene.collection.objects.link(body)
        for bone, which in groups.items():
            body.vertex_groups.new(name=bone).add(which, 1, "REPLACE")
        body.parent = rig
        body.modifiers.new("bones", "ARMATURE").object = rig
        if self.clips:
            self._animate(rig)

    def _animate(self, rig):
        rest = {name: rig.data.bones[name].matrix_local.to_3x3() for name in self.order}
        rig.animation_data_create()
        bpy.context.scene.render.fps = FPS
        for name in self.order:
            rig.pose.bones[name].rotation_mode = "QUATERNION"
        for name, seconds, keys in self.clips:
            action = bpy.data.actions.new(name)
            rig.animation_data.action = action
            before = {}
            used = {bone for pose in keys.values() for bone in pose}
            for at in sorted(keys):
                frame = at * seconds * FPS
                for bone in self.order:
                    pose = keys[at].get(bone, 0)
                    if not isinstance(pose, dict):
                        turns = tuple(pose) if isinstance(pose, (tuple, list)) else (pose, 0, 0)
                        pose = dict(zip(("swing", "turn", "tilt"), turns))
                    move = Vector(pose.get("move", (0, 0, 0)))
                    around = Euler((math.radians(-pose.get("swing", 0)), math.radians(pose.get("tilt", 0)), math.radians(pose.get("turn", 0))), "XYZ").to_matrix()
                    here = rest[bone].inverted() @ around @ rest[bone]
                    joint = rig.pose.bones[bone]
                    turn = here.to_quaternion()
                    if bone in before and before[bone].dot(turn) < 0:
                        turn.negate()               # the short way round
                    before[bone] = turn
                    joint.rotation_quaternion, joint.location = turn, rest[bone].inverted() @ move
                    if bone in used or at in (0, 1):     # every clip says where all bones are, or they keep what the last one did
                        joint.keyframe_insert("rotation_quaternion", frame=frame)
                        joint.keyframe_insert("location", frame=frame)
            track = rig.animation_data.nla_tracks.new()
            track.name = name
            strip = track.strips.new(name, 0, action)
            strip.name = name
            rig.animation_data.action = None
            track.mute = True
        for name in self.order:
            rig.pose.bones[name].matrix_basis = Matrix()


def _skin(rows, sides):
    """The faces of rows of corners with a tip at both ends."""
    last = 1 + rows * sides
    faces = [(0, 1 + (k + 1) % sides, 1 + k) for k in range(sides)]
    for r in range(rows - 1):
        a, b = 1 + r * sides, 1 + (r + 1) * sides
        faces += [(a + k, a + (k + 1) % sides, b + (k + 1) % sides, b + k) for k in range(sides)]
    a = 1 + (rows - 1) * sides
    return faces + [(a + k, a + (k + 1) % sides, last) for k in range(sides)]


def finish():
    """`qge blender` calls this when the script is over."""
    for figure in _figures:
        figure.finish()
