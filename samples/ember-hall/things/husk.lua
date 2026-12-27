-- A husk: somebody who burnt out. It walks up, lifts an arm and strikes in front of it. What it asks: are you moving?
local feel = require "feel"
local foe = require "foe"
local figures = require "figures"
local look = require "look"
local sound = require "sound"
local turns = require "turns"

local my = feel.husk
local Husk = foe.kind { radius = 0.34 }

function Husk.on_spawn(me, state)
  foe.come(me, my)
  figures.husk(me)
  figures.show(me, "rise", 0)
end

local function walk(me, keeper, state)
  local far, sees = me:distance(keeper), me:sees(keeper)
  if me.turn_of == "" and far < my.ring + 1.5 and me.time > my.think and sees then turns.ask(me, "near") end
  local mine = me.turn_of ~= ""
  if mine and me.time > my.patience then
    turns.give_back(me)
    foe.begin(me, "walk")
    mine = false
  end
  me:look_at(keeper)
  local crowd = mine and me.time < my.around and far < my.ring + 0.5 and turns.crowded(me, keeper, my.apart) or 0
  if crowd ~= 0 then                                       -- somebody strikes from there already: around him, to another side
    me.side = crowd
    foe.circle(me, my.speed, 0)
  elseif mine and far <= my.near + 0.2 and sees then
    if turns.may_begin(state) then
      foe.begin(me, "announce")
      sound("husk_announces", me)
      return
    end
  elseif mine or far > my.ring + 0.6 or not sees then      -- comes. Those who wait stop at the ring
    local dx, dz = me:way_to(keeper)
    if dx then
      foe.step(me, dx, dz, my.speed)
      me.turn = qge.turn_to(dx, dz)
    end
  else
    foe.circle(me, my.stroll, far < my.ring - 0.6 and 0.8 or 0)
  end
  figures.go(me, 3.2)
  figures.watch(me, keeper)
end

local function announce(me, keeper)
  if me.time <= my.aim then me:look_at(keeper) end
  local sign = me.signs[1] or foe.sign(me, { mark = "arc", mark_radius = my.reach, mark_open = my.wide, mark_width = 0.07 })
  sign.x, sign.z, sign.turn = me.x, me.z, me.turn
  sign.mark_fill = me.time / my.announce
  if me.time == my.announce - my.sure + 1 then             -- from now on only a heavy hit stops it, and one can see it
    sign.mark_glow, sign.mark_width = 1.6, 0.13
    qge.sparks { at = me, y = 1.8, count = 12, speed = 3, up = 1, size = 0.06, color = 0xFF7A30FF }
    sound("foe_is_sure", me)
  end
  figures.show(me, "announce", me.time)
  figures.heat_husk(me, look.mix(0.3, 1, me.time / my.announce))
  if me.time >= my.announce then foe.begin(me, "strike") end
end

local function strike(me, state)
  local sign = me.signs[1]
  if me.time == 1 then
    sound("husk_strikes", me)
    sign.mark_glow, sign.mark_color, sign.fade_ticks = 2, 0xFF7030E0, 9
    local x, z = qge.direction(me.turn)
    qge.sparks { x = me.x + x * 1.3, z = me.z + z * 1.3, y = 0.4, turn = me.turn, width = 110, count = 16, speed = 5, up = 2, color = 0xFF6A28FF }
  end
  if me.time <= my.active then                             -- it strikes what lay in the light, not where it flies to
    for _, one in ipairs(qge.hit(me, { x = sign.x, z = sign.z, turn = sign.turn, distance = my.reach, width = my.wide, team = 1 })) do
      if one.hurt then one:hurt(1, me, state) end
    end
  end
  if me.time <= 5 then
    local x, z = qge.direction(me.turn)
    me:move(x * my.lunge / 5, z * my.lunge / 5)
  end
  figures.show(me, "attack", me.time)
  figures.heat_husk(me, look.mix(1, 0, me.time / 10))
  if me.time >= my.rest then
    me.signs = {}
    turns.give_back(me)
    foe.begin(me, "walk")
  end
end

local function stunned(me)
  figures.show(me, "hurt", me.time, 24 / me.stun)
  figures.heat_husk(me, 0)
  if me.time >= me.stun then foe.begin(me, "walk") end
end

function Husk.on_tick(me, state)
  me.time = me.time + 1
  local keeper = qge.find("Keeper")
  if me.doing == "arrive" then
    foe.rise(me, keeper, my)
    figures.show(me, "rise", me.time)
  elseif me.doing == "announce" then announce(me, keeper)
  elseif me.doing == "strike" then strike(me, state)
  elseif me.doing == "hurt" then stunned(me)
  elseif keeper.hp <= 0 then figures.loop(me, "idle")
  else walk(me, keeper, state) end
end

-- In the last ticks before its blow, and in the blow, a light hit hurts it, but the blow comes all the same.
function Husk.hurt(me, hit, from, state)
  local sure = me.doing == "strike" and me.time <= my.active or me.doing == "announce" and me.time > my.announce - my.sure
  if foe.hurt(me, hit, from, state, my, hit.heavy or not sure) then stunned(me) end
end

return Husk
