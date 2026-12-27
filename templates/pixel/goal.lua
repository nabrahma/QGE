-- The end of the game.
local Goal = { sprite = "goal", sprite_height = 3.8, frames = 8, frame_rate = 10, glow = 1, shadow = false, shape = "box", size = { 1.2, 3, 1 }, sensor = true,
  lamp = "#ffe8b0", lamp_range = 10, lamp_power = 6, lamp_height = 1.5 }

function Goal.on_touch(me, other, state)
  if other.kind == "hero" and other.hp > 0 then state.won = true end
end

return Goal
