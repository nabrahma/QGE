-- An ember in the air: the keeper's own, and the ones that a spitter spits. It flies straight on until it meets somebody of the
-- other side, or a wall. Both are the same file, for they differ only in their numbers.
local boons = require "boons"
local feel = require "feel"
local sound = require "sound"

local Ember = {
  model = "coal", tint = "#ffa600", glow = 1.8, shadow = false, scale = { 0.34, 0.34, 0.34 },
  shape = "circle", radius = 0.6, sensor = true, flies = true,                       -- the radius grows with the scale
  lamp = "#ffa04c", lamp_range = 4, lamp_power = 4, lamp_height = 0,
  trail = "#ff9a30", trail_seconds = 0.22, trail_width = 0.3, trail_glow = 2.2,
  left = 90,                                               -- ticks until it burns out
}

local function burst(me, state)
  local wide = me.team == 1 and boons.sum(state, "burst") or 0
  if wide > 0 then
    qge.spawn("ripple", me.x, me.z, { to = wide, life = 12, mark_width = 0.25 })
    qge.sparks { at = me, y = 0, count = 40, speed = 7, up = 3 }
    for _, foe in ipairs(qge.hit(me, { distance = wide, team = 2 })) do
      if not foe.gone and foe.hurt then
        me:look_at(foe)
        foe:hurt(feel.wild, me, state)
      end
    end
  end
  qge.sparks { at = me, y = 0, count = 14, speed = 5, up = 3, color = me.tint, trail = 0.08, into = { count = 3, speed = 1.6, up = 1.4, lands = true } }
  me:remove()
end

function Ember.on_spawn(me, state) me.y = 0.75 end

function Ember.on_tick(me, state)
  me.left = me.left - 1
  if me.left % 2 == 0 then
    qge.sparks { at = me, y = 0, count = 1, speed = 0.5, up = 0.6, gravity = -1, size = 0.12, seconds = 0.35, color = me.tint }
  end
  if me.left <= 0 then burst(me, state) end
end

-- It passes through whoever is dashing: he is not to be hurt, and it would be a pity to stop it.
function Ember.on_touch(me, other, state)
  if other.doing == "dash" then return end
  if other.hurt then
    if me.team == 1 then other:hurt(feel.ember, me, state) else other:hurt(1, me, state) end
  else
    sound("ember_lands", me)
  end
  burst(me, state)
end

-- A kind of its own for each side, with other numbers.
return function(more)
  local kind = {}
  for name, value in pairs(Ember) do kind[name] = value end
  for name, value in pairs(more) do kind[name] = value end
  return kind
end
