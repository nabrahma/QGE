-- The rules of the game: when a room is lost, when it is won, and what is written over the picture.
-- Everything in a room has a file of its own. QGE calls the functions here by their names.
local game = {}

game.kinds = {
  hero = require "things/hero",
  imp = require "things/imp",
  mark = require "things/mark",
  door = require "things/door",
  torch = require "things/torch",
}
game.scene = "hall"                                        -- the first room is scenes/hall.scene. Its door knows the next one

local AGAIN = 120                                          -- ticks from a fall to the next try. 60 ticks are a second

-- What has to outlive a room. All the rest belongs to the things in the room and goes with them.
function game.new_state()
  return { room = "hall", falls = 0, ticks = 0, over = false, walked = false, struck = false, dashed = false }
end

-- F5 in the editor begins in the room that is open there. Whoever falls comes back to that one.
function game.on_start(state) state.room = qge.room().place or state.room end

function game.on_tick(state, input)
  if state.over then
    if input:pressed("use") then
      for name, value in pairs(game.new_state()) do state[name] = value end
      qge.load_scene(state.room)
    end
    return
  end
  state.ticks = state.ticks + 1
  state.walked = state.walked or input.move_x ~= 0 or input.move_y ~= 0
  state.struck = state.struck or input:pressed("attack")
  state.dashed = state.dashed or input:pressed("dash")
  local hero = qge.find("Hero")
  if hero and hero.hp <= 0 and hero.time == AGAIN then
    state.falls = state.falls + 1
    qge.load_scene(state.room)                             -- the same room, from its beginning
  end
end

-- Draws over the room. It may look at everything and change nothing. The screen is 1920 x 1080, colours are 0xRRGGBBAA.
function game.on_draw(state)
  local hero, enemies = qge.find("Hero"), #qge.things("imp")
  if not hero then return qge.draw_text("This room has no hero", 960, 470, 60, 0xFFFFFFFF, "middle") end
  for i = 1, hero.full do
    qge.draw_rect(20 + i * 50, 990, 42, 42, i <= hero.hp and 0xF04A3CFF or 0x000000A0)
  end
  qge.draw_text(enemies > 0 and enemies .. " left" or "The door is open", 70, 920, 44)
  local keys = ""                                          -- only those that he has not tried yet. On a gamepad they are its buttons
  if not state.walked then keys = keys .. qge.key("walk") .. ": walk      " end
  if not state.struck then keys = keys .. qge.key("attack") .. ": strike      " end
  if not state.dashed then keys = keys .. qge.key("dash") .. ": dash" end
  qge.draw_text(keys, 1060, 990, 34)
  local banner
  if state.over then
    banner = ("You are out. %d seconds, %d falls. %s: play again"):format(state.ticks // 60, state.falls, qge.key("use"))
  elseif hero.hp <= 0 then
    banner = "You fell"
  end
  if banner then
    qge.draw_rect(0, 440, 1920, 140, 0x000000C0)
    qge.draw_text(banner, 960, 470, 60, 0xFFFFFFFF, "middle")
  end
end

return game
