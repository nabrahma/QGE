-- The rules of the game: when a room is lost or won, and what is written over the picture.
-- Everything in a room has a file of its own. QGE calls the functions in here by their names.
local game = {}

game.kinds = {
  hero = require "hero",
  imp = require "imp",
  mark = require "mark",
  door = require "door",
  torch = require "torch",
  part = require "part",
}
game.scene = "hall"                                        -- the first room: scenes/hall.scene. Its door knows the next one

local AGAIN = 120                                          -- ticks between a fall and the next try. 60 ticks are a second

-- What has to outlive a room. All the rest belongs to the things in the room, and goes with them.
function game.new_state()
  return { room = "hall", falls = 0, ticks = 0, over = false }
end

function game.on_tick(state, input)
  if state.over then
    if input:pressed("use") then
      state.room, state.falls, state.ticks, state.over = "hall", 0, 0, false
      qge.load_scene(state.room)
    end
    return
  end
  state.ticks = state.ticks + 1
  local hero = qge.find("Hero")
  if hero.down == AGAIN then                               -- the hero counts how long he has been lying there
    state.falls = state.falls + 1
    qge.load_scene(state.room)                             -- the same room from the start
  end
end

-- Draws over the room. May look at everything and change nothing. The screen is 1920 x 1080, colours are 0xRRGGBBAA.
function game.on_draw(state)
  local hero, enemies = qge.find("Hero"), #qge.things("imp")
  for i = 1, hero.full do
    qge.draw_rect(60 + i * 44, 1000, 36, 36, i <= hero.hp and 0xE84A3CFF or 0x00000090)
  end
  local text = ("%d left"):format(enemies)
  if state.over then text = ("You are out. %d seconds, %d falls. E plays again."):format(state.ticks // 60, state.falls)
  elseif hero.hp <= 0 then text = "You fell. Once more."
  elseif enemies == 0 then text = "The door is open."
  end
  qge.draw_text(text, 104, 930, 40)
  if state.room == "hall" then
    qge.draw_text("W A S D walk     Left mouse strikes     Space dashes", 1000, 1000, 30, 0xFFFFFFB0)
  end
end

return game
