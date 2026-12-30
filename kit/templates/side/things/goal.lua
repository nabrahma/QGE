-- The end of the game.
local Goal = { model = "cylinder", tint = "#ffe8b0", glow = 1.5, scale = { 0.8, 0.8, 3 }, shape = "box", size = { 1.5, 1, 1 }, sensor = true,
  lamp = "#ffe8b0", lamp_range = 10, lamp_power = 6, lamp_height = 1.5 }

function Goal.on_touch(me, other, state)
  if other.kind == "hero" and other.hp > 0 then state.won = true end
end

return Goal
