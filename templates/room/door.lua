-- The way out. When nobody is left to fight it sinks into the ground and becomes a light that leads on.
-- In the scene file, `leads_to` is the next room. A door without it is the end of the game.
local Door = {
  model = "box", tint = "#80603c", shape = "box", solid = true, fixed = true,
  lamp = "#60ffb0", lamp_power = 8, lamp_height = 3.2,     -- dark until lamp_range is more than 0
  sinking = 4,                                             -- metres per second
}

function Door.on_tick(me, state)
  if #qge.things("imp") > 0 then return end
  if me.solid then
    qge.play "ring"
    me.solid, me.tint, me.glow, me.lamp_range = false, 0x60FFB0FF, 1.2, 7
  end
  me.y = math.max(0.04 - me.sy, me.y - me.sinking / 60)    -- its upper side stays to be seen
  if state.over or qge.find("Hero"):distance(me) > 0.9 then return end
  if me.leads_to then
    state.room = me.leads_to
    qge.load_scene(me.leads_to)
  else
    state.over = true
  end
end

return Door
