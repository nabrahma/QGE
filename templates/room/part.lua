-- Something that is only to be seen: the sword of the hero, the light it leaves in the air.
-- With `left` it fades, and is gone after so many ticks.
local Part = { shape = "none", shadow = false }

function Part.on_tick(me, state)
  if not me.left then return end
  if me.left == 0 then me:remove() return end
  me.tint = me.tint - (me.tint & 0xFF) // me.left          -- the last two digits of a colour say how solid it is
  me.left = me.left - 1
end

return Part
