-- How far a dash goes. It flies over everything low, but it must not end there, or the ground would throw him out sideways. So it
-- goes a little farther and he is across, or it ends at the edge. Who slid along a wall and is over something low all the same
-- flies on to the nearest edge.
local feel = require "feel"

local leap = {}

local LOW = { "pit", "bench", "lamp" }
local HIGH = { "wall", "pillar", "door", "gift" }

local function inside(me, one, x, z)
  local dx, dz, wide = x - one.x, z - one.z, me.radius + 0.03
  if one.shape == "circle" then return qge.sqrt(dx * dx + dz * dz) < one.radius * one.sx + wide end
  local ax, az = qge.direction(one.turn)                   -- as it stands, for benches are turned a little
  return math.abs(dx * az - dz * ax) < one.sx / 2 + wide and math.abs(dx * ax + dz * az) < one.sz / 2 + wide
end

local function over_low(me, x, z)
  for _, kind in ipairs(LOW) do
    for _, one in ipairs(qge.things(kind)) do
      if inside(me, one, x, z) then return true end
    end
  end
  return false
end

-- `way` metres the way he looks, and what can be made of it.
function leap.way(me, way)
  local x, z = qge.direction(me.turn)
  local most = way + feel.keeper.dash_over
  for _, kind in ipairs(HIGH) do                           -- no farther than the first wall
    local _, far = qge.ray(me.x, me.z, me.x + x * most, me.z + z * most, { kind = kind, radius = me.radius })
    if far then most = math.min(most, far) end
  end
  local function ends_well(far) return not over_low(me, me.x + x * far, me.z + z * far) end
  local wanted = math.min(way, most)
  if ends_well(wanted) then return way end                 -- walls stop him by themselves
  for far = wanted, most, 0.1 do
    if ends_well(far) then return far end
  end
  for far = wanted, 0, -0.1 do
    if ends_well(far) then return far end
  end
  return 0
end

-- The way to the nearest ground, one metre long, or nil when he stands on it.
function leap.out(me)
  if not over_low(me, me.x, me.z) then return nil end
  for far = 0.1, 3, 0.1 do
    for turn = 0, 330, 30 do
      local x, z = qge.direction(me.turn + turn)
      if not over_low(me, me.x + x * far, me.z + z * far) then return x, z end
    end
  end
end

return leap
