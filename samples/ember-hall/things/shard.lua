-- A piece of somebody who fell apart, or the ash that is left of him. Nobody can touch it, and after a while it is gone.
return {
  model = "splinter", tint = "#93a3b4", shape = "none", drag = 2.5,
  life = 55, stays = false,
  on_tick = function(me, state)
    me.life = me.life - 1
    if me.stays then
      if me.life == -500 then me.fade_ticks = 90 end
      return
    end
    if me.y > 0.02 then
      me.vy, me.pitch = me.vy - 14 / 60, me.pitch + 11
    else
      me.y, me.vy, me.drag = 0.01, 0, 12                   -- it lies
    end
    if me.life == 0 then me.fade_ticks = 25 end
  end,
}
