-- Uses each of the parts of `qge add` as a game would: a menu first, then a film in which two people talk, then talks that fit what
-- happened. The tests next to it play it with the mouse, the keys and a gamepad. agent_test.c copies the parts here from kit/parts/.
local film = require "film"
local menu = require "menu"
local talk = require "talk"

local TITLE = menu {
  title = "The parts", x = 960, y = 330, width = 760, hints = true,
  { id = "begin", text = "Begin" },
  { id = "locked", text = "Not yet", off = true },
  { id = "loud", text = "Loudness", from = 0, to = 10 },
  { id = "foes", text = "Foes", choices = { "few", "some", "many" } },
  { id = "lines", text = "Dark lines", yes_no = true },
}
local BAG = menu {
  x = 960, y = 300, width = 900, columns = 3, rows = 2,
  items = function(state)
    local list = {}
    for i = 1, state.things do list[i] = { id = "thing" .. i, text = "Thing " .. i } end
    return list
  end,
}

local TALKS = talk {
  people = { mara = { name = "Mara", color = 0x9AD0FFFF }, keeper = { name = "Keeper" } },
  { id = "first", about = "mara", once = true,
    { "mara", "You there. Is the lamp in the great hall still burning, or did the wind from the sea take that one too?" },
    { "mara", "Well?", answers = {
      { "It is.", go = "good", run = function(state) state.lamp = true end },
      { "It went out.", go = "bad" },
      { "Never shown.", go = "bad", needs = function(state) return state.falls > 100 end },
    } },
    { "mara", "Good. Then there is time.", label = "good", go = "end" },
    { "mara", "Then hurry.", label = "bad", run = function(state) state.hurry = true end } },
  { id = "hurt", about = "mara", needs = { hp = { 1, 2 } }, { "mara", "You are bleeding." } },
  { id = "hurt_again", about = "mara", needs = { hp = { 1, 2 }, falls = { 1, 99 } }, { "mara", "Again? Hold still." } },
  { id = "calm", about = "mara", { "mara", "Go on." } },
  { id = "calm_too", about = "mara", { "mara", "The door is there." } },
}

local OPENING = film {
  talks = TALKS,
  { fade = 1 },
  { camera = { 0, 1, 0 }, distance = 14, pitch = 30, turn = 30 },
  { fade = 0, ticks = 30, with = true },
  { camera = { 2, 1, -1 }, distance = 8, ticks = 60 },
  { walk = "Mara", to = { 2, -1 }, speed = 3 },
  { look = "Mara", at = "Keeper" },
  { talk = "first" },
  { wait = 20 },
  { run = function(state) state.met = true end },
  { camera = "back", ticks = 30 },
}

local game = { kinds = { person = {} }, scene = "stage" }

function game.new_state()
  return { at = "title", title = TITLE.new { loud = 7 }, bag = BAG.new(), talk = TALKS.new(), film = OPENING.new(), things = 8,
    hp = 5, falls = 0, met = false, lamp = false, hurry = false, last = "", log = "" }
end

function game.on_tick(state, input)
  if state.at == "title" then
    local id = TITLE.tick(state.title, input, state)
    if id then state.last, state.log = id, state.log .. id .. " " end
    if id == "begin" then
      state.at = "play"
      OPENING.start(state.film, state)
    end
  elseif state.at == "bag" then
    local id = BAG.tick(state.bag, input, state)
    if id then state.last = id end
    if id == "back" then state.at = "play" end
  else
    if OPENING.tick(state.film, input, state) or TALKS.tick(state.talk, input, state) then return end
    if input:pressed("use") then TALKS.start(state.talk, TALKS.find(state.talk, state, "mara"), state) end
    if input:pressed("first") then state.at, state.bag = "bag", BAG.new() end
  end
end

function game.on_draw(state)
  if state.at == "title" then TITLE.draw(state.title, state) end
  if state.at == "bag" then BAG.draw(state.bag, state) end
  if state.at ~= "play" then return end
  OPENING.draw(state.film, state)
  if not state.film.on then TALKS.draw(state.talk, state) end
end

return game
