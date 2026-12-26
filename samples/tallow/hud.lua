-- What is written over the picture: his flames, the names of places, keys, the map, the ringer's strength, the end.
local WORLD = require "world"
local map = require "map"
local feel = require "feel"

local MAP = map(WORLD)
local MARKS = { bench = 0xFFD080FF, gift = 0xFFF2CCFF, ringer = 0xD8604AFF }
local PALE, DIM = 0xF4ECD8FF, 0xF4ECD8A0

local hud = {}

local function flames(state)
  for i = 1, state.full do
    local x = 30 + i * 52
    if i <= state.hp then
      qge.draw_image("flame", x - 34, 8, 120, 120, { frame = (state.ticks // 7 + i) % 4 })
    else
      qge.draw_rect(x + 22, 74, 8, 26, 0xF4ECD850)
    end
  end
end

local function fading(color, left, over)                   -- the same colour, weaker towards its end
  return color - (color & 255) + math.min(color & 255, (color & 255) * left // over)
end

local function keys(state)
  local told, words = state.told, {}
  if not told.walk then words[#words + 1] = qge.key("walk") .. ": walk" end
  if not told.jump then words[#words + 1] = qge.key("jump") .. ": jump" end
  if not told.attack then words[#words + 1] = qge.key("attack") .. ": strike" end
  if state.draught and not told.dash then words[#words + 1] = qge.key("dash") .. ": the draught" end
  if state.near_left > 0 then words = { qge.key("use") .. ": " .. state.near } end
  if #words > 0 and state.says_left == 0 then qge.draw_text(table.concat(words, "        "), 960, 990, 34, PALE, "middle") end
end

local function strength(state)
  local ringer = qge.things("ringer")[1]
  if not ringer or not ringer.awake or ringer.hp <= 0 then return end
  local wide = 900 * ringer.hp // feel.ringer.hp
  qge.draw_text("The Ringer", 960, 912, 34, DIM, "middle")
  qge.draw_rect(508, 966, 904, 14, 0x000000A0)
  qge.draw_rect(510, 968, wide, 10, 0xE8A84CFF)
end

function hud.draw(state)
  local hero = qge.find("Tallow")
  if not hero then return end
  if state.won then
    if state.quiet > 90 then
      local dark = math.min(255, (state.quiet - 90) * 3)
      local left, top, right, bottom = qge.view()
      qge.draw_rect(left, top, right - left, bottom - top, 0x0A080C00 + dark * 7 // 10)
      qge.draw_text("The bell rings again", 960, 420, 76, 0xFFE8B800 + dark, "middle")
      qge.draw_text(("%d minutes, went out %d times"):format(state.ticks // 3600, state.falls), 960, 540, 38, 0xF4ECD800 + dark * 2 // 3, "middle")
      if state.quiet > 240 then qge.draw_text(qge.key("use") .. ": again", 960, 640, 34, DIM, "middle") end
    end
    return
  end
  flames(state)
  keys(state)
  strength(state)
  if state.ticks < 260 and state.falls == 0 and state.world.room == "nave" then
    qge.draw_text("Tallow", 960, 250, 130, fading(PALE, 260 - state.ticks, 80), "middle")
  elseif state.place_left > 0 then
    qge.draw_text(WORLD.names_of[state.place], 960, 210, 54, fading(PALE, state.place_left, 60), "middle")
  end
  if state.says_left > 0 then
    qge.draw_rect(360, 880, 1200, 100, 0x0A0C14C0)
    qge.draw_text(state.says, 960, 906, 38, PALE, "middle")
  end
  if state.map then
    MAP.draw(state.world, hero, { marks = MARKS })
    qge.draw_text(qge.key("first") .. ": back", 960, 1000, 34, PALE, "middle")
  end
  WORLD.draw(state.world)
end

return hud
