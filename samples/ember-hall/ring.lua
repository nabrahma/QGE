-- The ring that the oldest warden sends over the ground. It runs outwards and hurts him where it passes, unless he dashes through.
local feel = require "feel"

local my = feel.ring
local Ring = {
  shape = "none", mark = "ring", mark_width = my.wide, mark_color = 0xFF5A20E0, mark_glow = 1.3, team = 2, time = 0,
}

function Ring.on_tick(me, state)
  me.time = me.time + 1
  me.mark_radius = me.mark_radius + my.speed / 60
  if me.mark_radius >= my.to and me.fade_ticks == 0 then me.fade_ticks = 8 end
  if me.fade_ticks > 0 then return end
  local keeper = qge.find("Keeper")
  local far = me:distance(keeper)
  if math.abs(far - me.mark_radius + my.wide / 2) < my.wide / 2 + 0.2 then
    me:look_at(keeper)
    keeper:hurt(1, me, state)
  end
end

return Ring
