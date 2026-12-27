-- The rules of the game: which rooms there are, what outlives them, and what is written over the picture.
-- Everything in a room has a file of its own. QGE calls the functions here by their names.
local map = require "map"
local WORLD = require "world"

local MAP = map(WORLD)
local MARKS = { bench = 0xFFD080FF, gift = 0x80FFD0FF, goal = 0xFFFFFFFF }       -- what the map shows
local AGAIN = 70                                           -- ticks from a fall to the bench. 60 ticks are a second

local game = {}
game.kinds = { hero = require "things/hero", crawler = require "things/crawler", bench = require "things/bench", gift = require "things/gift", goal = require "things/goal" }
game.scene = WORLD.names[1]

-- What outlives a room. All the rest belongs to the things in the room and goes with them.
function game.new_state()
  return {
    world = WORLD.new(), hp = 4, full = 4, claws = false, falls = 0, ticks = 0, map = false, won = false,
    says = "", says_left = 0,                              -- words at the lower edge, and for how many ticks
    told = {},                                             -- which keys need no telling any more
  }
end

function game.on_start(state) WORLD.start(state.world) end

function game.on_tick(state, input)
  local hero = qge.find("Hero")
  if WORLD.tick(state.world, hero) then return end
  if state.won then
    if input:pressed("use") then
      for name, value in pairs(game.new_state()) do state[name] = value end
      qge.load_scene(game.scene)
    end
    return
  end
  state.ticks, state.says_left = state.ticks + 1, state.says_left - 1
  if input:pressed("menu") or input:pressed("first") then state.map = not state.map end
  if input.move_x ~= 0 then state.told.walk = true end
  for _, action in ipairs { "jump", "attack" } do
    if input:pressed(action) then state.told[action] = true end
  end
  if hero.hp <= 0 and hero.time == AGAIN then
    state.falls, state.hp = state.falls + 1, state.full
    WORLD.back(state.world)
  end
end

-- Draws over the room. It may look at everything and change nothing. The screen is 1920 x 1080, colours are 0xRRGGBBAA.
function game.on_draw(state)
  local hero = qge.find("Hero")
  if not hero then return end
  for i = 1, state.full do
    qge.draw_rect(24 + i * 46, 60, 36, 36, 0x000000A0)
    if i <= state.hp then qge.draw_rect(28 + i * 46, 64, 28, 28, 0xE8F2FFFF) end
  end
  local keys = ""                                          -- only those that he has not tried yet. On a gamepad they are its buttons
  if not state.told.walk then keys = keys .. qge.key("walk") .. ": run      " end
  if not state.told.jump then keys = keys .. qge.key("jump") .. ": jump      " end
  if not state.told.attack then keys = keys .. qge.key("attack") .. ": strike      " end
  if keys ~= "" then qge.draw_text(keys, 960, 980, 34, 0xE8F2FFFF, "middle") end
  if state.says_left > 0 then
    qge.draw_rect(360, 850, 1200, 90, 0x000000B0)
    qge.draw_text(state.says, 960, 872, 38, 0xFFFFFFFF, "middle")
  end
  if state.map then
    MAP.draw(state.world, hero, { marks = MARKS })
    qge.draw_text(qge.key("first") .. ": back", 960, 990, 34, 0xFFFFFFFF, "middle")
  end
  if state.won then
    qge.draw_rect(0, 440, 1920, 140, 0x000000C0)
    qge.draw_text(("You are out. %d seconds, %d falls. %s: play again"):format(state.ticks // 60, state.falls, qge.key("use")), 960, 470, 54, 0xFFFFFFFF, "middle")
  end
  WORLD.draw(state.world)
end

return game
