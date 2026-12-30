-- Candles of those who climbed here before him. He lights them as he passes.
local Candles = { shape = "none", sprite = "candles", sprite_height = 1, shadow = false, lamp = "#ffb060", lamp_range = 0, lamp_power = 4, lamp_height = 1, lamp_flicker = 0.35, burns = false }

local function burn(me)
  me.burns, me.lamp_range = true, 5.5
  for _, at in ipairs { { -0.35, 0.5 }, { 0.06, 0.6 }, { 0.6, 0.55 } } do
    qge.spawn("", at[1], at[2], { parent = me, y = -0.04, sprite = "flame", sprite_height = 0.55, frames = 4, frame_rate = 8 + at[1], shine = true, glow = 1.2, shadow = false })
  end
end

function Candles.on_spawn(me, state)
  if state.lit[state.world.room .. me.id] then burn(me) end
end

function Candles.on_tick(me, state)
  if me.burns then return end
  local hero = qge.find("Tallow")
  if not hero or hero.hp <= 0 or me:distance(hero) > 1.6 then return end
  burn(me)
  state.lit[state.world.room .. me.id] = true
  qge.play("light", { x = me.x, z = me.z, vary = 0.2 })
  qge.sparks { x = me.x, z = me.z + 0.8, count = 10, speed = 1.5, up = 2, size = 0.07, seconds = 0.6, color = 0xFFC070FF }
end

return Candles
