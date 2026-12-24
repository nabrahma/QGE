-- What is written over the picture: his life as candles, his embers and boons, the keys that he has not tried yet, what a gift
-- does, and the red edge of a wound.
local boons = require "boons"
local feel = require "feel"
local gift = require "gift"
local waves = require "waves"

local hud = {}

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
end

local function status(state, keeper)
  for i = 1, keeper.life do
    candle(70 + (i - 1) * 52, 960, i <= keeper.hp, math.floor(4 * qge.sin(state.ticks * 11 + i * 70)))
  end
  for i = 1, keeper.most do                                -- the embers that he can throw
    local x, full = 70 + keeper.life * 52 + 24 + (i - 1) * 46, i <= keeper.embers
    qge.draw_rect(x - 3, 985, 38, 38, 0x05070CC0)
    qge.draw_rect(x, 988, 32, 32, full and 0xFF9A38FF or 0x2A303CFF)
    if full then qge.draw_rect(x + 8, 996, 16, 16, 0xFFE8B0FF) end
  end
  for i, id in ipairs(state.boons) do                      -- what he has chosen, small, at the right edge
    qge.draw_text(boons.get(id).name, 1850, 40 + (i - 1) * 36, 28, 0xC8CCD8C0, "right")
  end
end

local function keys(state)
  local new = {}
  if not state.walked then new[#new + 1] = "W A S D  walk" end
  if not state.struck then new[#new + 1] = "Left mouse  hit" end
  if not state.dashed then new[#new + 1] = "Space  dash" end
  if not state.threw then new[#new + 1] = "Right mouse  ember" end
  if #new > 0 then qge.draw_text(table.concat(new, "        "), 1240, 985, 36, 0xE8ECF4FF, "middle") end
end

-- A wide dark band with one large line and one small one, so that no lamp behind them makes them hard to read. Everything that
-- the game says stands in one, above his candles or at the top, and never on them. `seen` is 0 to 1.
local function band(y, large, small, seen)
  local alpha = math.floor((seen or 1) * 255)
  qge.draw_rect(0, y, 1920, small and 190 or 130, 0x05070C00 + alpha * 200 // 255)
  qge.draw_text(large, 960, y + 18, 66, 0xFFD8A000 + alpha, "middle")
  if small then qge.draw_text(small, 960, y + 116, 38, 0xE8ECF400 + alpha, "middle") end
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

local function gifts()
  local mine = gift.nearest()
  for _, one in ipairs(qge.things("gift")) do
    local x, y = qge.to_screen(one, one == mine and 2.75 or 2.1)
    qge.draw_text(boons.get(one.boon).name, x, y, 36, one == mine and 0xFFD8A0FF or 0xE8ECF4E0, "middle")
  end
  if mine then
    local boon = boons.get(mine.boon)
    band(700, boon.name, boon.says .. ".   E: take it")
  elseif #qge.things("gift") > 0 then
    band(700, "Choose one", "Walk to a flame and press E")
  end
end

function hud.draw(state)
  local keeper = qge.find("Keeper")
  local red = state.now.red / 40
  if keeper.hp == 1 then red = math.max(red, 0.35 + 0.15 * qge.sin(state.ticks * 6)) end           -- he has one left
  if keeper.hp <= 0 then red = 1 end
  if red > 0 then edge(red) end
  status(state, keeper)
  if #qge.things("gift") == 0 then keys(state) end         -- one thing at a time
  gifts()
  elder()

  local room = waves.room(state)
  if state.age < feel.fade.told then
    local seen = math.min(1, state.age / 25, (feel.fade.told - state.age) / 25)
    band(740, room.name, nil, seen)
  end
  if not room.next and state.quiet > feel.lamp.told then
    local function count(n, one) return n .. " " .. one .. (n == 1 and "" or "s") end
    band(140, "The hall is warm again", ("%d:%02d minutes, %s, %s.   E: once more"):format(state.ticks // 3600, state.ticks // 60 % 60,
      count(state.wounds, "wound"), count(state.falls, "fall")))
  end
  local dark = math.max(1 - state.age / feel.fade.come, state.leaving / feel.fade.out, keeper.hp <= 0 and (keeper.time - feel.keeper.again + 15) / 15 or 0)
  if dark > 0 then qge.draw_rect(0, 0, 1920, 1080, math.floor(math.min(1, dark) * 255)) end        -- black, and how much of it
end

return hud
