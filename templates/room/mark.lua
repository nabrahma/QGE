-- A light on the ground: here something will strike in a moment. When it is full, it strikes.
local Mark = {
  model = "cylinder", tint = "#ff402060", glow = 1.2, shape = "none", shadow = false,
  size_of_blow = 1.2, left = 40,
  lamp = "#ff4020", lamp_range = 3, lamp_power = 3, lamp_height = 0.6,
}

function Mark.on_spawn(me, state)
  me.whole = me.left
  me.sx, me.sy, me.sz = me.size_of_blow * 2, 0.03, me.size_of_blow * 2
  me.filling = qge.spawn("part", 0, 0, { parent = me, y = 0.5, model = "cylinder", tint = "#ff6030", glow = 2, shadow = false, scale = { 0.01, 1, 0.01 } })
end

function Mark.on_tick(me, state)
  me.left = me.left - 1
  me.filling.sx = 1 - me.left / me.whole
  me.filling.sz = me.filling.sx
  if me.left > 0 then return end
  for _, other in ipairs(qge.hit(me, { distance = me.size_of_blow, team = 1 })) do other:hurt(1, me, state) end
  qge.sparks { at = me, y = 0.1, count = 24, speed = 5, color = 0xFF6030FF }
  me:remove()
end

return Mark
