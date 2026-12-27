-- A flame that burns where it was put: on a pillar when the room is warm, on a gift, on the ground behind a dash. It grows from
-- nothing to `high` and flickers. Only to be seen; whether it hurts is not its business.
local look = require "look"

local Flame = {
  model = "tongue", tint = "#ffb020", glow = 1.1, shadow = false, shape = "none", scale = { 0.4, 0.01, 0.4 },
  lamp_height = 0.4, lamp_flicker = 0.3, high = 0.8, time = 0,
}

function Flame.on_tick(me, state)
  me.time = me.time + 1
  me.sy = math.max(0.01, me.high * look.out(me.time / 14) * (1 + 0.14 * look.wave(me.time, 17, me.id * 47)))
  me.roll = 8 * look.wave(me.time, 8, me.id * 60)
end

return Flame
