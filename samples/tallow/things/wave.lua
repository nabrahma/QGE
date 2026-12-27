-- Stone that breaks out of the floor and runs along it, away from where the ringer came down. One jumps over it.
local Wave = { shape = "box", size = { 0.9, 0.8, 0.5 }, sensor = true, solid = true, ghost = true, team = 2, way = 1, time = 0 }

function Wave.on_tick(me)
  me.time = me.time + 1
  if me.time % 3 == 0 then qge.sparks { x = me.x, y = me.y + 0.1, count = 7, speed = 1.5, up = 4.5, size = 0.24, seconds = 0.4, color = 0xB0A090FF, cover = 1, glow = 0 } end
  if me.on_wall ~= 0 or me.time > 150 then me:remove() end
end

function Wave.on_touch(me, other, state)
  if other.kind == "tallow" then other:hurt(1, me, state) end
end

return Wave
