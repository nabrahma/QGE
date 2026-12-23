local game = { docs = {} }

-- Everything the game must remember goes in here. It is saved, and it survives a change of the code.
function game.new_state()
  return { ticks = 0 }
end

function game.on_start(state)
end

-- 60 times a second.
function game.on_tick(state, input)
  state.ticks = state.ticks + 1
end

function game.on_stamp(state, stamp)
end

function game.on_draw(state)
  qge.draw_text("Hello. " .. state.ticks // 60 .. " seconds.", 700, 500, 60)
end

return game
