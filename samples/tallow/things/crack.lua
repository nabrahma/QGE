-- A wall with cracks. Three blows, and it is open for good. In the scene: at is the lower left corner of its cells, wide and high how many.
local WORLD = require "world"

local Crack = { shape = "box", size = { 1, 0.5, 1 }, fixed = true, sensor = true, team = 2, hard = true, wide = 1, high = 3, hp = 3 }

local function open(me) qge.set_land(me.x - me.wide / 2 + 0.5, me.z + 0.5, nil, me.wide, me.high) end

function Crack.on_spawn(me, state)
  me.width, me.height = me.wide + 0.6, me.high
  if WORLD.taken(state.world, me) then
    open(me)
    return me:remove()
  end
  for i = 0, me.high - 1 do                                -- light comes through
    qge.spawn("", me.x, me.z + i + 0.1, { y = -0.06, model = "box", scale = { 0.05, 0.02, 0.7 }, roll = i % 2 == 0 and 24 or -20, tint = "#ffcf90", glow = 0.7, name = "chink", shadow = false })
  end
end

function Crack.hurt(me, amount, from, state)
  me.hp = me.hp - 1
  qge.play("stone", { x = me.x, z = me.z, vary = 0.2 })
  qge.shake(0.14, 12)
  qge.freeze(3)
  qge.sparks { x = me.x, z = from.z + 0.7, count = 14, speed = 5, size = 0.18, seconds = 0.6, color = 0x7C8CA0FF, cover = 1, glow = 0 }
  if me.hp > 0 then return end
  open(me)
  WORLD.take(state.world, me)
  for _, chink in ipairs(qge.things("")) do if chink.name == "chink" then chink.fade_ticks = 6 end end
  qge.sparks { x = me.x, z = me.z + me.high / 2, count = 60, speed = 6, up = 3, size = 0.3, seconds = 1, color = 0x6C7C90FF, cover = 1, glow = 0 }
  me:remove()
end

return Crack
