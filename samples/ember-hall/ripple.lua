-- A ring on the ground that runs outwards and fades: something heavy met the floor. Only to be seen.
local Ripple = {
  shape = "none", mark = "ring", mark_width = 0.16, mark_color = 0xFFC070C0, mark_glow = 0.8,
  from = 0.3, to = 2.2, life = 14, time = 0,
}

function Ripple.on_spawn(me, state)
  me.mark_radius = me.from
  me.fade_ticks = me.life
end

function Ripple.on_tick(me, state)
  me.time = me.time + 1
  local part = 1 - me.time / me.life
  me.mark_radius = me.from + (me.to - me.from) * (1 - part * part)
end

return Ripple
