-- A light on the ground: here something will strike in a moment. When the light is full, it strikes.
local Mark = {
  shape = "none", mark = "disc", mark_color = 0xFF1810B0, mark_width = 0.06, mark_glow = 0.4,
  lamp = "#ff4020", lamp_range = 3, lamp_power = 1.2, lamp_height = 0.6,
  mark_radius = 1.2,                                       -- metres around it that the blow reaches
  left = 40,                                               -- ticks until the blow
}

function Mark.on_spawn(me, state) me.whole = me.left end

function Mark.on_tick(me, state)
  if me.owner.gone or me.owner.light ~= me then me:remove() return end     -- whoever wanted to strike was stopped
  me.left = me.left - 1
  me.mark_fill = 1 - me.left / me.whole
  if me.left > 0 then return end
  for _, other in ipairs(qge.hit(me, { distance = me.mark_radius, team = 1 })) do other:hurt(1, me, state) end
  qge.sparks { at = me, y = 0.1, count = 24, speed = 5, color = 0xFF6030FF }
  me:remove()
end

return Mark
