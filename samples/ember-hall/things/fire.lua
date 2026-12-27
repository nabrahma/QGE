-- Burning ground, where he dashed with "Burning steps". It hurts every foe that stands in it, but nobody more often than twice a
-- second, however many flames there are.
local feel = require "feel"

local Fire = {
  shape = "none", mark = "spot", mark_radius = 0.7, mark_color = 0xFF701060, mark_glow = 0.4, team = 1, time = 0,
}

function Fire.on_spawn(me, state)
  qge.spawn("flame", 0, 0, { parent = me, high = 0.8 })
end

function Fire.on_tick(me, state)
  me.time = me.time + 1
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
