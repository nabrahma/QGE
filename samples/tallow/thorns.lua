-- Thorns: they cost a flame, and he is back on the last firm ground. In the scene: wide = so many metres. Hanging ones have flip_over = yes.
local WORLD = require "world"

local Thorns = { shape = "box", size = { 2, 0.7, 0.5 }, sensor = true, fixed = true, team = 2, hard = true, wide = 2, hp = 1 }

function Thorns.on_spawn(me)
  me.width = me.wide - 0.4
  for i = 0, math.ceil(me.wide / 2) - 1 do                 -- a picture is two metres wide
    qge.spawn("", me.x - me.wide / 2 + 1 + i * 2, me.y - 0.1, { z = 0.1 + i % 2 * 0.02, sprite = "spikes", sprite_height = 1, flip = i % 2 == 1, shadow = false })
  end
end

function Thorns.on_touch(me, other, state)
  if other.kind ~= "tallow" or other.hp <= 0 then return end
  other.safe = 0
  other:hurt(1, me, state)
  if other.hp > 0 then WORLD.go(state.world, state.world.room, state.safe_x, state.safe_y) end
end

function Thorns.hurt(me) end                               -- but a blow downwards throws him up from them

return Thorns
