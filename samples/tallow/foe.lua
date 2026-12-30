-- What beetles, moths and spitters have in common: being hit, falling apart, and hurting whoever touches them.
local foe = {}

function foe.touch(me, other, state)
  if other.kind == "tallow" and me.hp > 0 then other:hurt(1, me, state) end
end

function foe.look(me, sprite, high, down, more)            -- the picture hangs on the body
  local fields = { parent = me, y = -0.02, sprite = sprite, sprite_height = high, shadow = false }
  for name, value in pairs(more or {}) do fields[name] = value end
  me.look = qge.spawn("", 0, down, fields)
end

-- hard: what flies off is stone, and it rings. Returns true when that was the last blow.
function foe.hurt(me, amount, from, state, color)
  me.hp, me.stagger = me.hp - amount, me.staggers
  me.look.flash_ticks = 7
  qge.play("hit", { x = me.x, z = me.z, vary = 0.25 })
  qge.freeze(me.hp > 0 and 4 or 7)
  qge.shake(0.09, 9, from.x < me.x and 90 or -90)
  qge.sparks { x = me.x, z = me.z + me.height / 2, count = 9, speed = 6, size = 0.12, seconds = 0.4, color = color, cover = 1, glow = 0, turn = from.x < me.x and 90 or -90, width = 120 }
  if me.hp > 0 then return false end
  qge.play("burst", { x = me.x, z = me.z, vary = 0.2 })
  qge.sparks { x = me.x, z = me.z + me.height / 2, count = 26, speed = 6, up = 4, size = 0.2, seconds = 0.7, color = color, cover = 1, glow = 0 }
  qge.sparks { x = me.x, z = me.z + me.height / 2, count = 12, speed = 2, up = 1, gravity = -2, size = 0.1, seconds = 1, color = 0xFFC070FF }
  me:remove()
  return true
end

return foe
