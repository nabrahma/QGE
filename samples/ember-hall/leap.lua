-- How far a dash goes. It flies over pits, but it must not end in one, or the ground would throw him out sideways. So it goes a
-- little farther and he is across, or it ends at the edge.
local feel = require "feel"

local STONE = { "wall", "pillar", "bench", "lamp", "door" }

local function over_pit(me, x, z)
  for _, pit in ipairs(qge.things("pit")) do
    local wide = me.radius + 0.03
    if math.abs(x - pit.x) < pit.sx / 2 + wide and math.abs(z - pit.z) < pit.sz / 2 + wide then return true end
  end
  return false
end

-- `way` metres the way he looks, and what can be made of it.
return function(me, way)
  local x, z = qge.direction(me.turn)
  local most = way + feel.keeper.dash_over
  for _, kind in ipairs(STONE) do                          -- no farther than the first wall
    local _, far = qge.ray(me.x, me.z, me.x + x * most, me.z + z * most, { kind = kind, radius = me.radius })
    if far then most = math.min(most, far) end
  end
  local wanted = math.min(way, most)
  local function ends_well(far) return not over_pit(me, me.x + x * far, me.z + z * far) end
  if ends_well(wanted) then return way end
  for far = wanted, most, 0.1 do
    if ends_well(far) then return far end
  end
  for far = wanted, 0, -0.1 do
    if ends_well(far) then return far end
  end
  return 0
end
