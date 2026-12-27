-- Something he can do from now on. In the scene: gives = hooks, says = what it is for. gives = wax: one more flame.
local WORLD = require "world"

local Gift = { shape = "circle", radius = 0.6, sensor = true, flies = true, sprite_height = 1.5, shadow = false, lamp = "#ffe0a0", lamp_range = 7, lamp_power = 6, lamp_height = 0.7,
  gives = "", says = "", time = 0, high = 0 }

function Gift.on_spawn(me, state)
  if WORLD.taken(state.world, me) then return me:remove() end
  me.high = me.y
  me.sprite = "gift_" .. me.gives
  me.halo = qge.spawn("", 0, -1.4, { parent = me, z = -0.3, sprite = "halo", sprite_height = 4.4, shine = true, tint = "#ffcf8050", shadow = false })
end

function Gift.on_tick(me)
  me.time = me.time + 1
  me.y = me.high + 0.12 * qge.sin(me.time * 3)
  if me.time % 9 == 0 then qge.sparks { x = me.x, y = me.y + 0.6, count = 1, speed = 0.8, up = 1, gravity = -1, size = 0.08, seconds = 1.2, color = 0xFFE0A0FF } end
end

function Gift.on_touch(me, other, state)
  if other.kind ~= "tallow" or me.fade_ticks > 0 then return end
  WORLD.take(state.world, me)
  if me.gives == "wax" then
    state.full = state.full + 1
    state.hp, other.hp = state.full, state.full
  else
    state[me.gives] = true
  end
  state.says, state.says_left = me.says, 300
  qge.play("gift")
  qge.flash(0xFFE0A038, 30)
  qge.slow(0.3, 24)
  qge.sparks { x = me.x, y = me.y + 0.7, count = 50, speed = 6, up = 1, gravity = 0, size = 0.1, seconds = 1, color = 0xFFD890FF }
  me.fade_ticks = 12
end

return Gift
