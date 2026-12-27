-- A tiny switchboard shift. `state` holds everything worth saving: whole numbers, strings, booleans, tables.
local people = {
  { name = "Ada Finch",  number = 114 },
  { name = "Tom Reyes",  number = 207 },
  { name = "Tom Reyes",  number = 270 },
  { name = "Ilse Marr",  number = 331 },
}
local calls = {
  { want = 2, text = "Tom, at the mill" },
  { want = 3, text = "Tom, the other one" },
  { want = 0, text = "Nobody you should know" },
  { want = 4, text = "The doctor's wife" },
}

local game = {}

function game.new_state()
  return { call = 1, wait = 0, clock = 0, answers = {}, desk = {}, note = "" }
end

function game.on_start(state)
  for i = 1, 16 do
    state.desk[i] = { x = qge.random(1920) * 16, y = qge.random(1080) * 16, spin = qge.random(64) - 32, angle = 0 }
  end
end

function game.on_tick(state, input)
  state.clock = state.clock + 1
  for _, p in ipairs(state.desk) do
    p.angle = (p.angle + p.spin) & 0xFFFF
    p.x = (p.x + p.spin) % (1920 * 16)
  end
  if state.wait > 0 then
    state.wait = state.wait - 1
  elseif input.pressed and calls[state.call] then
    local pick = qge.random(#people + 1) - 1          -- stands in for the stamp the player placed
    state.answers[state.call] = pick
    state.call = state.call % #calls + 1
    state.wait = 90
  end
end

function game.on_draw(state)
  for _, p in ipairs(state.desk) do
    qge.draw_paper(p.x, p.y, p.angle)
  end
  qge.draw_text(state.note .. "call " .. state.call .. ": " .. calls[state.call].text)
end

return game
