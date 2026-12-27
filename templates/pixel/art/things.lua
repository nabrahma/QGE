-- What stands around: the lamp of the bench, what one finds, the way out.
local function flame(p, x, y, size, t, seed)               -- a drop that sways and flickers. t goes round, so noise is mixed from both ends
  p:fill(x - size, y - size * 2.4, size * 2, size * 2.4, function(px, py)
    local up = (y - py) / (size * 2.3)
    local wide = size * math.sqrt(math.max(1 - up, 0)) * (0.5 + 0.5 * math.min(up * 4, 1))
    local n = art.mix(art.noise(px * 0.4, py * 0.25 + 6 * t, seed), art.noise(px * 0.4, py * 0.25 + 6 * t - 6, seed), t)
    local d = math.abs(px - x - art.wave(t + up * 0.6) * size * 0.35 * up) / wide + (n - 0.5) * 0.9 * up
    if d < 1 then return "fire", art.clamp(1.05 - d * 0.65 - up * 0.45, 0, 1) end
  end)
end

return {
  bench = { size = { 52, 48 }, anchor = { 26, 47 }, frames = 8, loop = true, draw = function(p, t)
    p:box(-21, -36, 3, 36, "leather") p:box(-21, -36, 9, 2, "leather3")
    p:box(-15, -34, 6, 1, "steel3") p:box(-16, -24, 8, 2, "steel2") p:box(-16, -33, 1, 9, "steel2") p:box(-9, -33, 1, 9, "steel2")
    flame(p, -12, -24, 3.4, t, 3)
    p:box(-12, -10, 32, 3, "leather") p:box(-12, -19, 32, 2, "leather") p:box(-12, -15, 32, 2, "leather")
    for _, x in ipairs { -10, 15 } do p:box(x, -20, 3, 20, "leather") end
  end },

  gift = { size = { 32, 32 }, anchor = { 16, 16 }, frames = 8, loop = true, draw = function(p, t)
    p:circle(0, 0, 6 + 0.6 * art.wave(t), "spirit")
    p:circle(-2, -2.5, 1.6, "spirit4")
    for i = 0, 2 do                                        -- three sparks go round it, behind and in front
      local turn = 360 * (t + i) / 3
      local x, y = 12 * art.cos(turn), 5 * art.sin(turn)
      if y > 0 or math.abs(x) > 7 then p:box(x - 1, y - 1, 2, 2, y > 0 and "spirit4" or "spirit2") end
    end
  end },

  goal = { size = { 52, 76 }, anchor = { 26, 75 }, frames = 8, loop = true, draw = function(p, t)
    p:area({ -20, 0, -20, -46, -14, -60, 0, -68, 14, -60, 20, -46, 20, 0 }, "stone")
    p:fill(-14, -60, 28, 60, function(x, y)                -- light that rises in the door
      if y < -46 and (x / 14) ^ 2 + ((y + 46) / 14) ^ 2 > 1 then return end
      local n = art.mix(art.noise(x * 0.25, y * 0.09 + 5 * t, 7), art.noise(x * 0.25, y * 0.09 + 5 * t - 5, 7), t)
      return "fire", art.clamp(1.15 - math.abs(x) / 16 + y / 130 + (n - 0.5) * 0.7, 0.3, 1)
    end)
    for i = 0, 3 do p:box(-20, -10 - i * 11, 6, 1, "stone1") p:box(14, -5 - i * 11, 6, 1, "stone1") end
    p:area({ -3, -60, 3, -60, 4, -68, -4, -68 }, "stone4")
  end },
}
