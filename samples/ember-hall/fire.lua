-- Burning ground, where he dashed with "Burning steps". It hurts every foe that stands in it, but nobody more often than twice a
-- second, however many flames there are.
local feel = require "feel"

local Fire = {
  shape = "none", mark = "spot", mark_radius = 0.8, mark_color = 0xFF8A20B0, mark_glow = 1, team = 1, time = 0,
}

function Fire.on_spawn(me, state)
  me.tongue = qge.spawn("", 0, 0, { parent = me, model = "cone", scale = { 0.4, 0.5, 0.4 }, tint = "#ffa600", glow = 1.2, shadow = false })
end

function Fire.on_tick(me, state)
  me.time = me.time + 1
  me.tongue.sy = 0.5 + 0.16 * qge.sin(me.time * 21 + me.x * 90)
  if me.time == feel.fire.burns then me.fade_ticks = 14 end
  if me.fade_ticks > 0 then return end
  for _, foe in ipairs(qge.hit(me, { distance = 0.7, team = 2 })) do
    if not foe.gone and foe.hurt and foe.doing ~= "arrive" and foe.burnt < state.ticks then
      foe.burnt = state.ticks + feel.fire.pause
      foe:hurt(feel.fire, me, state)
    end
  end
end

return Fire
