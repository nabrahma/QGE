-- A place to rest: it heals him, and he comes back to it after a fall.
local WORLD = require "world"

local NEAR = 1.2                                           -- metres: how near he has to be

local Bench = { shape = "none", sprite = "bench", sprite_height = 2.4, frames = 8, frame_rate = 10, shadow = false, lamp = "#ffc070", lamp_range = 7, lamp_power = 5, lamp_height = 1.6, lamp_flicker = 0.3 }

function Bench.on_tick(me, state, input)
  local hero = qge.find("Hero")
  if not hero or hero.hp <= 0 or math.abs(hero.x - me.x) > NEAR or math.abs(hero.z - me.z) > 1 then return end
  if input:pressed("use") then
    hero.hp, state.hp = state.full, state.full
    WORLD.rest(state.world, me.x, me.z)
    state.says, state.says_left = "You rest. After a fall you wake up here.", 150
    qge.flash(0xFFC07030, 20)
  end
end

return Bench
