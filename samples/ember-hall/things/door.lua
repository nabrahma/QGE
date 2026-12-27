-- The way out. It sinks into the ground when he has chosen a boon, and a light on the floor shows where to go.
local feel = require "feel"
local look = require "look"
local sound = require "sound"

local Door = {
  model = "door", tint = "#3a465a", shape = "box", solid = true, fixed = true,
  lamp = "#ffb060", lamp_power = 9, lamp_height = 1.2,
  time = 0,
}

function Door.on_spawn(me, state)
  qge.spawn("", me.x, me.z - 0.1, { model = "frame", tint = "#3a4250", fixed = true })
end

function Door.on_tick(me, state)
  if state.open == 0 then return end
  me.time = me.time + 1
  if me.time == 1 then
    me.solid, me.shape = false, "none"
    me.light = qge.spawn("", me.x, me.z + 1.5, { mark = "spot", mark_radius = 1.8, mark_color = 0xFFB06038, mark_glow = 0.6 })
    sound("door", me)
    qge.shake(0.05, feel.door.sinks)
  end
  local down = look.mix(0, 1, me.time / feel.door.sinks)
  me.y = -(me.sy + 0.1) * down
  me.lamp_height, me.lamp_range = 1.2 - me.y, 7 * down     -- counted from the door, so the light stays in the passage
  me.light.mark_glow = down * (0.7 + 0.25 * look.wave(me.time, 4))
  if me.time % 4 == 0 and down < 1 then
    qge.sparks { x = me.x, z = me.z + 0.4, y = 0.1, count = 4, speed = 1.6, up = 0.6, gravity = 0, size = 0.8, seconds = 0.6, image = "dust", color = 0x6E7888C0, cover = 1, glow = 0 }
  end
  local keeper = qge.find("Keeper")
  if state.leaving == 0 and down >= 1 and keeper.hp > 0 and keeper:distance(me) < 1.3 then state.leaving = 1 end
end

return Door
