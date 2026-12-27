local Arrow = { model = "box", scale = { 0.08, 0.08, 0.7 }, shape = "circle", radius = 0.1, sensor = true, flies = true, shadow = false, glow = 1.5, tint = "#ffd080" }

function Arrow.on_spawn(me, state)
  me.y, me.left = 0.9, 90
end

function Arrow.on_tick(me, state)
  me.left = me.left - 1
  if me.left == 0 then me:remove() end
end

function Arrow.on_touch(me, other, state)
  if other.hurt then other:hurt(15, me, state) end
  me:remove()
end

return Arrow
