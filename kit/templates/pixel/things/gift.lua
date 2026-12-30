-- Something that he can do from now on: `gives` is the name of a field in state, `says` tells him what it is for.
local WORLD = require "world"

local Gift = { sprite = "gift", sprite_height = 1.6, frames = 8, frame_rate = 10, glow = 1.2, shadow = false, shape = "circle", sensor = true, flies = true,
  lamp = "#60ffc8", lamp_range = 5, lamp_power = 4, lamp_height = 0, time = 0, gives = "", says = "", high = 0 }

function Gift.on_spawn(me, state)
  if WORLD.taken(state.world, me) then me:remove() else me.high = me.z + 0.8 end
end

function Gift.on_tick(me)
  me.time = me.time + 1
  me.z = me.high + 0.15 * qge.sin(me.time * 3)
end

function Gift.on_touch(me, other, state)
  if other.kind ~= "hero" or me.fade_ticks > 0 then return end
  state[me.gives] = true
  WORLD.take(state.world, me)
  state.says, state.says_left = me.says, 240
  qge.flash(0x60FFC830, 24)
  qge.sparks { at = me, z = me.z, count = 40, speed = 5, gravity = 0, seconds = 0.8, color = 0x60FFC8FF }
  me.fade_ticks = 10
end

return Gift
