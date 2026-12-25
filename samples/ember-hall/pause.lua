-- Escape: everything stands still, and here are the keys and the buttons.
local pause = {}

local LINES = {
  { "Walk", "W A S D, arrows", "Left stick" },
  { "Aim", "Mouse", "Right stick" },
  { "Hit, hold for a row of three", "Left mouse", "X" },
  { "Throw an ember", "Right mouse", "Y" },
  { "Dash", "Space", "A" },
  { "Take", "E", "B" },
  { "Pause", "Escape", "Start" },
}

-- True as long as the game stands still. The room is frozen anew in every tick, for one tick.
function pause.tick(state, input)
  if input:pressed("menu") then
    state.paused = not state.paused
    if not state.paused then state.now.stop, state.deaf = 0, true end                -- what was pressed meanwhile was not meant
  end
  if state.paused then qge.freeze(1) end
  return state.paused
end

function pause.draw(state)
  qge.draw_rect(-1000, -1000, 3920, 3080, 0x05070CD8)
  qge.draw_text("Pause", 960, 130, 96, 0xFFD8A0FF, "middle")
  qge.draw_text("Keys", 970, 290, 38, 0x9AA8C0FF)
  qge.draw_text("Gamepad", 1380, 290, 38, 0x9AA8C0FF)
  for i, line in ipairs(LINES) do
    local y = 290 + i * 74
    qge.draw_rect(310, y - 12, 1300, 2, 0x5A6880A0)
    qge.draw_text(line[1], 330, y, 42, 0xE8ECF4FF)
    qge.draw_text(line[2], 970, y, 42, 0xE8ECF4FF)
    qge.draw_text(line[3], 1380, y, 42, 0xE8ECF4FF)
  end
end

return pause
