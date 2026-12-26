-- A place to rest: it heals him, and he comes back to it after a fall.
local WORLD = require "world"

local NEAR = 1.2                                           -- metres: how near he has to be

local Bench = { shape = "none", lamp = "#ffc070", lamp_range = 7, lamp_power = 5, lamp_height = 1.6, lamp_flicker = 0.3 }

function Bench.on_spawn(me)
  qge.spawn("", me.x, me.y, { z = me.z, model = "box", scale = { 1.8, 0.4, 0.5 }, tint = "#5a4030" })
  qge.spawn("", me.x - 0.8, me.y, { z = me.z - 0.2, model = "cylinder", scale = { 0.1, 1.6, 0.1 }, tint = "#403028" })
  qge.spawn("", me.x - 0.8, me.y + 1.6, { z = me.z - 0.2, model = "sphere", scale = { 0.35, 0.35, 0.35 }, tint = "#ffc070", glow = 3 })
end

function Bench.on_tick(me, state, input)
  local hero = qge.find("Hero")
  if not hero or hero.hp <= 0 or math.abs(hero.x - me.x) > NEAR or math.abs(hero.y - me.y) > 1 then return end
  if input:pressed("use") then
    hero.hp, state.hp = state.full, state.full
    WORLD.rest(state.world, me.x, me.y)
    state.says, state.says_left = "You rest. After a fall you wake up here.", 150
    qge.flash(0xFFC07030, 20)
  end
end

return Bench
