-- What is only to be seen: the parts that hang on a thing, the sweep of the lamp, what stays behind a dash, and the pieces of who falls.
local look = {}

function look.mix(from, to, part) return from + (to - from) * math.max(0, math.min(1, part)) end

-- Goes up and down between -1 and 1, `fast` degrees in a tick.
function look.wave(count, fast, shift) return qge.sin(count * fast + (shift or 0)) end

-- Quick at first, then slow: how everything moves that has been thrown.
function look.out(part)
  part = 1 - math.max(0, math.min(1, part))
  return 1 - part * part * part
end

function look.part(me, model, scale, tint, more)
  local fields = { parent = me, model = model, scale = scale, tint = tint }
  for name, value in pairs(more or {}) do fields[name] = value end
  return qge.spawn("", 0, 0, fields)                       -- every pose puts it where it belongs
end

-- The light that the lamp leaves in the air when it comes down over his head from one angle to another in this tick: short flat
-- pieces along the way, wider at the head than at the tail. They fade one after the other, so the sweep closes up behind the lamp.
function look.sweep(me, from, to, head, reach)
  local n = math.max(1, math.floor(math.abs(to - from) / 5 + 0.5))
  local step = (to - from) / n
  local long = reach * math.abs(step) * 3.1416 / 180
  for i = 1, n do
    local at = from + step * (i - 0.5)
    local wide = math.max(0.03, 0.05 + 0.3 * qge.sin(170 * (head - (n - i) / n * 0.4)))
    local r = reach - wide / 2 - 0.1
    local x, z = qge.direction(me.turn)
    local ahead, up = qge.sin(at) * r, qge.cos(at) * r
    qge.spawn("", me.x + x * ahead, me.z + z * ahead, { model = "box", tint = "#ffc068", glow = 1.1, shadow = false, fade_ticks = 7 + math.floor(head * 3),
      y = math.max(0.05, 0.7 + up), turn = me.turn, pitch = at, scale = { 0.05, wide, long } })
  end
end

-- The hits that go around him leave a painted one: assets/images/swing@4x2.png, made by make/paint.py. Its first four
-- pictures are the blow, in the other four it breaks up. The very first is left out: the lamp is faster than that. from_left: where the blow begins, as he sees it.
function look.swing(me, from_left, reach)
  qge.spawn("", 0, 0, { parent = me, y = 0.6, turn = 180, flip = from_left, sprite = "swing", sprite_way = "lies", sprite_height = 2 * reach, shine = true,
    shadow = false, glow = 0.5, frame = 1, frames = 7, frame_rate = 40, clip_loop = false, fade_ticks = 11 })
end

-- What stays in the air behind a dash.
function look.shade(me)
  qge.spawn("", me.x, me.z, { turn = me.turn, fade_ticks = 14, glow = 0.35, shadow = false, model = "keeper", tint = "#5f8cf048",
    clip = "dash", clip_loop = false, clip_speed = 0, clip_time = me.body.clip_time })
end

-- While time stands still, whoever was just hurt trembles: every second tick to the other side.
function look.tremble(left, foes)
  local x = left % 2 == 0 and 0.06 or -0.06
  for _, foe in ipairs(foes) do
    if foe.body.flash_ticks > 0 then foe.body.x = x end
  end
  local keeper = qge.find("Keeper")
  if keeper.reel == 10 then keeper.body.x = x end
end

-- It falls apart: its body breaks down, pieces fly on, and ash stays on the ground for a while.
function look.fall_apart(me, turn, speed, pieces)
  qge.spawn("", me.x, me.z, { model = me.body.model, tint = me.body.tint, turn = me.turn, scale = { me.sx, me.sy, me.sz }, clip = "die", clip_loop = false,
    fade_ticks = 20, flash = "#ffffff70", flash_ticks = 5, vx = me.vx, vz = me.vz })
  for i = 1, pieces do
    local dx, dz = qge.direction(turn + (qge.random(100) - 50) * 1.1)
    local fast, size = speed * (0.3 + qge.random(100) / 110), 0.12 + qge.random(100) / 550
    qge.spawn("shard", me.x + dx * 0.2, me.z + dz * 0.2, { y = 0.3 + i / pieces * 1.1 * me.radius / 0.34, turn = qge.random(360), pitch = qge.random(180),
      scale = { size, size * 1.7, size }, vx = dx * fast, vz = dz * fast, vy = 1.5 + qge.random(100) / 30 })
  end
  qge.sparks { at = me, turn = turn, width = 130, count = 9, speed = 4, up = 1.6, gravity = 2, size = 0.9, seconds = 0.7, image = "dust", color = 0x9AA8B8FF, cover = 1, glow = 0 }
  qge.sparks { at = me, turn = turn, width = 90, count = 18, speed = 8, size = 0.07, seconds = 0.5 }
  qge.spawn("shard", me.x, me.z, { stays = true, y = 0, model = "", mark = "spot", mark_radius = 0.5 + me.radius, mark_color = 0x05060A70, mark_glow = 0 })
end

return look
