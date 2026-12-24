-- What is written over the picture: his life as candles, the keys that he has not tried yet, and the red edge of a wound.
local feel = require "feel"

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
  for i = 0, 11 do                                         -- strips that get weaker towards the middle
    local color = 0xE0281800 + math.floor(strong * (1 - i / 12) ^ 2 * 150)
    local a, b = i * 14, 14
    qge.draw_rect(a, a, 1920 - 2 * a, b, color)
    qge.draw_rect(a, 1080 - a - b, 1920 - 2 * a, b, color)
    qge.draw_rect(a, a + b, b, 1080 - 2 * (a + b), color)
    qge.draw_rect(1920 - a - b, a + b, b, 1080 - 2 * (a + b), color)
  end
end

function hud.draw(state)
  local keeper = qge.find("Keeper")
  local red = state.now.red / 40
  if keeper.hp == 1 then red = math.max(red, 0.35 + 0.15 * qge.sin(state.ticks * 6)) end           -- he has one left
  if keeper.hp <= 0 then red = 1 end
  if red > 0 then edge(red) end

  for i = 1, feel.keeper.life do
    candle(70 + (i - 1) * 52, 960, i <= keeper.hp, math.floor(4 * qge.sin(state.ticks * 11 + i * 70)))
  end

  local keys = {}
  if not state.walked then keys[#keys + 1] = "W A S D  walk" end
  if not state.struck then keys[#keys + 1] = "Left mouse  hit" end
  if not state.dashed then keys[#keys + 1] = "Space  dash" end
  if #keys > 0 then qge.draw_text(table.concat(keys, "        "), 960, 985, 38, 0xE8ECF4FF, "middle") end

  if state.quiet > 90 then
    qge.draw_rect(0, 400, 1920, 220, 0x05070CB0)
    qge.draw_text("The porch is quiet", 960, 425, 72, 0xFFD8A0FF, "middle")
    qge.draw_text(("%d seconds, %d wounds. E: once more"):format(state.ticks // 60, state.wounds), 960, 530, 40, 0xE8ECF4FF, "middle")
  end
end

return hud
