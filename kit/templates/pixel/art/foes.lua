-- The crawler: a lump of slime that waddles to the right. 0 0 is the ground under its middle.
return {
  crawler = { size = { 32, 26 }, anchor = { 16, 25 }, frames = 6, loop = true, draw = function(p, t)
    local w, high = art.wave(t), 1 + 0.14 * art.wave(t * 2)
    for i, x in ipairs { -7, 0, 7 } do                     -- small feet, one after the other
      p:oval(x + 1.5 * art.wave(t + i / 3), -1.5 - math.max(art.wave(t + i / 3 + 0.25), 0) * 1.5, 2.6, 1.8, "slime1")
    end
    p:with({ y = -2 }, function()
      p:area({ -11, 0, -11, -5 * high, -8, -11 * high, -2, -15 * high, 4, -15 * high, 9, -11 * high, 12, -5, 12, 0 }, "slime2")
      p:oval(1, -7 * high, 10, 7.5 * high, "slime")
      for i, x in ipairs { -7, -3, 2 } do p:area({ x - 2, -12 * high, x + 2, -13 * high, x - 1.5 + w, -18 * high - i % 2 }, "slime3") end
      p:oval(6.5, -8 * high, 3, 3, "steel4")
      p:box(7, -9 * high, 2, 3, "ink1")
      p:line({ 4, -11.5 * high, 7, -11.5 * high, 9, -10.5 * high }, "slime1")
      p:line({ 5, -2.5, 8, -2, 10, -3 }, "slime1")
    end)
  end },
}
