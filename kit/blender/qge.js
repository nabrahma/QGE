// Figures from simple parts, for scripts that `qge blender` gives to Baku: import { Figure } from 'qge'. It is qge.py in JavaScript, with the
// same names, the same order of everything and the same corners. Whoever changes one of them changes the other.
//
//     import { Figure } from 'qge';
//     const f = new Figure('knight', { skin: '#c26e56', cloth: '#3f5aa6' });
//     f.bone('hips', [0, 0, 0.9]);
//     f.bone('chest', [0, 0, 1.1], 'hips');
//     f.limb('chest', [0, 0, 1.1], [0, 0, 1.4], 0.16, 0.2, 'cloth');
//     f.pair('arm', [0.25, 0, 1.4], 'chest');                                   // arm.l and arm.r
//     f.pair_limb('arm', [0.25, 0, 1.4], [0.3, 0, 1.0], 0.06, 0.05, 'skin');
//     f.clip('wave', 1.0, { 0: { 'arm.l': 0 }, 0.5: { 'arm.l': [160, 0, 20] }, 1: { 'arm.l': 0 } });
import bpy from 'bpy';
import { Vector, Matrix, Euler, Quaternion } from 'mathutils';

const FPS = 30;
const figures = [];
const SIDES = [['.l', 1], ['.r', -1]];

const rad = (degrees) => degrees * Math.PI / 180;
const plus = (a, b, s = 1) => [a[0] + b[0] * s, a[1] + b[1] * s, a[2] + b[2] * s];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const unit = (a) => { const l = Math.hypot(...a); return a.map((v) => v / l); };
const some = (names) => names.join(', ') || 'none';

function beside([x, y, z]) {                        // any way at a right angle to this one, chosen as Vector.orthogonal() in Python chooses it
  const [a, b, c] = [Math.abs(x), Math.abs(y), Math.abs(z)];
  if (a > b && a > c) return [-y - z, x, x];
  return b > c && !(a > b) ? [y, -x - z, y] : [z, z, -x - y];
}

function linear(byte) {
  const v = byte / 255;
  return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
}

