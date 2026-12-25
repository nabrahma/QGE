-- What is written over the picture: his life as candles, his embers and boons, the keys that he has not tried yet, what a gift
-- does, and the red edge of a wound.
local boons = require "boons"
local feel = require "feel"
local gift = require "gift"
local look = require "look"
local waves = require "waves"

local hud = {}

-- What he has in his hands: the names of the keys, or those of the buttons.
local function key(state, keyboard, gamepad) return state.gamepad and gamepad or keyboard end

local function candle(x, y, burns, flicker)
  qge.draw_rect(x - 3, y - 3, 34, 70, 0x05070CC0)
  qge.draw_rect(x, y, 28, 64, burns and 0xD8CDB8FF or 0x3A4150FF)
  if not burns then return end
  local tall = 30 + flicker
  qge.draw_rect(x + 2, y - tall, 24, tall - 4, 0xFF9A3850)
  qge.draw_rect(x + 6, y - tall + 6, 16, tall - 10, 0xFFA848FF)
  qge.draw_rect(x + 10, y - tall + 14, 8, tall - 18, 0xFFF0C0FF)
end

local function edge(strong)
  for i = 0, 41 do                                         -- thin strips that get weaker towards the middle, so that no step is seen
    local color = 0xE0281800 + math.floor(strong * (1 - i / 42) ^ 2 * 150)
    local a, b = i * 4, 4
    qge.draw_rect(a, a, 1920 - 2 * a, b, color)
    qge.draw_rect(a, 1080 - a - b, 1920 - 2 * a, b, color)
    qge.draw_rect(a, a + b, b, 1080 - 2 * (a + b), color)
    qge.draw_rect(1920 - a - b, a + b, b, 1080 - 2 * (a + b), color)
  end
  local color = 0xE0281800 + math.floor(strong * 150)      -- a screen of another shape shows more than 1920 x 1080: all of that, too
  qge.draw_rect(-1000, -1000, 3920, 1000, color)
  qge.draw_rect(-1000, 1080, 3920, 1000, color)
  qge.draw_rect(-1000, 0, 1000, 1080, color)
  qge.draw_rect(1920, 0, 1000, 1080, color)
end

local function status(state, keeper)
  for i = 1, keeper.life do
    candle(70 + (i - 1) * 52, 960, i <= keeper.hp, math.floor(4 * look.wave(state.ticks, 11, i * 70)))
  end
  for i = 1, keeper.most do                                -- the embers that he can throw
    local x, full = 70 + keeper.life * 52 + 24 + (i - 1) * 46, i <= keeper.embers
    qge.draw_rect(x - 3, 985, 38, 38, 0x05070CC0)
    qge.draw_rect(x, 988, 32, 32, full and 0xFF9A38FF or 0x2A303CFF)
    if full then qge.draw_rect(x + 8, 996, 16, 16, 0xFFE8B0FF) end
  end
end

-- What he has chosen, at the right edge.
local function chosen(state)
  if #state.boons > 0 then qge.draw_rect(1540, 24, 380, 20 + 50 * #state.boons, 0x05070C98) end
  for i, id in ipairs(state.boons) do
    qge.draw_text(boons.get(id).name, 1880, 34 + (i - 1) * 50, 36, 0xF2D9B0FF, "right")
  end
end

local function keys(state)
  local new = {}
  if not state.walked then new[#new + 1] = key(state, "W A S D", "Left stick") .. "  walk" end
  if not state.struck then new[#new + 1] = key(state, "Left mouse", "X") .. "  hit" end
  if not state.dashed then new[#new + 1] = key(state, "Space", "A") .. "  dash" end
  if not state.threw then new[#new + 1] = key(state, "Right mouse", "Y") .. "  ember" end
  if #new > 0 then qge.draw_text(table.concat(new, "        "), 1240, 985, 36, 0xE8ECF4FF, "middle") end
end

-- A wide dark band with one large line and small ones below it, so that no lamp behind them makes them hard to read. Everything
-- that the game says stands in one, above his candles and never on them. `seen` is 0 to 1.
local function band(y, seen, large, ...)
  local alpha, small = math.floor(seen * 255), { ... }
  qge.draw_rect(-1000, y, 3920, 130 + 60 * #small, 0x05070C00 + alpha * 200 // 255)                  -- over the edge, for screens wider than 16 to 9
  qge.draw_text(large, 960, y + 18, 66, 0xFFD8A000 + alpha, "middle")
  for i, line in ipairs(small) do qge.draw_text(line, 960, y + 58 + 58 * i, 38, 0xE8ECF400 + alpha, "middle") end
end

-- The last words: how long, how often, and with what.
local function ending(state)
  local function count(n, one) return n .. " " .. one .. (n == 1 and "" or "s") end
  local names = {}
  for i, id in ipairs(state.boons) do names[i] = boons.get(id).name end
  band(612, 1, "The hall is warm again",
    ("%d:%02d minutes, %s, %s"):format(state.ticks // 3600, state.ticks // 60 % 60, count(state.wounds, "wound"), count(state.falls, "fall")),
    #names > 0 and table.concat(names, ",  ") or "without any boon", key(state, "E", "B") .. ": once more")
end

-- How much life the oldest warden has, at the top, with a line at the half where it breaks.
local function elder()
  local one = qge.things("elder")[1]
  if not one or one.doing == "arrive" then return end
  local part = math.max(0, one.hp) / feel.elder.life
  qge.draw_text("The oldest warden", 960, 34, 36, 0xE8ECF4FF, "middle")
  qge.draw_rect(556, 86, 808, 26, 0x05070CD0)
  qge.draw_rect(560, 90, math.floor(800 * part), 18, one.broken and 0xFF6A28FF or 0xC3CED8FF)
  qge.draw_rect(959, 86, 3, 26, 0x05070CFF)
end

local function gifts(state)
  local mine = gift.nearest()
  for _, one in ipairs(qge.things("gift")) do
    local x, y = qge.to_screen(one, one == mine and 2.75 or 2.1)
    qge.draw_text(boons.get(one.boon).name, x, y, 36, one == mine and 0xFFD8A0FF or 0xE8ECF4E0, "middle")
  end
  if mine then
    local boon = boons.get(mine.boon)
    band(700, 1, boon.name, boon.says .. ".   " .. key(state, "E", "B") .. ": take it")
  elseif #qge.things("gift") > 0 then
    band(700, 1, "Choose one", "Walk to a flame and press " .. key(state, "E", "B"))
  end
end

function hud.draw(state)
  local keeper = qge.find("Keeper")
  local red = state.now.red / 40
  if keeper.hp == 1 then red = math.max(red, 0.35 + 0.15 * look.wave(state.ticks, 6)) end           -- he has one left
  if keeper.hp <= 0 then red = 1 end
  if red > 0 then edge(red) end
  status(state, keeper)
  if #qge.things("gift") == 0 then keys(state) end         -- one thing at a time
  gifts(state)
  elder()

  local room = waves.room(state)
  if state.age < feel.fade.told then
    local seen = math.min(1, state.age / 25, (feel.fade.told - state.age) / 25)
    band(740, seen, room.name)
  end
  if not room.next and state.quiet > feel.lamp.told then ending(state) else chosen(state) end
  local dark = math.max(1 - state.age / feel.fade.come, state.leaving / feel.fade.out, keeper.hp <= 0 and (keeper.time - feel.keeper.again + 15) / 15 or 0)
  if dark > 0 then qge.draw_rect(-1000, -1000, 3920, 3080, math.floor(math.min(1, dark) * 255)) end        -- black, and how much of it
end

return hud
