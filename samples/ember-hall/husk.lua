-- A husk: somebody who burnt out. It walks up, lifts an arm and strikes in front of it. What it asks: are you moving?
local feel = require "feel"
local moment = require "moment"
local look = require "look"
local sound = require "sound"
local turns = require "turns"
local waves = require "waves"

local my = feel.husk
local Husk = {
  radius = 0.34, solid = true, team = 2, drag = 15,
  doing = "arrive", time = 0,                              -- what it does, and for how many ticks
  turn_of = "",                                            -- whether it may strike, see turns.lua
  swing = 0,                                               -- the last hit of the keeper that hurt it
  stun = 0,                                                -- ticks that the last hit stops it
  side = 1, steps = 0,
}

function Husk.on_spawn(me, state)
  me.hp = my.life
  me.side = qge.random(2) * 2 - 3
  me.steps = qge.random(60)                                -- they do not limp in step
  look.husk(me)
  look.pose_husk(me, 60, 0, 170, 0)
  me.y = -1.7
  sound("husk_rises", me)
end

-- The light on the ground goes with whoever wanted to strike.
local function drop_sign(me)
  if me.sign and not me.sign.gone then me.sign.fade_ticks = 6 end
  me.sign = nil
end

local function begin(me, doing) me.doing, me.time = doing, 0 end

local function arrive(me, keeper)
  local up = look.out(me.time / my.arrive)
  me.y = look.mix(-1.7, 0, up)
  look.pose_husk(me, look.mix(60, 24, up), 0, 170, 0)
  if me.time % 5 == 1 then
    qge.sparks { at = me, y = 0.05, count = 6, speed = 1.6, up = 1.8, gravity = 4, size = 0.16, seconds = 0.5, color = 0x6E7888C0, cover = 1, glow = 0 }
  end
  me:look_at(keeper)
  if me.time >= my.arrive then me.y = 0 begin(me, "walk") end
end

local function step(me, dx, dz, speed)
  me:move(dx * speed / 60, dz * speed / 60)
  me.steps = me.steps + speed / my.speed
end

local function walk(me, keeper, state)
  local far = me:distance(keeper)
  local sees = me:sees(keeper)
  if me.turn_of == "" and far < my.ring + 1.5 and me.time > my.think and sees then turns.ask(me, "near") end
  local mine = me.turn_of ~= ""
  if mine and me.time > my.patience then turns.give_back(me) begin(me, "walk") mine = false end
  me:look_at(keeper)
  if mine and far <= my.near + 0.2 and sees then
    if turns.may_begin(state) then
      begin(me, "announce")
      sound("husk_announces", me)
      return
    end
  elseif mine or far > my.ring + 0.6 or not sees then      -- comes. Those who wait stop at the ring
    local dx, dz = me:way_to(keeper)
    if dx then
      step(me, dx, dz, my.speed)
      me.turn = qge.turn_to(dx, dz)
    end
  else                                                     -- waits: around him, and a little back when he comes near
    local x, z = qge.direction(me.turn + 90 * me.side)
    local bx, bz = qge.direction(me.turn)
    local back = far < my.ring - 0.6 and -0.8 or 0
    local free = me:move((x + bx * back) * my.stroll / 60, (z + bz * back) * my.stroll / 60)
    me.steps = me.steps + 0.6
    if not free then me.side = -me.side end
  end
  look.pose_husk(me, 27 + 4 * qge.sin(me.steps * 14), 9 * qge.sin(me.steps * 7), 160 + 14 * qge.sin(me.steps * 7), 0)
end

local function announce(me, keeper)
  if me.time <= my.aim then me:look_at(keeper) end
  if me.time == 1 then
    me.sign = qge.spawn("", me.x, me.z, { mark = "arc", mark_radius = my.reach, mark_open = my.wide, mark_width = 0.07,
      mark_color = 0xFF4A18A0, mark_glow = 0.7, mark_fill = 0 })
  end
  me.sign.x, me.sign.z, me.sign.turn = me.x, me.z, me.turn
  me.sign.mark_fill = me.time / my.announce
  if me.time == my.announce - my.sure + 1 then             -- from now on only a heavy hit stops it, and one can see it
    me.sign.mark_glow, me.sign.mark_width = 1.6, 0.13
    qge.sparks { at = me.claw, y = 0, count = 12, speed = 3, up = 1, size = 0.06, color = 0xFF7A30FF }
    sound("husk_is_sure", me)
  end
  local up = look.out(me.time / 12)
  local heat = look.mix(0.3, 1, me.time / my.announce)
  look.pose_husk(me, look.mix(27, -16, up), 0, look.mix(160, -28, up), heat)
  if me.time >= my.announce then begin(me, "strike") end
