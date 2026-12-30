-- Tallow. How he runs and jumps stands in runner.lua; here is what he strikes with, what hurts him, and which picture shows him.
-- His body is this thing. Three others hang on it: his picture, his flame, and the light behind the snuffer.
local WORLD = require "world"
local feel = require "feel"
local runner = require "runner"
local wicks = require "wicks"

local F = feel.hero
local RUN = runner(F.run)

-- The pictures of tallow@8x5: the first, how many, and how many ticks each stays.
local STAND, RUNS, RISE, FALL, LAND, SLIDE, DASH = { 0, 8, 9 }, { 8, 8, 4 }, { 16, 2, 5 }, { 18, 2, 6 }, { 20, 2, 5 }, { 22, 2, 9 }, { 24, 3, 4 }
local HURT, OUT, REST = 27, { 28, 2, 14 }, 30
local AHEAD, UP, DOWN = 32, 36, 39

local Tallow = {
  name = "Tallow",
  shape = "box", size = { 0.55, 0.5, 1.35 }, solid = true, team = 1,
  lamp = "#ffb765", lamp_range = 7.5, lamp_power = 5, lamp_height = 1.5, lamp_flicker = 0.25,
  time = 0, striking = 0, way = "ahead", safe = 0, still = 0, landed = 0, resting = false, was_on = 0,
}

function Tallow.on_spawn(me, state)
  me.hp = state.hp
  if state.back_left > 0 then me.safe = F.grace end        -- he comes from the thorns
  me.look = qge.spawn("", 0, -0.15, { parent = me, y = -0.05, sprite = "tallow", sprite_height = 2.4, shadow = false })
  me.fire = qge.spawn("", 0, 1.35, { parent = me, y = -0.08, sprite = "flame", sprite_height = 0.8, frames = 4, frame_rate = 9, shine = true, glow = 1.4, shadow = false })
  me.light = qge.spawn("", 0, 0, { parent = me, y = -0.12, sprite = "slash", sprite_height = 2.3, shine = true, glow = 1.5, hidden = true, shadow = false })
end

-- ---- blows: ahead, upwards, or down while he is in the air. What he strikes below him throws him up again ----
local function strike(me, state, input)
  me.way = input.move_z > 0.5 and "up" or input.move_z < -0.5 and not me.on_ground and "down" or "ahead"
  me.striking = F.blow + F.rest
  local turn = me.way == "up" and 180 or me.way == "down" and 0 or 90 * me.facing
  qge.play("swing", { x = me.x, z = me.z, vary = 0.25, volume = 0.7 })
  local soft, hard = false, false
  for _, other in ipairs(qge.hit(me, { distance = F.reach, width = F.wide, turn = turn, team = 2 })) do
    if not other.gone and other.hurt then
      soft = true
      if other.hard then hard = true end
      other:hurt(1, me, state)
    end
  end
  if not soft then return end
  if me.way == "down" then RUN.bounce(me, F.bounce) elseif me.way == "ahead" then RUN.push(me, -me.facing * F.push, me.vz, 5) end
  if hard then
    local dx, dz = qge.direction(turn)
    qge.play("clink", { x = me.x, z = me.z, vary = 0.2 })
    qge.sparks { x = me.x + dx * 1.2, z = me.z + 0.7 + dz * 1.2, count = 9, speed = 6, size = 0.06, color = 0xFFE0A0FF }
  end
end

