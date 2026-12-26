local game = { docs = {} }

function game.new_state()
  return { ticks = 0, x = 0, deep = { word = "lamp" } }
end

function game.on_start(state)
end

function game.on_tick(state, input)
  state.ticks = state.ticks + 1
  state.x = state.x + input.x
end

function game.on_stamp(state, stamp)
end

function game.on_draw(state)
end

return game
