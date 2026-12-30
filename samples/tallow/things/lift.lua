-- A stone slab on a chain that goes to and fro. In the scene: to_x and to_z, how far; ticks, for one way; wide; chain, how long it is.
local Lift = { shape = "box", size = { 3, 0.5, 0.4 }, solid = true, fixed = true, low = true, wide = 3, to_x = 0, to_z = 0, ticks = 180, chain = 7.5, time = 0, from_x = 0, from_z = 0 }

function Lift.on_spawn(me)
  me.width, me.from_x, me.from_z = me.wide, me.x, me.z
  qge.spawn("", 0, -0.08, { parent = me, sprite = "slab", sprite_height = me.wide / 6, shadow = false })
  for _, side in ipairs { -1, 1 } do
    qge.spawn("", side * (me.wide / 2 - 0.2), 0.3, { parent = me, y = 0.4, sprite = "chain", sprite_height = me.chain, tint = "#506078", shadow = false })
  end
end

-- Softly at both ends: s * s * (3 - 2 * s). The velocity is the way to where it is one tick later, so whoever stands on it comes along.
local function place(me, time)
  local s = time % (2 * me.ticks) / me.ticks
  if s > 1 then s = 2 - s end
  s = s * s * (3 - 2 * s)
  return me.from_x + me.to_x * s, me.from_z + me.to_z * s
end

function Lift.on_tick(me)
  me.time = me.time + 1
  local x, z = place(me, me.time)
  me.vx, me.vz = (x - me.x) * 60, (z - me.z) * 60
end

return Lift
