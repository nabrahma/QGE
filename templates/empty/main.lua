-- A small game to start from: one card with a question, and the player's stamp is the answer. Change everything.
local game = {}

-- The kinds of paper. Places are counted from the upper left corner of the paper.
game.docs = {
  card = {
    w = 620, h = 360,
    items = {
      { field = "question", x = 40, y = 40, size = 34, width = 540 },       -- filled by qge.set_text
      { text = "YES", x = 130, y = 196, size = 34 },                        -- the same on every card
      { text = "NO", x = 440, y = 196, size = 34 },
      { region = "yes", x = 40, y = 190, w = 240, h = 140 },                -- not to be seen: knows when a stamp hits it
      { region = "no", x = 340, y = 190, w = 240, h = 140 },
    },
  },
}

-- What the player's right button prints. Several of them are taken with the keys 1 to 9.
game.stamps = { answer = { text = "MY ANSWER", color = 0x26335CEB } }

-- Everything the game must remember goes in here. It is saved, and it survives a change of the code.
function game.new_state()
  return { card = 0, answer = "" }
end

function game.on_start(state)
  state.card = qge.add_paper("card", 960, -250)
  qge.set_text(state.card, "question", "Shall we begin?")
  qge.slide_paper(state.card, 960, 480, 30)
end

-- 60 times a second.
function game.on_tick(state, input)
end

-- The right button put a stamp on a paper.
function game.on_stamp(state, stamp)
  if stamp.region then state.answer = stamp.region end
end

-- On top of the papers; game.on_draw_under draws below them. Never changes the state.
function game.on_draw(state)
  local text = "Stamp YES or NO with the right button."
  if state.answer ~= "" then text = "You said " .. state.answer .. "." end
  qge.draw_text(text, 660, 740, 36)
end

return game
