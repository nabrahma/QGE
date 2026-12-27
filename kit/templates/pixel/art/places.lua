-- The ground and what is far behind it. Whoever draws a wall that repeats lets both ends meet: here everything is counted modulo the size.
local function bricks(p, w, h, ramp, high, wide)
  p:fill(0, 0, w, h, function(x, y)
    local row = y // high
    local bx = (x + (row % 2) * wide / 2) % w
    local n = (bx // wide + row * 7) % 97
    local u, v = bx % wide, y % high
    if v < 1 or u < 1 then return ramp .. 1 end
    local tone = 0.3 + 0.28 * art.chance(n // 1, 5) + (v < 2 and 0.16 or 0) - (v > high - 2 and 0.12 or 0)
    if art.chance(x // 1 * 131 + y // 1 * 17, 9) > 0.955 then tone = tone - 0.25 end
    return ramp, art.clamp(tone, 0, 0.99)
  end)
end

return {
  -- 64 pixels are 3.2 metres: land_fill_size in the scenes
  rock = { size = { 64, 64 }, anchor = { 0, 0 }, outline = false, draw = function(p) bricks(p, 64, 64, "stone", 8, 16) end },

  -- Runs along the edge of the land: the upper third over floors, the middle beside walls, the lower one under ceilings. Of the 24
  -- pixels of each 6 stand out of the land: that is 1.2 metres, land_edge_size in the scenes.
  edge = { size = { 96, 72 }, anchor = { 0, 0 }, outline = false, draw = function(p)
    local function moss(from, to, x, seed) return art.chance(x // 4, seed) * (to - from) + from end
    p:fill(0, 0, 96, 72, function(x, y)
      local row = y // 24
      local deep = row == 2 and 71.5 - y or y - 24 * row   -- 6 is the border itself, more is inside
      if row == 0 and deep > 4 and deep < moss(8, 12, x, 1) then return "moss", art.clamp(1.15 - deep * 0.09, 0, 0.99) end
      if row == 1 and deep > 5 and deep < moss(6, 9, x, 2) then return deep < 6 and "stone3" or "stone2" end
      if row == 2 and deep > 5 and deep < moss(7, 9, x, 3) then return "moss1" end
    end)
    for i = 0, 31 do
      local x, tall = i * 3 + 1, 1 + 4 * art.chance(i, 4)
      if art.chance(i, 5) > 0.35 then p:line(x, 5, x + (art.chance(i, 6) > 0.5 and 1 or -1), 5 - tall, i % 3 == 0 and "moss4" or "moss3") end     -- grass
      if i % 4 == 0 then p:line(x, 66, x, 67 + 4 * art.chance(i, 7), "moss2") end                    -- roots that hang down
    end
  end },

  pillar = { size = { 40, 160 }, anchor = { 20, 160 }, outline = false, draw = function(p)
    p:fill(-14, -160, 28, 160, function(x, y)
      if y % 20 < 1 then return "stone1" end
      return "stone", art.clamp(0.42 - math.abs(x + 4) / 40 + 0.12 * art.chance(y // 20 * -1 // 1, 3), 0, 0.6)
    end)
    for _, y in ipairs { -160, -8 } do p:box(-18, y, 36, 8, "stone2") p:box(-18, y, 36, 1, "stone3") end
  end },
}
