-- The big lamp in the middle of a hall. When the last foe has fallen, a spark flies to it, it catches fire, and the room turns warm.
local feel = require "feel"
local look = require "look"
local sound = require "sound"

local my = feel.lamp
local WARM = { sun_r = 0.95, sun_g = 0.62, sun_b = 0.40, sky_r = 0.24, sky_g = 0.25, sky_b = 0.36, ground_r = 0.16, ground_g = 0.11, ground_b = 0.10,
  exposure = 1.4, rim = 0.4, vignette = 0.42 }
local TONGUES = { { 0, 0, 1.5, 0.75 }, { 0.22, -0.1, 1.05, 0.5 }, { -0.2, -0.14, 1.15, 0.48 }, { 0.02, 0.2, 1.25, 0.5 } }  -- x, y, high, wide

local Lamp = { lamp = "#ffa04c", lamp_height = 1.9, lamp_flicker = 0.25, lamp_power = 16, doing = "cold", time = 0 }

local function begin(me, doing) me.doing, me.time = doing, 0 end

-- The spark from the last one who fell.
local function fly(me, state)
  local part = me.time / my.fly
  if me.time == 1 then
    me.spark = qge.spawn("", state.fell_x, state.fell_y, { model = "coal", tint = "#ffc070", glow = 4, shadow = false,
      scale = { 0.24, 0.24, 0.24 }, lamp = "#ffa04c", lamp_range = 5, lamp_power = 5 })
    sound("spark_flies", me.spark)
  end
  local spark = me.spark
  spark.x, spark.y = look.mix(state.fell_x, me.x, part), look.mix(state.fell_y, me.y, part)
  spark.z = 0.4 + 1.1 * part + 2.2 * qge.sin(180 * part)
  qge.sparks { at = spark, z = 0, count = 2, speed = 0.5, up = 0.3, gravity = 1, size = 0.08, seconds = 0.5 }
end

local function catch_fire(me, state)
  me.spark:remove()
  me.spark = nil
  begin(me, "burn")
  me.cold, me.tongues = {}, {}
  me.model = "lamp_burning"
  for name in pairs(WARM) do me.cold[name] = qge.room()[name] end
  for i, tongue in ipairs(TONGUES) do
    me.tongues[i] = qge.spawn("", me.x + tongue[1], me.y + tongue[2], { z = 1.25, model = "tongue", scale = { 0.01, 0.01, 0.01 },
      tint = i == 1 and "#ffb020" or "#ff9010", glow = i == 1 and 1.3 or 0.9, shadow = false })
  end
  sound("lamp_catches", me)
  qge.find("Keeper"):warm_up(state, my)
  qge.shake(0.07, 30)
  qge.spawn("ripple", me.x, me.y, { from = 0.8, to = 9, life = 46, mark_width = 0.2, mark_color = 0xFFB05860 })
  qge.sparks { at = me, z = 1.5, count = 70, speed = 4, up = 7, gravity = 5, seconds = 1.3, size = 0.1 }
end

local function burn(me)
  local grown = look.out(me.time / 16)
  local high = grown * (1 + 0.7 * (1 - look.out(me.time / 45)))                      -- it leaps up, then it burns calmly
  for i, one in ipairs(me.tongues) do
    local _, _, tall, wide = table.unpack(TONGUES[i])
    one.sz = tall * high * (1 + 0.14 * look.wave(me.time, 17, i * 95))
    one.sx, one.sy = wide * grown, wide * grown
    one.pitch, one.roll = 9 * look.wave(me.time, 9, i * 130), 9 * look.wave(me.time, 7, i * 50)
  end
  me.lamp_range = my.range * grown * (1 + 0.25 * (1 - look.out(me.time / 60)))
  if me.time % 7 == 0 then
    qge.sparks { at = me, z = 2, count = 2, speed = 0.7, up = 2.4, gravity = -0.5, seconds = 1.4, size = 0.07 }
  end
  local pillar = me.time % my.each == 0 and qge.things("pillar")[me.time // my.each]
  if pillar then                                           -- the fire goes on from pillar to pillar
    qge.spawn("flame", pillar.x, pillar.y, { z = pillar.sz + (pillar.sz < 1.8 and -0.1 or 0.16), high = 1.1, scale = { 0.55, 0.55, 0.01 }, lamp = "#ffa04c", lamp_range = 7, lamp_power = 7 })
    qge.sparks { at = pillar, z = pillar.sz + 0.2, count = 14, speed = 2, up = 4, gravity = 4, seconds = 0.8 }
    sound("pillar_catches", pillar)
  end
  if me.time > my.warm then return end
  local warm, room = look.mix(0, 1, me.time / my.warm), qge.room()
  for name, value in pairs(WARM) do room[name] = look.mix(me.cold[name], value, warm) end
end

function Lamp.on_tick(me, state)
  if state.quiet == 0 then return end
  me.time = me.time + 1
  if me.doing == "cold" then
    if me.time >= my.wait then begin(me, "spark") end
  elseif me.doing == "spark" then
    fly(me, state)
    if me.time >= my.fly then catch_fire(me, state) end
  else
    burn(me)
  end
end

return Lamp
