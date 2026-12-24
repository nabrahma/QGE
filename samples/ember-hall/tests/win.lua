-- A bot that plays like somebody who has understood the game: it steps out of the light before the blow falls, out of the way of
-- embers, throws its own at those who keep away, and hits whoever stands nearest. It is asked in every tick, may look at
-- everything and changes nothing.
local feel = require "feel"

-- Away from (x, z), but not into a wall: then along it.
local function away(keeper, x, z, late)
  local dx, dz = keeper.x - x, keeper.z - z
  local far = math.max(0.1, qge.sqrt(dx * dx + dz * dz))
  dx, dz = dx / far, dz / far
  if math.abs(keeper.x + dx * 3) > 9 or math.abs(keeper.z + dz * 3) > 6 then dx, dz = -dz, dx end
  return ("move %.2f %.2f"):format(dx, dz) .. (late and "; press dash" or "")
end

-- What to do about the danger that is nearest in time, or nil.
local function dodge(keeper)
  for _, spit in ipairs(qge.things("spit")) do             -- a step to the side, a dash when it is close
    local x, z = qge.direction(spit.turn)
    local dx, dz = keeper.x - spit.x, keeper.z - spit.z
    local ahead, beside = dx * x + dz * z, dx * z - dz * x
    if ahead > 0 and ahead < 3.5 and math.abs(beside) < 0.9 then
      local side = beside > 0 and 1 or -1
      return ("move %.2f %.2f"):format(z * side, -x * side) .. (ahead < 1.6 and "; press dash" or "")
    end
  end
  for _, sort in ipairs { { "husk", feel.husk, 14, 7 }, { "warden", feel.warden, 34, 10 } } do
    for _, foe in ipairs(qge.things(sort[1])) do
      local left = sort[2].announce - foe.time
      if foe.doing == "announce" and left < sort[3] and foe:distance(keeper) < sort[2].reach + 0.8 then
        return away(keeper, foe.x, foe.z, left < sort[4])
      end
    end
  end
end

return function(state, tick)
  if state.quiet > 300 then return "end" end
  local keeper = qge.find("Keeper")
  local step = dodge(keeper)
  if step then return step end
  local spitter = qge.nearest("spitter", keeper, 9)
  if spitter and keeper.embers > 0 and keeper:sees(spitter) and spitter.doing ~= "arrive" then
    return ("move 0 0; aim %.2f %.2f; press special"):format(spitter.x, spitter.z)
  end
  local near, best = nil, 99
  for _, kind in ipairs { "husk", "spitter", "warden" } do
    local foe = qge.nearest(kind, keeper)
    if foe and foe:distance(keeper) - foe.radius < best then near, best = foe, foe:distance(keeper) - foe.radius end
  end
  if not near then return "move 0 0" end
  if best < 2 then return ("move 0 0; aim %.2f %.2f; press attack"):format(near.x, near.z) end
  local dx, dz = keeper:way_to(near)
  return ("move %.2f %.2f"):format(dx or 0, dz or 0)
end
