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
  figures.pose_husk(me, 60, 0, 170, 0)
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
  figures.pose_husk(me, 27 + 4 * look.wave(me.steps, 14), 9 * look.wave(me.steps, 7), 160 + 14 * look.wave(me.steps, 7), 0)
end

local function announce(me, keeper)
  if me.time <= my.aim then me:look_at(keeper) end
  local sign = me.signs[1] or foe.sign(me, { mark = "arc", mark_radius = my.reach, mark_open = my.wide, mark_width = 0.07 })
  sign.x, sign.z, sign.turn = me.x, me.z, me.turn
  sign.mark_fill = me.time / my.announce
  if me.time == my.announce - my.sure + 1 then             -- from now on only a heavy hit stops it, and one can see it
    sign.mark_glow, sign.mark_width = 1.6, 0.13
    qge.sparks { at = me.claw, y = 0, count = 12, speed = 3, up = 1, size = 0.06, color = 0xFF7A30FF }
    sound("foe_is_sure", me)
  end
  local up = look.out(me.time / 12)
  figures.pose_husk(me, look.mix(27, -16, up), 0, look.mix(160, -28, up), look.mix(0.3, 1, me.time / my.announce))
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
  local down = look.out(me.time / 4)
  local back = look.mix(0, 1, (me.time - my.rest * 0.6) / (my.rest * 0.4))
  figures.pose_husk(me, look.mix(look.mix(-16, 58, down), 27, back), 0, look.mix(look.mix(-28, 112, down), 160, back), look.mix(1, 0, me.time / 10))
  if me.time >= my.rest then
    me.signs = {}
    turns.give_back(me)
    foe.begin(me, "walk")
  end
end

local function stunned(me)
  local away = 1 - look.out(me.time / me.stun)
  figures.pose_husk(me, 27 - 62 * away, 14 * away * me.side, 160 - 90 * away, 0)
  if me.time >= me.stun then foe.begin(me, "walk") end
end

function Husk.on_tick(me, state)
  me.time = me.time + 1
  local keeper = qge.find("Keeper")
  if me.doing == "arrive" then figures.pose_husk(me, look.mix(60, 24, foe.rise(me, keeper, my)), 0, 170, 0)
  elseif me.doing == "announce" then announce(me, keeper)
  elseif me.doing == "strike" then strike(me, state)
  elseif me.doing == "hurt" then stunned(me)
  elseif keeper.hp <= 0 then figures.pose_husk(me, 30, 0, 168, 0)
  else walk(me, keeper, state) end
end

-- In the last ticks before its blow, and in the blow, a light hit hurts it, but the blow comes all the same.
function Husk.hurt(me, hit, from, state)
  local sure = me.doing == "strike" and me.time <= my.active or me.doing == "announce" and me.time > my.announce - my.sure
  if foe.hurt(me, hit, from, state, my, hit.heavy or not sure) then stunned(me) end
end

return Husk
