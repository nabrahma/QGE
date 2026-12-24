-- A bot that plays like somebody who has understood the game: it steps out of the light before the blow falls, and hits
-- whoever stands nearest. It is asked in every tick, may look at everything and changes nothing.
local feel = require "feel"

local function walk(dx, dz) return ("move %.2f %.2f"):format(dx, dz) end

-- The husk whose blow would reach him soonest, and how many ticks are left.
local function danger(keeper)
  local worst, left = nil, 99
  for _, husk in ipairs(qge.things("husk")) do
    if husk.doing == "announce" and husk:distance(keeper) < feel.husk.reach + 0.7 then
      local ticks = feel.husk.announce - husk.time
      if ticks < left then worst, left = husk, ticks end
    end
  end
  return worst, left
end

return function(state, tick)
  if state.quiet > 120 then return "end" end
  local keeper = qge.find("Keeper")
  local husk, left = danger(keeper)
  if husk and left < 14 then                               -- away from it, and a dash when it gets late
    local dx, dz = keeper.x - husk.x, keeper.z - husk.z
    local far = math.max(0.1, qge.sqrt(dx * dx + dz * dz))
    dx, dz = dx / far, dz / far
    if math.abs(keeper.x + dx * 3) > 9 or math.abs(keeper.z + dz * 3) > 6 then dx, dz = -dz, dx end       -- no wall behind him
    return walk(dx, dz) .. (left < 7 and "; press dash" or "")
  end
  local near = qge.nearest("husk", keeper)
  if not near then return "move 0 0" end
  if keeper:distance(near) < 2.4 then
    return ("move 0 0; aim %.2f %.2f; press attack"):format(near.x, near.z)
  end
  local dx, dz = keeper:way_to(near)
  return walk(dx or 0, dz or 0)
end
