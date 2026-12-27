-- The hero, looking right, 0 0 between his feet. One body for all moves: a pose says how far each limb is turned.
local calm = { x = 0, y = 0, lean = 0, head = 0, leg = -8, knee = 8, back_leg = 10, back_knee = 8, arm = 12, elbow = -30, sword = 60, back_arm = 16, back_elbow = -24, wind = 0 }
local function pose(changes)
  local new = {}
  for name, value in pairs(calm) do new[name] = changes[name] or value end
  return new
end

local function body(p, o)
  local function leg(turn, knee)
    p:with({ turn = turn }, function()
      p:limb(0, 0, 0, 5, 2.2, 1.9, "leather")
      p:with({ y = 5, turn = knee }, function() p:limb(0, 0, 0, 4, 1.8, 1.7, "leather") p:box(-1.5, 4, 4.5, 2.5, "ink2") end)
    end)
  end
  local function arm(turn, elbow, sword)
    p:with({ y = -8, turn = turn }, function()
      p:limb(0, 0, 0, 3.5, 1.8, 1.6, "cloth")
      p:with({ y = 3.5, turn = elbow }, function()
        p:limb(0, 0, 0, 3, 1.4, 1.4, "skin")
        if sword then p:with({ y = 4, turn = sword }, function() p:limb(1, 0, 12, 0, 1.3, 0.6, "steel4") p:line(1, -2, 1, 2, "leather3") end) end
      end)
    end)
  end
  p:with({ x = o.x, y = -11.5 + o.y, turn = o.lean }, function()
    arm(o.back_arm, o.back_elbow)
    leg(o.back_leg, o.back_knee)
    leg(o.leg, o.knee)
    p:area({ -2.8, -10, 2.8, -10, 4, 1.5, -4, 1.5 }, "cloth")
    p:line(-3, -0.5, 3, -0.5, "leather3")
    p:area({ 1, -10.5, -3, -10.5, -9, -9 + o.wind, -8, -6.5 + o.wind, -2, -8.5 }, "scarf")
    p:with({ x = 0.5, y = -11, turn = o.head }, function()
      p:oval(0.5, -3.5, 4.6, 4.4, "skin")
      p:area({ -5, -2, -5, -7, -2, -9.5, 3, -9.5, 6, -6.5, 5.5, -5, 1.5, -5.5, -0.5, -3, -1, 0, -4, 0 }, "hair")
      p:box(3, -4.5, 1, 2, "ink1")
    end)
    arm(o.arm, o.elbow, o.sword)
  end)
end

local function move(frames, loop, draw) return { size = { 52, 44 }, anchor = { 26, 43 }, frames = frames, loop = loop, draw = function(p, t, n) body(p, draw(t, n)) end } end
local raised = pose { x = -1, lean = -10, arm = -190, elbow = -20, sword = 70, back_arm = -30, leg = -20, back_leg = 20 }
local struck = pose { x = 3, lean = 14, arm = -62, elbow = -6, sword = 72, back_arm = 50, leg = -34, knee = 20, back_leg = 34, wind = -3 }

return {
  hero_idle = move(6, true, function(t) local w = art.wave(t) return pose { y = 0.6 - 0.6 * w, arm = 12 + 3 * w, head = 1.5 * w, wind = w } end),
  hero_run = move(8, true, function(t)
    local a, b = art.wave(t), art.wave(t + 0.25)
    return pose { lean = 14, y = 1 - 2 * math.abs(b), head = -6, leg = 46 * a - 28, knee = 36 + 30 * b, back_leg = -46 * a - 28, back_knee = 36 - 30 * b,
      arm = 30 - 18 * a, elbow = -50, sword = 185, back_arm = 50 * a - 10, back_elbow = -60, wind = -3 + b }
  end),
  -- up, at the top, down
  hero_jump = move(3, false, function(t)
    return art.keys(t, { { 0, pose { lean = 6, leg = -50, knee = 70, back_leg = 24, back_knee = 20, arm = -30, back_arm = 60, wind = 5 } },
      { 0.5, pose { leg = -40, knee = 60, back_leg = 10, back_knee = 50, arm = -10, back_arm = 40, wind = 0 } },
      { 1, pose { lean = -4, leg = -24, knee = 26, back_leg = 16, back_knee = 20, arm = -60, back_arm = 100, wind = -7 } } })
  end),
  -- The first picture raises the blade, the second one hits: that is when the rules hurt somebody.
  hero_strike = move(5, false, function(t, n) return ({ [0] = raised, struck, struck, pose { x = 2, lean = 8, arm = -30, elbow = -6, sword = 70, leg = -20, back_leg = 20 }, calm })[n] end),

  -- What the blade leaves in the air. It turns with the blow, so it looks along 0 0 to the right.
  slash = { size = { 48, 48 }, anchor = { 24, 24 }, frames = 4, outline = false, draw = function(p, t, n)
    p:fill(-24, -24, 48, 48, function(x, y)
      local far, turn = math.sqrt(x * x + y * y), art.angle(x, y)
      local from, to = -78 + 130 * art.part(t, 0.3, 1), -20 + 95 * art.part(t, 0, 0.5)
      if turn < from or turn > to then return end
      local thick = 6.5 * art.sin(180 * (turn - from) / (to - from)) * (1 - 0.7 * t)
      if far < 22 and far > 22 - thick then return far > 21.5 - thick * 0.5 and "steel4" or n < 2 and "cloth4" or "cloth3" end
    end)
  end },
}
