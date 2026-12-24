-- How the figures stand: built from simple shapes until they have models. A figure is a thing with a body and without a shape
-- of its own, and its parts hang on it. The engine leans one part at a time (`pitch`), so what sits on top is carried along here.
local look = {}

function look.mix(from, to, part) return from + (to - from) * math.max(0, math.min(1, part)) end

-- Quick at first, then slow: how everything moves that has been thrown.
function look.out(part)
  part = 1 - math.max(0, math.min(1, part))
  return 1 - part * part * part
end

local function part(me, model, scale, tint, more)
  local fields = { parent = me, model = model, scale = scale, tint = tint }
  for name, value in pairs(more or {}) do fields[name] = value end
  return qge.spawn("", 0, 0, fields)
end

-- A stick that stands on (x, y, z), turned and leaned. Gives back where its other end is.
local function stick(thing, x, y, z, turn, pitch, long)
  local dx, dz = qge.direction(turn)
  local up, along = qge.cos(pitch) * long, qge.sin(pitch) * long
  thing.x, thing.y, thing.z, thing.turn, thing.pitch, thing.sy = x, y, z, turn, pitch, long
  return x + dx * along, y + up, z + dz * along
end

-- ---- the keeper: a cloak, a hood and the staff with the lamp ----
local STAFF = 1.95

function look.keeper(me)
  me.cloak = part(me, "cone", { 0.95, 1.5, 0.95 }, "#4a6cb0")
  me.hood = part(me, "sphere", { 0.52, 0.52, 0.52 }, "#6f92d8")
  me.face = part(me, "sphere", { 0.34, 0.34, 0.34 }, "#0a0c14", { shadow = false })
  me.staff = part(me, "cylinder", { 0.07, STAFF, 0.07 }, "#8a7a68")
  me.fire = part(me, "sphere", { 0.3, 0.3, 0.3 }, "#ffb050", { glow = 2.6, shadow = false,
    lamp = "#ffa04c", lamp_range = 10, lamp_power = 6, lamp_height = 0.35, lamp_flicker = 0.15 })
end

-- lean: degrees forwards. high: 1 as he is, less when he crouches. staff_turn beside the way he looks, staff_pitch: 0 is upright,
-- 90 level. grip: metres above the ground.
function look.pose_keeper(me, lean, high, staff_turn, staff_pitch, grip)
  local tall = 1.5 * high
  me.cloak.pitch, me.cloak.sy = lean, tall
  local wide = 0.95 * (1 + (1 - high) * 0.6)
  me.cloak.sx, me.cloak.sz = wide, wide
  me.cloak.x, me.hood.x = 0, 0
  local ahead, up = qge.sin(lean), qge.cos(lean)
  me.hood.y, me.hood.z = up * tall * 0.72, ahead * tall * 0.72
  me.face.y, me.face.z = me.hood.y + 0.06, me.hood.z + 0.15
  local dx, dz = qge.direction(staff_turn)
  local level = math.abs(qge.sin(staff_pitch))             -- a level staff is held in front of him, an upright one at his side
  local x, z = look.mix(0.5, dx * 0.15, level), look.mix(0.1, dz * 0.15, level)
  local tx, ty, tz = stick(me.staff, x, grip, z, staff_turn, staff_pitch, STAFF)
  me.fire.x, me.fire.y, me.fire.z = tx, math.max(0.02, ty - 0.12), tz
end

-- The light that the lamp leaves in the air when it sweeps from one angle to another in this tick: short flat pieces along the
-- way, wider at the head than at the tail. They fade one after the other, so the sweep closes up behind the lamp.
-- level: around him, from side to side. Otherwise over his head, from behind to the front.
function look.sweep(me, level, from, to, head, reach)
  local n = math.max(1, math.floor(math.abs(to - from) / 15 + 0.5))
  local step = (to - from) / n
  local long = reach * math.abs(step) * 3.1416 / 180 + 0.03
  for i = 1, n do
    local at = from + step * (i - 0.5)
    local wide = 0.07 + 0.42 * qge.sin(170 * (head - (n - i) / n * 0.4))
    local fields = { model = "box", tint = "#ffd9a0", glow = 1.5, shadow = false, fade_ticks = 7 + math.floor(head * 3) }
    local r = reach - wide / 2 - 0.1
    if level then
      local x, z = qge.direction(me.turn + at)
      fields.y, fields.turn, fields.scale = 0.72, me.turn + at, { long, 0.02, wide }
      qge.spawn("", me.x + x * r, me.z + z * r, fields)
    else
      local x, z = qge.direction(me.turn)
      local ahead, up = qge.sin(at) * r, qge.cos(at) * r
      fields.y, fields.turn, fields.pitch, fields.scale = math.max(0.05, 0.7 + up), me.turn, at, { 0.05, wide, long }
      qge.spawn("", me.x + x * ahead, me.z + z * ahead, fields)
    end
  end
