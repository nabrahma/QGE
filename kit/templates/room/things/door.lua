-- The way out. When nobody is left to fight it sinks into the ground, and a light on the floor shows where to go.
-- In the scene file, `leads_to` is the next room. A door without it is the end of the game.
local Door = {
  model = "box", tint = "#80603c", shape = "box", solid = true, fixed = true,
  lamp = "#60ffb0", lamp_power = 9,                        -- dark, until lamp_range is more than 0
  sinking = 3,                                             -- metres per second
}

function Door.on_tick(me, state)
  if #qge.things("imp") > 0 then return end
  if me.solid then
    me.solid, me.lamp_range = false, 8
    me.light = qge.spawn("", me.x, me.z + 0.4, { mark = "line", mark_radius = 5, mark_width = 1.6, mark_color = 0x60FFB050 })
    qge.play "ring"
  end
  me.y = math.max(-me.sy - 0.1, me.y - me.sinking / 60)
  me.lamp_height = 1 - me.y                                -- counted from the door, so the light stays in the passage
  me.light.mark_glow = 0.4 + 0.3 * qge.sin(state.ticks * 4)     -- it breathes, once in 90 ticks
  local hero = qge.find("Hero")
  if state.over or not hero or hero:distance(me) > 0.9 then return end
  if me.leads_to then
    state.room = me.leads_to
    qge.load_scene(me.leads_to)
  else
    state.over = true
  end
end

return Door
