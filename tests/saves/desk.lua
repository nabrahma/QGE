-- The game that made desk-1.qgs and desk-2.qgs. Neither may ever change: tests of today have to read what was saved then.
local game = { docs = { slip = { w = 300, h = 200, items = { { field = "name", x = 20, y = 20, size = 30 }, { region = "seal", x = 100, y = 100, w = 100, h = 60, value = 3 } } } }, stamps = { paid = { text = "PAID" } } }
function game.new_state() return { ticks = 0, coins = 7, name = "Ada", met = { baker = true, smith = false }, days = { 3, 1, 2 }, dice = 0, gone = "soon" } end
function game.on_start(state)
  state.paper = qge.add_paper("slip", 600, 500)
  qge.set_text(state.paper, "name", "Ada L.")
  qge.music("rain", { volume = 0.5 })
end
function game.on_stamp(state, stamp) end
function game.on_tick(state)
  state.ticks = state.ticks + 1
  state.dice = state.dice + qge.random(6)
  if state.ticks == 10 then state.gone, state.met.miller = nil, { word = "bread" } end
end
function game.on_draw(state) end
return game
