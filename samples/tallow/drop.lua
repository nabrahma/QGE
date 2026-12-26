-- What spitters throw, and what falls when the ringer rings. A blow of the snuffer bursts it.
local Drop = {
  shape = "circle", radius = 0.22, solid = true, ghost = true, team = 2, falls = 0.5, time = 0, hp = 1,
  sprite = "drop", sprite_height = 0.8, frames = 4, frame_rate = 10, shadow = false,
  lamp = "#60d0b0", lamp_range = 3, lamp_power = 1.5, lamp_height = 0.2,
}

function Drop.on_tick(me, state)
  me.time = me.time + 1
  me.roll = -qge.turn_to(me.vx, me.vy)
  if me.on_ground or me.on_wall ~= 0 or me.on_ceiling or me.time > 300 then Drop.burst(me) end
end

function Drop.burst(me)
  qge.play("splash", { x = me.x, y = me.y, vary = 0.3, volume = 0.6 })
  qge.sparks { x = me.x, y = me.y + 0.2, count = 9, speed = 3.5, up = 3, size = 0.11, seconds = 0.4, color = 0x6FC8B0FF, cover = 1, glow = 0 }
  me:remove()
end

function Drop.on_touch(me, other, state)
  if other.kind ~= "tallow" then return end
  other:hurt(1, me, state)
  Drop.burst(me)
end

Drop.hurt = Drop.burst

return Drop
