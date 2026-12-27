-- A bench under a lamp. Whoever sits down is whole again, and comes back to here when he goes out.
local WORLD = require "world"

local NEAR = 1.3                                           -- metres
local Bench = { shape = "none", sprite = "bench", sprite_height = 2.4, shadow = false, lamp = "#ffcf80", lamp_range = 8, lamp_power = 6, lamp_height = 2, lamp_flicker = 0.1 }

function Bench.on_tick(me, state, input)
  local hero = qge.find("Tallow")
  if not hero or hero.hp <= 0 or hero.resting or not hero.on_ground then return end
  if math.abs(hero.x - me.x) > NEAR or math.abs(hero.y - me.y) > 0.5 then return end
  if hero.hp < state.full or not state.told.rest then state.near, state.near_left = "rest", 2 end
  if input:pressed("use") or input:pressed("special") then
    hero.resting, hero.hp, state.hp = true, state.full, state.full
    hero.x, hero.facing = me.x - 0.2, 1
    state.told.rest = true
    WORLD.rest(state.world, me.x, me.y)
    state.says, state.says_left = "You rest. When you go out, you will be lit again here.", 170
    qge.achieve "bench"
    qge.play("rest")
    qge.sparks { x = me.x, y = me.y + 1, count = 18, speed = 1.5, up = 1.5, gravity = -1, size = 0.08, seconds = 1.2, color = 0xFFD890FF }
  end
end

return Bench
