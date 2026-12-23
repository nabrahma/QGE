local score, cards = 0, {}
--[==[ long ]] ]==]
local s = [[ text ]] .. 'it\'s' .. "a\z
  b"
function game.on_tick(state, input)
  if input.clicked then score = score + 1 end
  table.insert(cards, math.random(5))
  cards[state.n[1]].x = qge.get_time()
  qge.play "bing"
  qge.add_paper("crad", 1.5e3, 0x10)
  state.score = 5 // 2
end
function game.on_click() repeat until true end