local function show_blow(me)
  local gone = F.blow + F.rest - me.striking               -- ticks since it began
  local light = me.light
  light.hidden = gone >= 8
  if light.hidden then return end
  light.frame = math.min(3, gone // 2)
  if me.way == "ahead" then
    light.roll, light.x, light.z, light.flip = 0, me.facing * 0.85, -0.45, me.facing < 0
  else                                                     -- the same crescent, turned: its open side to him
    light.roll = me.way == "up" and 90 or -90
    light.flip, light.x, light.z = false, 0, 0
    if me.way == "up" then light.x, light.z = 1.15, 1.75 else light.x, light.z = -1.15, -0.35 end
  end
end

-- ---- which picture ----
local function picture(me, sheet, ticks)
  return sheet[1] + (ticks // sheet[3]) % sheet[2]
end
local function frame_now(me, state)
  if me.hp <= 0 then return OUT[1] + math.min(1, me.time // OUT[3]) end
  if me.resting then return REST end
  if me.no_steer > 0 and me.safe > F.grace - 14 then return HURT end
  local gone = F.blow + F.rest - me.striking
  if me.striking > 3 then
    if me.way == "down" then return DOWN end
    if me.way == "up" then return UP + math.min(2, gone // 4) end
    return AHEAD + math.min(3, (gone + 2) // 3)
  end
  local now = me.doing_now
  if now == "dash" then return DASH[1] + math.min(2, (F.run.dash or 11) // DASH[3] - me.dashing // DASH[3]) end
  if now == "slide" then return picture(me, SLIDE, me.time) end
  if now == "rise" then return RISE[1] + (me.vz < 6 and 1 or 0) end
  if now == "fall" then return FALL[1] + (me.vz < -7 and 1 or 0) end
  if now == "run" then return picture(me, RUNS, me.steps or 0) end
  if me.landed > 0 then return LAND[1] + (me.landed < 5 and 1 or 0) end
  return picture(me, STAND, me.time)
end
local function show(me, state)
  local look, frame = me.look, frame_now(me, state)
  look.frame, look.flip = frame, me.facing < 0
  local wick = wicks[frame + 1]
  me.fire.x, me.fire.z = wick[1] * me.facing, wick[2] - 0.22
  me.fire.roll = math.max(-35, math.min(35, me.vx * 3))   -- it stays behind
  local strength = me.hp <= 0 and 0 or 0.55 + 0.45 * me.hp / state.full
  me.fire.sprite_height, me.fire.hidden = 0.8 * math.max(0.1, strength), me.hp <= 0
  me.lamp_power = 5 * strength
  look.tint = me.safe > 0 and me.safe % 8 < 3 and me.hp > 0 and "#ffffff70" or "#ffffff"
  show_blow(me)
end

local function dust(me, count, way)
  qge.sparks { x = me.x, z = me.z + 0.08, count = count, speed = 2.2, up = 1, size = 0.16, seconds = 0.4, gravity = 3, color = 0x9FB2C480, cover = 1, glow = 0, turn = way and 90 * way or nil, width = way and 70 or nil }
end

-- What he heard and what flies up when runner.lua says that something has happened.
local function tell(me, did)
  if did.jumped or did.kicked then
    qge.play("hop", { x = me.x, z = me.z, vary = 0.2, volume = 0.6 })
    dust(me, 5, did.kicked and me.facing)
  end
  if did.doubled then
    qge.play("hop", { x = me.x, z = me.z, pitch = 1.4, volume = 0.7 })
    qge.sparks { x = me.x, z = me.z + 0.2, count = 14, speed = 3.5, up = -1, gravity = 0, size = 0.1, seconds = 0.35, color = 0xFFC070FF }
  end
  if did.dashed then
    qge.play("draught", { x = me.x, z = me.z, vary = 0.1 })
    dust(me, 8, -me.facing)
  end
  if did.landed and did.landed > 6 then
    me.landed = 10
    qge.play("land", { x = me.x, z = me.z, volume = math.min(1, did.landed / 18), vary = 0.2 })
    dust(me, did.landed > 14 and 9 or 4)
  end
end

function Tallow.on_tick(me, state, input)
  me.time, me.safe, me.striking, me.landed = me.time + 1, me.safe - 1, me.striking - 1, me.landed - 1
  if me.hp <= 0 then
    me.vx = 0
    if me.time == 2 then qge.sparks { x = me.x, z = me.z + 1.6, count = 20, speed = 1.4, up = 1.5, gravity = -1, size = 0.22, seconds = 1.4, color = 0x707684A0, cover = 1, glow = 0 } end
    return show(me, state)
  end
  if state.map or state.won then
    RUN.stop(me)
    return show(me, state)
  end
  if state.back_left > F.thorns - F.stands and me.time < F.stands then              -- back from the thorns, and out of breath
    RUN.stop(me)
    return show(me, state)
  end
  if me.resting then                                       -- on a bench, until he moves
    RUN.stop(me)
    if input.move_x ~= 0 or input:pressed("jump") or input:pressed("attack") then me.resting = false end
    return show(me, state)
  end
  tell(me, RUN.tick(me, input, { dash = state.draught, wall = state.hooks, double = state.updraught }))
  if input:pressed("attack") and me.striking <= 0 then strike(me, state, input) end
  me.steps = (me.steps or 0) + 1
  if me.on_ground and not me.stands_on and me.safe <= 0 and qge.land(me.x - 0.6, me.z - 0.5) and qge.land(me.x + 0.6, me.z - 0.5) then
    state.safe_x, state.safe_z = me.x, me.z                -- firm ground: from thorns he comes back to here
  end
  if me.crushed then Tallow.hurt(me, 1, me, state) end
  show(me, state)
end

-- Whoever hits him calls this: tallow:hurt(1, me, state).
function Tallow.hurt(me, amount, from, state)
  if me.hp <= 0 or me.safe > 0 or state.won then return false end
  me.hp = me.hp - amount
  state.hp, me.safe, me.resting, me.striking = me.hp, F.grace, false, 0
  RUN.push(me, from.x < me.x and 7 or -7, 9, 14)
  me.look.flash_ticks = 8
  qge.play(me.hp > 0 and "hurt" or "out")
  qge.freeze(me.hp > 0 and F.stop or 16)
  qge.shake(0.3, 22)
  qge.flash(0xFF503038, 10)
  qge.sparks { x = me.x, z = me.z + 0.9, count = 14, speed = 5, size = 0.12, seconds = 0.6, color = 0xECE3CCFF, cover = 1, glow = 0 }       -- wax
  if me.hp <= 0 then me.time = 0 end
  return true
end

return Tallow
