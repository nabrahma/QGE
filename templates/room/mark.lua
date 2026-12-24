-- A light on the ground: here something will strike in a moment. When the light is full, it strikes.
local Mark = {
  model = "cylinder", tint = "#ff181028", glow = 0.4, shape = "none", shadow = false,
  lamp = "#ff4020", lamp_range = 3, lamp_power = 1.2, lamp_height = 0.6,
  reach = 1.2,                                             -- metres around it that the blow reaches
  left = 40,                                               -- ticks until the blow
}

function Mark.on_spawn(me, state)
  me.whole = me.left
  me.sx, me.sy, me.sz = me.reach * 2, 0.03, me.reach * 2
  me.filling = qge.spawn("part", 0, 0, { parent = me, y = 0.5, model = "cylinder", scale = { 0.01, 1, 0.01 }, tint = "#ff2008c0", glow = 0.4 })
end

function Mark.on_tick(me, state)
  if me.owner.gone or me.owner.mark ~= me then me:remove() return end      -- whoever wanted to strike was stopped
  me.left = me.left - 1
  me.filling.sx = 1 - me.left / me.whole                   -- 1 is as wide as the mark, for it hangs on it
  me.filling.sz = me.filling.sx
  if me.left > 0 then return end
  for _, other in ipairs(qge.hit(me, { distance = me.reach, team = 1 })) do other:hurt(1, me, state) end
  qge.sparks { at = me, y = 0.1, count = 24, speed = 5, color = 0xFF6030FF }
  me:remove()
end

return Mark