export function material(name, color, glow = 0) {   // color: "#3f5aa6", exactly as in style.txt
  if (!/^#?[0-9a-f]{6}$/i.test(color)) throw new Error(`${name}: a colour is written #rrggbb, not ${color}`);
  const text = color.replace('#', ''), rgba = [0, 2, 4].map((i) => linear(parseInt(text.slice(i, i + 2), 16))).concat(1);
  const made = bpy.data.materials.new(name);
  if (!made.node_tree) made.use_nodes = true;
  const shader = Array.from(made.node_tree.nodes).find((n) => n.type === 'BSDF_PRINCIPLED');
  shader.inputs.get('Base Color').default_value = rgba;
  shader.inputs.get('Roughness').default_value = 1;
  if (glow) {
    shader.inputs.get('Emission Color').default_value = rgba;
    shader.inputs.get('Emission Strength').default_value = glow;
  }
  made.diffuse_color = rgba;
  return made;
}

function skin(rows, sides) {                        // the faces of rows of corners with a tip at both ends
  const last = 1 + rows * sides, faces = [], end = 1 + (rows - 1) * sides;
  for (let k = 0; k < sides; k++) faces.push([0, 1 + (k + 1) % sides, 1 + k]);
  for (let r = 0; r < rows - 1; r++) for (let k = 0; k < sides; k++) {
    const a = 1 + r * sides, b = a + sides;
    faces.push([a + k, a + (k + 1) % sides, b + (k + 1) % sides, b + k]);
  }
  for (let k = 0; k < sides; k++) faces.push([end + k, end + (k + 1) % sides, last]);
  return faces;
}

export class Figure {
  constructor(name, colors = {}) {
    this.name = name;
    this.colors = new Map(Object.entries(colors).map(([n, c]) => [n, material(n, c)]));
    this.bones = new Map(); this.parts = []; this.clips = [];
    figures.push(this);
  }
  // ---- bones: `at` is the place it turns around ----
  bone(name, at, parent = null) {
    if (this.bones.has(name)) throw new Error(`there are two bones called ${name}`);
    if (parent !== null && !this.bones.has(parent)) throw new Error(`${name}: there is no bone ${parent}. There are ${some([...this.bones.keys()])}`);
    this.bones.set(name, { at, parent });
  }
  pair(name, at, parent = null) {
    for (const [side, s] of SIDES) this.bone(name + side, [at[0] * s, at[1], at[2]], parent !== null && this.bones.has(parent + side) ? parent + side : parent);
  }
  // ---- parts ----
  mesh(bone, corners, faces, color, smooth = true) {
    if (!this.bones.has(bone)) throw new Error(`there is no bone ${bone}. There are ${some([...this.bones.keys()])}`);
    if (!this.colors.has(color)) throw new Error(`there is no colour ${color}. There are ${some([...this.colors.keys()])}: new Figure('knight', { skin: '#c26e56' })`);
    this.parts.push({ bone, corners, faces, color, smooth });
  }
  ball(bone, at, size, color, sides = 12) {         // size: a radius, or three of them
    const r = typeof size === 'number' ? [size, size, size] : size, rings = Math.max(Math.floor(sides / 2), 3), corners = [[at[0], at[1], at[2] - r[2]]];
    for (let i = 1; i < rings; i++) {
      const up = -Math.PI / 2 + Math.PI * i / rings;
      for (let k = 0; k < sides; k++) {
        const t = 2 * Math.PI * k / sides;
        corners.push([at[0] + r[0] * Math.cos(up) * Math.cos(t), at[1] + r[1] * Math.cos(up) * Math.sin(t), at[2] + r[2] * Math.sin(up)]);
      }
    }
    corners.push([at[0], at[1], at[2] + r[2]]);
    this.mesh(bone, corners, skin(rings - 1, sides), color);
  }
  limb(bone, a, b, thick_a, thick_b, color, sides = 10) {       // a round piece from a to b, with round ends
    const long = plus(b, a, -1);
    if (Math.hypot(...long) < 1e-6) throw new Error('a limb needs two places that are not the same');
    const way = unit(long), side = unit(beside(way)), other = cross(way, side);
    const rows = [[0.9, 0.45], [0.5, 0.87]].map(([s, c]) => [plus(a, way, -thick_a * s), thick_a * c]);
    rows.push([a, thick_a], [b, thick_b], ...[[0.5, 0.87], [0.9, 0.45]].map(([s, c]) => [plus(b, way, thick_b * s), thick_b * c]));
    const corners = [plus(a, way, -thick_a)];
    for (const [middle, r] of rows) for (let k = 0; k < sides; k++) {
      const t = 2 * Math.PI * k / sides;
      corners.push(plus(plus(middle, side, Math.cos(t) * r), other, Math.sin(t) * r));
    }
    corners.push(plus(b, way, thick_b));
    this.mesh(bone, corners, skin(rows.length, sides), color);
  }
  // at: its middle. size: width, depth, height. turn: degrees around x, y, z. taper: how much narrower it is at the top.
  box(bone, at, size, color, { turn = [0, 0, 0], taper = 1 } = {}) {
    const around = Euler(turn.map(rad)).to_matrix(), corners = [];
    for (const z of [-1, 1]) for (const y of [-1, 1]) for (const x of [-1, 1]) {
      const t = z > 0 ? taper : 1;
      corners.push(plus(at, around.matmul(Vector([x * size[0] / 2 * t, y * size[1] / 2 * t, z * size[2] / 2])).toArray()));
    }
    this.mesh(bone, corners, [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]], color, false);
  }
  pair_limb(bone, a, b, ...more) {
    for (const [side, s] of SIDES) this.limb(bone + side, [a[0] * s, a[1], a[2]], [b[0] * s, b[1], b[2]], ...more);
  }
  pair_ball(bone, at, ...more) {                    // on bone.l and bone.r, or both on the one bone, as eyes are
    for (const [side, s] of SIDES) this.ball(this.bones.has(bone + side) ? bone + side : bone, [at[0] * s, at[1], at[2]], ...more);
  }
  pair_box(bone, at, size, color, { turn = [0, 0, 0], taper = 1 } = {}) {
    for (const [side, s] of SIDES) this.box(this.bones.has(bone + side) ? bone + side : bone, [at[0] * s, at[1], at[2]], size, color, { turn: [turn[0], turn[1] * s, turn[2] * s], taper });
  }
  // ---- animations: { 0: pose, 0.5: pose, 1: pose }. A pose is { 'arm.l': swing }, [swing, turn, tilt], or { swing, turn, tilt, move: [x, y, z] } ----
  clip(name, seconds, keys) {
    const all = Object.entries(keys).map(([at, pose]) => [Number(at), pose]).sort((a, b) => a[0] - b[0]);
    for (const [, pose] of all) for (const bone of Object.keys(pose)) {
      if (!this.bones.has(bone)) throw new Error(`clip ${name}: there is no bone ${bone}. There are ${some([...this.bones.keys()])}`);
    }
    if (!all.length || all[0][0] !== 0 || all[all.length - 1][0] !== 1) throw new Error(`clip ${name}: the keys go from 0 to 1`);
    this.clips.push([name, seconds, all]);
  }

  finish() {
    if (this.done) return;
    this.done = true;
    const scene = bpy.context.scene, rig = bpy.data.objects.new(this.name + ' bones', bpy.data.armatures.new(this.name + ' bones'));
    scene.collection.objects.link(rig);
    bpy.context.view_layer.objects.active = rig;
    bpy.ops.object.mode_set({ mode: 'EDIT' });
    for (const [name, { at, parent }] of this.bones) {
      const made = rig.data.edit_bones.new(name);
      made.head = at;
      made.tail = plus(at, [0, 0, 0.1]);
      if (parent !== null) made.parent = rig.data.edit_bones.get(parent);
    }
    bpy.ops.object.mode_set({ mode: 'OBJECT' });

    const corners = [], faces = [], slots = [], soft = [], groups = new Map(), names = [...this.colors.keys()];
    for (const part of this.parts) {
      const first = corners.length;
      for (const c of part.corners) corners.push(c);
      for (const f of part.faces) { faces.push(f.map((i) => first + i)); slots.push(names.indexOf(part.color)); soft.push(part.smooth); }
      if (!groups.has(part.bone)) groups.set(part.bone, []);
      for (let i = first; i < corners.length; i++) groups.get(part.bone).push(i);
    }
    const data = bpy.data.meshes.new(this.name);
    data.from_pydata(corners, [], faces);
    for (const made of this.colors.values()) data.materials.append(made);
    data.polygons.foreach_set('material_index', slots);
    data.polygons.foreach_set('use_smooth', soft);
    data.validate();
    const body = bpy.data.objects.new(this.name, data);
    scene.collection.objects.link(body);
    for (const [bone, which] of groups) body.vertex_groups.new({ name: bone }).add(which, 1, 'REPLACE');
    body.parent = rig;
    body.modifiers.new('bones', 'ARMATURE').object = rig;
    if (this.clips.length) this.animate(rig);
  }

  animate(rig) {
    const names = [...this.bones.keys()], rest = new Map(names.map((n) => [n, rig.data.bones.get(n).matrix_local.to_3x3()]));
    rig.animation_data_create();
    bpy.context.scene.render.fps = FPS;
    for (const name of names) rig.pose.bones.get(name).rotation_mode = 'QUATERNION';
    for (const [name, seconds, keys] of this.clips) {
      const action = bpy.data.actions.new(name), before = new Map(), used = new Set(keys.flatMap(([, pose]) => Object.keys(pose)));
      rig.animation_data.action = action;
      for (const [at, all] of keys) for (const bone of names) {
        let pose = all[bone] ?? 0;
        if (typeof pose === 'number') pose = { swing: pose };
        else if (Array.isArray(pose)) pose = { swing: pose[0], turn: pose[1], tilt: pose[2] };
        const around = Euler([rad(-(pose.swing ?? 0)), rad(pose.tilt ?? 0), rad(pose.turn ?? 0)], 'XYZ').to_matrix(), back = rest.get(bone).inverted();
        let turn = back.matmul(around).matmul(rest.get(bone)).to_quaternion();
        if (before.has(bone) && before.get(bone).dot(turn) < 0) turn = Quaternion([-turn.w, -turn.x, -turn.y, -turn.z]);      // the short way round
        before.set(bone, turn);
        const joint = rig.pose.bones.get(bone), frame = at * seconds * FPS;
        joint.rotation_quaternion = turn;
        joint.location = back.matmul(Vector(pose.move ?? [0, 0, 0]));
        if (used.has(bone) || at === 0 || at === 1) {          // every clip says where all bones are, or they keep what the last one did
          joint.keyframe_insert('rotation_quaternion', { frame });
          joint.keyframe_insert('location', { frame });
        }
      }
      const track = rig.animation_data.nla_tracks.new();
      track.name = name;
      track.strips.new(name, 0, action).name = name;
      rig.animation_data.action = null;
      track.mute = true;
    }
    for (const name of names) rig.pose.bones.get(name).matrix_basis = Matrix();
  }
}

export function finish() {                          // `qge blender` calls this when the script is over
  for (const figure of figures) figure.finish();
}
