-- What `qge api <name>` shows below "Example:". A test runs every one of them, so they are true.
local examples = {}

function examples.Doc()
  return {
    letter = {
      w = 620, h = 420,
      items = {
        { text = "LETTER TO THE EDITOR", x = 40, y = 40, size = 30 },
        { field = "from", x = 40, y = 110, size = 26 },
        { text = "print it", x = 60, y = 330, size = 26 },
        { region = "answer", value = 1, x = 40, y = 310, w = 200, h = 70 },
      },
    },
  }
end

function examples.add_paper(state)
  state.letter = qge.add_paper("letter", 960, -300)       -- above the desk, where nobody sees it
end

function examples.slide_paper(state)
  qge.slide_paper(state.letter, 960, 540, 30)             -- half a second
end

function examples.set_text(state)
  qge.set_text(state.letter, "from", "Ada Finch, Mill Lane")
end

function examples.remove_paper(state)
  if state.letter then
    qge.remove_paper(state.letter)
    state.letter = nil                                    -- its id is never used again
  end
end

function examples.random(state)
  local names = { "Ada", "Tom", "Ilse" }
  state.name = names[qge.random(#names)]
end

function examples.play(state)
  if state.wait == 0 then qge.play "ring" end
end

function examples.log(state)
  qge.log("score " .. state.score .. ", wait " .. state.wait)
end

function examples.draw_text(state)
  qge.draw_text("Score " .. state.score, 60, 50, 40, 0xE2D8C2FF)
end

function examples.draw_rect(state)
  qge.draw_rect(600, 400, 720, 280, 0x15120EF0)           -- dark, a little see-through; text after it is on top
end

function examples.Input(state, input)
  local over = input.x >= 600 and input.x < 900 and input.y >= 400 and input.y < 480
  if over and input.pressed then state.score = state.score + 1 end
end

function examples.Stamp(state, stamp)
  if stamp.doc == "letter" and stamp.region == "answer" and stamp.art == "connect" then
    state.score = state.score + stamp.value
  end
end

return examples
