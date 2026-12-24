-- A spitter: keeps away, glows, and shoots three embers in a fan. What it asks: do you close in, or hide behind a pillar?
local feel = require "feel"
local foe = require "foe"
local figures = require "figures"
local look = require "look"
local sound = require "sound"
local turns = require "turns"

local my = feel.spitter
local Spitter = foe.kind { radius = 0.45 }

function Spitter.on_spawn(me, state)
  foe.come(me, my)
  figures.spitter(me)
  figures.pose_spitter(me, 0, 0, 0)
end

local function walk(me, keeper, state)
  local far, sees = me:distance(keeper), me:sees(keeper)
  me:look_at(keeper)
  if sees and far < my.sight and me.time > my.think and turns.ask(me, "far") and turns.may_begin(state) then
    foe.begin(me, "announce")
    sound("spitter_announces", me)
    return
  end
  if far < my.too_near then
    local x, z = qge.direction(me.turn + 180 + 35 * me.side)
    if not foe.step(me, x, z, my.speed) then me.side = -me.side end
  elseif far > my.sight - 1 or not sees then
    local dx, dz = me:way_to(keeper)
    if dx then foe.step(me, dx, dz, my.speed) end
  else
    foe.circle(me, my.stroll, 0)
  end
  figures.pose_spitter(me, 6 + 5 * look.wave(me.steps, 14), 5 * look.wave(me.steps, 7), 0)
end

local function announce(me, keeper)
  if me.time <= my.aim then me:look_at(keeper) end
  if #me.signs == 0 then
    for i = 1, my.shots do foe.sign(me, { mark = "line", mark_radius = my.shown, mark_width = 0.22 }) end
  end
  for i, sign in ipairs(me.signs) do                       -- one line for the way of each ember
    sign.x, sign.z, sign.turn = me.x, me.z, me.turn + (i - (my.shots + 1) / 2) * my.fan
    sign.mark_fill = me.time / my.announce
  end
  local heat = look.mix(0.2, 1, me.time / my.announce)
  figures.pose_spitter(me, look.mix(6, -22, look.out(me.time / 14)), 0, heat)
  if me.time < my.announce then return end
  for i = 1, my.shots do
    local turn = me.turn + (i - (my.shots + 1) / 2) * my.fan
    local x, z = qge.direction(turn)
    qge.spawn("spit", me.x + x * 0.8, me.z + z * 0.8, { turn = turn, vx = x * my.shot_speed, vz = z * my.shot_speed })
  end
  qge.sparks { at = me, turn = me.turn, width = 70, y = 1.1, count = 18, speed = 6, up = 1, color = 0xFF6A28FF }
  sound("spitter_shoots", me)
  foe.drop_signs(me, 8)
  turns.give_back(me)
  foe.begin(me, "rest")
end

local function rest(me)
  local back = me.time / my.rest
  figures.pose_spitter(me, look.mix(40, 6, look.out(back)), 0, look.mix(1, 0, back * 3))
  if me.time >= my.rest then foe.begin(me, "walk") end
end

local function stunned(me)
  local away = 1 - look.out(me.time / me.stun)
  figures.pose_spitter(me, -48 * away, 16 * away * me.side, 0)
  if me.time >= me.stun then foe.begin(me, "walk") end
end

function Spitter.on_tick(me, state)
  me.time = me.time + 1
  local keeper = qge.find("Keeper")
  if me.doing == "arrive" then
    foe.rise(me, keeper, my)
    figures.pose_spitter(me, 0, 0, 0)
  elseif me.doing == "announce" then announce(me, keeper)
  elseif me.doing == "rest" then rest(me)
  elseif me.doing == "hurt" then stunned(me)
  elseif keeper.hp > 0 then walk(me, keeper, state) end
end

function Spitter.hurt(me, hit, from, state)                -- whoever gets near can always stop it: that is the answer to it
  if foe.hurt(me, hit, from, state, my, true) then stunned(me) end
end

return Spitter
