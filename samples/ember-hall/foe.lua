-- What all foes have in common: they rise from the ash, they are hurt, and they fall apart. What makes each of them another
-- question stands in its own file.
local feel = require "feel"
local figures = require "figures"
local moment = require "moment"
local look = require "look"
local peace = require "peace"
local sound = require "sound"
local turns = require "turns"
local waves = require "waves"

local foe = {}

-- What the table of every foe begins with. `more` is what is different.
function foe.kind(more)
  local kind = {
    solid = true, team = 2, drag = 15,
    doing = "arrive", time = 0,                            -- what it does, and for how many ticks
    turn_of = "",                                          -- whether it may strike, see turns.lua
    swing = 0,                                             -- the last hit of the keeper that hurt it
    stun = 0,                                              -- ticks that the last hit stops it
    side = 1, fast = 0,                                    -- where it goes around him, and its speed in this tick
    burnt = 0,                                             -- until then no other flame hurts it
  }
  for name, value in pairs(more) do kind[name] = value end
  return kind
end

function foe.begin(me, doing)
  me.doing, me.time = doing, 0
  figures.watch(me, nil)
end

function foe.come(me, my)
  me.hp, me.signs = my.life, {}
  me.side = qge.random(2) * 2 - 3
  me.phase = qge.random(60)                                -- they do not limp in step
  me.y = -my.tall
  sound("foe_rises", me)
end

-- Rises out of the floor.
function foe.rise(me, keeper, my)
  me.y = look.mix(-my.tall, 0, look.out(me.time / my.arrive))
  if me.time % 5 == 1 then
    qge.sparks { at = me, y = 0.05, count = 2, speed = 1.2 + me.radius, up = 0.6, gravity = 0, size = 0.7, seconds = 0.5,
      image = "dust", color = 0x6E7888C0, cover = 1 }
  end
  me:look_at(keeper)
  if me.time >= my.arrive then
    me.y = 0
    foe.begin(me, "walk")
  end
end

function foe.step(me, dx, dz, speed)
  me.fast = speed
  return me:move(dx * speed / 60, dz * speed / 60)
end

-- Walks around him, and a little away from him when `back` is more than 0.
function foe.circle(me, speed, back)
  local x, z = qge.direction(me.turn + 90 * me.side)
  local bx, bz = qge.direction(me.turn)
  if not foe.step(me, x - bx * back, z - bz * back, speed) then me.side = -me.side end
end

-- A light on the ground that says where it will strike. It goes when the blow is over or somebody stops it. It is a kind of its
-- own, so that peace.lua finds all of them.
foe.SIGN = { shape = "none", mark_color = 0xFF4A1868, mark_glow = 0.7 }

function foe.sign(me, fields)
  local sign = qge.spawn("sign", me.x, me.z, fields)
  me.signs[#me.signs + 1] = sign
  return sign
end

function foe.drop_signs(me, ticks)
  for _, sign in ipairs(me.signs) do
    if not sign.gone then sign.fade_ticks = ticks end
  end
  me.signs = {}
end

-- It falls apart, and what it had announced will not come.
function foe.fall(me, turn, speed, my)
  foe.drop_signs(me, 6)
  look.fall_apart(me, turn, speed, my.pieces)
  me:remove()
end

-- Whoever hits it calls foe:hurt with one of feel.hits, and that is this. True when it was stopped in what it did.
function foe.hurt(me, hit, from, state, my, stops)
  me.hp = me.hp - hit.damage
  me.y = 0
  me.body.flash_ticks = my.flash or 4
  moment.kick(state, from.turn, hit.shake)
  sound(my.made_of, me)
  if hit.heavy then sound("hit_heavy", me) end
  qge.sparks { at = me, y = 0.9, turn = from.turn, width = hit.heavy and 150 or 80, count = hit.heavy and 34 or 14,
    speed = hit.heavy and 9 or 7, up = 2, seconds = 0.35 }
  if me.hp <= 0 then
    state.fell_x, state.fell_z = me.x, me.z                -- from here the last spark flies to the lamp
    sound("foe_falls", me)
    foe.fall(me, from.turn, hit.heavy and 9 or 5, my)
    if waves.over(state) then
      moment.last(state)
      peace(state)
    else
      moment.stop(state, math.max(hit.stop, my.fall_stop))
    end
    return false
  end
  local x, z = qge.direction(from.turn)
  me.vx, me.vz = x * hit.push * my.light * me.drag, z * hit.push * my.light * me.drag
  moment.stop(state, hit.stop)
  if not stops then
    figures.flinch(me)                                     -- one sees that it was hit, and that it goes on all the same
    return false
  end
  foe.drop_signs(me, 6)
  turns.give_back(me)
  me:look_at(from)                                         -- it falls back, so it looks at him
  me.stun = hit.stun
  foe.begin(me, "hurt")
  return true
end

return foe