end

local function strike(me, state)
  if me.time == 1 then
    sound("husk_strikes", me)
    me.sign.mark_glow, me.sign.mark_color = 2, 0xFF7030E0
    me.sign.fade_ticks = 9
    local x, z = qge.direction(me.turn)
    qge.sparks { x = me.x + x * 1.3, z = me.z + z * 1.3, y = 0.4, turn = me.turn, width = 110, count = 16, speed = 5, up = 2, color = 0xFF6A28FF }
  end
  if me.time <= my.active then                             -- it strikes what lay in the light, not where it flies to
    for _, one in ipairs(qge.hit(me, { x = me.sign.x, z = me.sign.z, turn = me.sign.turn, distance = my.reach, width = my.wide, team = 1 })) do
      if one.hurt then one:hurt(1, me, state) end
    end
  end
  if me.time <= 5 then
    local x, z = qge.direction(me.turn)
    me:move(x * my.lunge / 5, z * my.lunge / 5)
  end
  local down = look.out(me.time / 4)
  local back = look.mix(0, 1, (me.time - my.rest * 0.6) / (my.rest * 0.4))
  look.pose_husk(me, look.mix(look.mix(-16, 58, down), 27, back), 0, look.mix(look.mix(-28, 112, down), 160, back), look.mix(1, 0, me.time / 10))
  if me.time >= my.rest then
    me.sign = nil
    turns.give_back(me)
    begin(me, "walk")
  end
end

local function stunned(me)
  local away = 1 - look.out(me.time / me.stun)
  look.pose_husk(me, 27 - 62 * away, 14 * away * me.side, 160 - 90 * away, 0)
  if me.time >= me.stun then begin(me, "walk") end
end

function Husk.on_tick(me, state)
  me.time = me.time + 1
  local keeper = qge.find("Keeper")
  if keeper.hp <= 0 and me.doing == "walk" then
    look.pose_husk(me, 30, 0, 168, 0)
    return
  end
  if me.doing == "arrive" then arrive(me, keeper)
  elseif me.doing == "announce" then announce(me, keeper)
  elseif me.doing == "strike" then strike(me, state)
  elseif me.doing == "hurt" then stunned(me)
  else walk(me, keeper, state) end
end

-- Whoever hits it calls this with one of feel.hits.
function Husk.hurt(me, hit, from, state)
  me.hp = me.hp - hit.damage
  local sure = me.doing == "strike" and me.time <= my.active or me.doing == "announce" and me.time > my.announce - my.sure
  sure = sure and me.hp > 0 and not hit.heavy              -- it is hurt, but its blow comes all the same
  if not sure then
    drop_sign(me)
    turns.give_back(me)
    me:look_at(from)                                       -- it falls back, so it looks at him
  end
  me.y = 0
  me.vx, me.vz = qge.direction(from.turn)
  me.vx, me.vz = me.vx * hit.push * me.drag, me.vz * hit.push * me.drag
  look.flash_husk(me, 4)
  moment.kick(state, from.turn, hit.shake)
  sound(hit.heavy and "hit_heavy" or "hit_light", me)
  qge.sparks { at = me, y = 0.9, turn = from.turn, width = hit.heavy and 150 or 80, count = hit.heavy and 34 or 14,
    speed = hit.heavy and 9 or 7, up = 2, seconds = 0.35 }
  if me.hp > 0 then
    moment.stop(state, hit.stop)
    if sure then return end
    me.stun = hit.stun
    begin(me, "hurt")
    stunned(me)
    return
  end
  if waves.last(state) then moment.last(state) else moment.stop(state, math.max(hit.stop, my.fall_stop)) end
  sound("husk_falls", me)
  look.fall_apart(me, from.turn, hit.heavy and 9 or 5)
  me:remove()
end

return Husk
