-- Thorns: they cost a flame, and he is back on the last firm ground. Whoever still holds the key and runs into them at once is only sent
-- back once more, or all flames would be gone within three seconds. In the scene: wide = so many metres. Hanging ones have flip_over = yes.
local WORLD = require "world"
local feel = require "feel"

local Thorns = { shape = "box", size = { 2, 0.5, 0.7 }, sensor = true, fixed = true, team = 2, hard = true, wide = 2, hp = 1 }

function Thorns.on_spawn(me)
  me.width = me.wide - 0.4
  for i = 0, math.ceil(me.wide / 2) - 1 do                 -- a picture is two metres wide
    qge.spawn("", me.x - me.wide / 2 + 1 + i * 2, me.z - 0.1, { y = -0.1 - i % 2 * 0.02, sprite = "spikes", sprite_height = 1, flip = i % 2 == 1, shadow = false })
  end
end

function Thorns.on_touch(me, other, state)
  if other.kind ~= "tallow" or other.hp <= 0 then return end
  if state.back_left == 0 then
    other.safe, state.back_left = 0, feel.hero.thorns
    other:hurt(1, me, state)
  end
  if other.hp > 0 then WORLD.go(state.world, state.world.room, state.safe_x, state.safe_z) end
end

function Thorns.hurt(me) end                               -- but a blow downwards throws him up from them

return Thorns
