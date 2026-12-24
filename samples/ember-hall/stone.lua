-- What the halls are built of. Nothing here has rules: a kind only says what each of these looks like and whether it is in the
-- way, so that a scene needs four lines for a wall, and a new look is one change here.
local function wall(more)
  local kind = { model = "box", tint = "#2b3240", shape = "box", solid = true, fixed = true }
  for name, value in pairs(more or {}) do kind[name] = value end
  return kind
end

return {
  wall = wall(),
  pillar = wall { model = "cylinder", tint = "#4a5464", shape = "circle", radius = 0.45 },
  bench = wall { tint = "#4b4650", low = true },           -- one sees and shoots over it
  pit = wall { tint = "#040509", low = true, shadow = false },                       -- a hole. A dash goes over it
  edge = { model = "box", tint = "#59657a", shape = "none", shadow = false },
  plate = { model = "box", tint = "#424c5b", shape = "none", shadow = false },
  foot = { model = "box", tint = "#3c4553", shape = "none" },
  rubble = { model = "box", tint = "#465060", shape = "none" },
  banner = { model = "box", tint = "#3a3540", shape = "none" },
}