end

-- What stays in the air behind a dash.
function look.shade(me)
  local fields = { turn = me.turn, fade_ticks = 14, glow = 0.35, shadow = false }
  for _, one in ipairs { me.cloak, me.hood } do
    local dx, dz = qge.direction(me.turn)
    fields.model, fields.tint, fields.pitch = one.model, "#5f8cf048", one.pitch
    fields.scale, fields.y = { one.sx, one.sy, one.sz }, one.y
    qge.spawn("", me.x + dx * one.z, me.z + dz * one.z, fields)
  end
end

-- ---- the husk: thin and bent, one arm hangs, the other one strikes ----
function look.husk(me)
  me.trunk = part(me, "capsule", { 0.72, 1.35, 0.72 }, "#93a3b4")
  me.head = part(me, "sphere", { 0.4, 0.4, 0.4 }, "#c3ced8")
  me.arm = part(me, "cylinder", { 0.13, 1, 0.13 }, "#7f8fa0")
  me.idle = part(me, "cylinder", { 0.12, 0.8, 0.12 }, "#7f8fa0")
  me.claw = part(me, "sphere", { 0.26, 0.26, 0.26 }, "#7f8fa0", { lamp = "#ff5a20", lamp_power = 5, lamp_height = 0 })
end

-- lean and side: degrees forwards and sideways. arm: 180 hangs down, 0 points up, 90 forwards. heat: 0 to 1, how the claw glows.
function look.pose_husk(me, lean, side, arm, heat)
  me.trunk.x, me.trunk.pitch, me.trunk.roll = 0, lean, side
  local ahead, up = qge.sin(lean), qge.cos(lean)
  me.head.y, me.head.z, me.head.x = up * 1.12 + 0.05, ahead * 1.25 + 0.1, -qge.sin(side) * 1.1
  local y, z = up * 0.95, ahead * 0.95
  local tx, ty, tz = stick(me.arm, 0.32, y, z, 0, arm, 0.95)
  stick(me.idle, -0.32, y, z, 0, 165 + lean * 0.3, 0.75)
  me.claw.x, me.claw.y, me.claw.z = tx, ty - 0.13, tz
  me.claw.glow, me.claw.lamp_range = heat * 3.2, heat * 3.4
  me.claw.tint = heat > 0 and "#ff6a28" or "#7f8fa0"
  me.claw.sx = 0.26 + heat * 0.12
  me.claw.sy, me.claw.sz = me.claw.sx, me.claw.sx
end

function look.flash_husk(me, ticks)
  for _, one in ipairs { me.trunk, me.head, me.arm, me.idle } do one.flash_ticks = ticks end
end

-- While time stands still, whoever was just hurt trembles: every second tick to the other side.
function look.tremble(left)
  local x = left % 2 == 0 and 0.06 or -0.06
  for _, husk in ipairs(qge.things("husk")) do
    if husk.doing == "hurt" and husk.time == 0 then husk.trunk.x, husk.head.x = x, x end
  end
  local keeper = qge.find("Keeper")
  if keeper.reel == 10 then keeper.cloak.x, keeper.hood.x = x, x end
end

-- It falls apart: pieces that fly on, and ash that stays on the ground for a while.
function look.fall_apart(me, turn, speed)
  for i = 1, 8 do
    local dx, dz = qge.direction(turn + (qge.random(100) - 50) * 1.1)
    local fast, size = speed * (0.3 + qge.random(100) / 110), 0.12 + qge.random(100) / 550
    qge.spawn("shard", me.x + dx * 0.2, me.z + dz * 0.2, { y = 0.3 + i * 0.13, turn = qge.random(360), pitch = qge.random(180),
      scale = { size, size * 1.7, size }, vx = dx * fast, vz = dz * fast, vy = 1.5 + qge.random(100) / 30 })
  end
  qge.sparks { at = me, turn = turn, width = 130, count = 34, speed = 5.5, up = 2.5, size = 0.17, seconds = 0.7, color = 0x9AA8B8FF, cover = 1, glow = 0 }
  qge.sparks { at = me, turn = turn, width = 90, count = 18, speed = 8, size = 0.07, seconds = 0.5 }
  qge.spawn("shard", me.x, me.z, { stays = true, y = 0, model = "", mark = "spot", mark_radius = 1.2, mark_color = 0x05060AB0, mark_glow = 0 })
end

return look
