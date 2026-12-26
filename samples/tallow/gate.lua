-- Bars that only open from the other side. The lever in the same room lifts them for good. In the scene: opens = the name of the lever.
local WORLD = require "world"

local Gate = { shape = "box", size = { 0.5, 4, 0.5 }, solid = true, fixed = true, sprite = "gate", sprite_height = 4, shadow = false, open = false, time = 0 }

function Gate.on_spawn(me, state)
  if WORLD.taken(state.world, me) then me:remove() end
end

function Gate.on_tick(me, state)
  if not me.open then return end
  me.time = me.time + 1
  me.vy = me.time < 70 and 3.4 or 0
  if me.time == 1 then
    WORLD.take(state.world, me)
    qge.play("gate", { x = me.x, y = me.y })
  end
  if me.time % 5 == 0 and me.time < 70 then qge.shake(0.04, 6) end
  if me.time == 75 then me:remove() end
end

return Gate
