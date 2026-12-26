-- The bodies of the keeper and of his foes: models from make/figures.py, and which of their animations is shown when. The rules
-- decide with their own clock and never wait for an animation; they only say how far it is.
local look = require "look"

local figures = {}
local HOT, COLD = "#ff5200", "#39414e"

-- A figure is a thing that has a body on the ground, and `body` is what one sees of it.
function figures.body(me, model, more)
  local fields = { clip = "idle", clip_blend = 0.1, flash = "#ffffffb8" }
  for name, value in pairs(more or {}) do fields[name] = value end
  me.body = look.part(me, model, { 1, 1, 1 }, "#ffffff", fields)
end

-- The animation as it is `time` ticks after its start. fast: 2 shows it twice as quickly. The engine goes on by one tick after
-- this, so that it glides on a screen with more than 60 pictures a second.
function figures.show(me, clip, time, fast)
  local body = me.body
  fast = fast or 1
  if body.clip ~= clip then body.clip, body.clip_loop = clip, false end
  body.clip_speed, body.clip_time, body.x = fast, math.max(0, time - 1) / 60 * fast, 0
end

-- One that goes round and round, such as running.
function figures.loop(me, clip, fast)
  local body = me.body
  if body.clip ~= clip then body.clip, body.clip_loop = clip, true end
  body.clip_speed, body.x = fast or 1, 0
end

-- Runs as fast as it really went in this tick, so that no foot slides. `usual`: how fast a foot on the ground goes back in the clip.
function figures.go(me, usual)
  if me.fast == 0 then return figures.loop(me, "idle") end
  if me.body.clip ~= "run" then
    figures.loop(me, "run")
    me.body.clip_time = me.phase / 60
  end
  figures.loop(me, "run", me.fast / usual)
  me.fast = 0
end

-- Shaken by a blow that does not stop it: on top of whatever the body does, from the chest up.
function figures.flinch(me) me.body:play("hurt", { add = true, from = "chest", again = true, blend = 0.05 }) end

-- The head follows somebody. nil: nobody.
function figures.watch(me, other) me.body:aim_joint("head", other) end

-- Something hot that hangs on a joint of the body: it glows before a blow. heat from 0 to 1.
local function hot(me, joint, model, size, range, more)
  local fields = { joint = joint, lamp = "#ff5a20", lamp_power = 5, lamp_height = 0, shadow = false }
  for name, value in pairs(more or {}) do fields[name] = value end
  local one = look.part(me.body, model, size, COLD, fields)
  one.range = range
  return one
end
local function heat_up(one, heat, size)
  one.glow, one.lamp_range = heat * 2, heat * one.range
  one.tint = heat > 0 and HOT or COLD
  if size then one.sx, one.sy, one.sz = size, size, size end
end

function figures.husk(me)
  figures.body(me, "husk")
  me.claw = hot(me, "claw", "coal", { 0.14, 0.14, 0.14 }, 3.4)
end
function figures.heat_husk(me, heat) heat_up(me.claw, heat, 0.14 + heat * 0.24) end

function figures.spitter(me)
  figures.body(me, "spitter")
  me.mouth = hot(me, "mouth", "coal", { 0.3, 0.3, 0.3 }, 3.4)
end
function figures.heat_spitter(me, heat) heat_up(me.mouth, heat, 0.3 + heat * 0.2) end

-- So large that all of it in white would blind.
function figures.warden(me)
  figures.body(me, "warden", { flash = "#ffffff80" })
  me.seam = hot(me, "shield", "cracks", { 1, 1, 1 }, 6, { y = -0.04, lamp_power = 4 })
  me.crack = hot(me, "shield", "cracks", { 1.05, 1, 1.05 }, 0, { y = 0.215 })
end
function figures.heat_warden(me, heat)
  heat_up(me.seam, heat)
  heat_up(me.crack, heat)
end

return figures
