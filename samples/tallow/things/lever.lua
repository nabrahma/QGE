-- A lever that opens the gate of this room.
local WORLD = require "world"

local Lever = { shape = "box", size = { 1, 0.5, 1 }, sensor = true, fixed = true, team = 2, hard = true, hp = 1, sprite = "lever", sprite_height = 1.1, columns = 2, frame = 0, shadow = false }

function Lever.on_spawn(me, state)
  if WORLD.taken(state.world, me) then me.frame, me.team = 1, 1 end
end

function Lever.hurt(me, amount, from, state)
  if me.frame == 1 then return end
  me.frame, me.team = 1, 1
  WORLD.take(state.world, me)
  qge.play("clink", { x = me.x, z = me.z, pitch = 0.7 })
  for _, gate in ipairs(qge.things("gate")) do gate.open = true end
end

return Lever
