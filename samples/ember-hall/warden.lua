-- A warden: large and heavy. Nothing pushes or stops it. It lifts its shield for a full second and brings it down, all around.
-- What it asks: do you know when to stop hitting?
local feel = require "feel"
local foe = require "foe"
local figures = require "figures"
local look = require "look"
local sound = require "sound"
local turns = require "turns"

local my = feel.warden
local Warden = foe.kind { radius = 0.8, weight = 50 }

function Warden.on_spawn(me, state)
  foe.come(me, my)
  figures.warden(me)
  figures.pose_warden(me, 0, 0, 0)
end

local function walk(me, keeper, state)
  local far = me:distance(keeper)
  local dx, dz = me:way_to(keeper)
  if dx and far > my.near then
    foe.step(me, dx, dz, my.speed)
    me.turn = qge.turn_to(dx, dz)
  else
    me:look_at(keeper)
  end
  if far <= my.near + 0.3 and me.time > my.think and turns.ask(me, "near") and turns.may_begin(state) then
    foe.begin(me, "announce")
    sound("warden_announces", me)
    return
  end
  figures.pose_warden(me, 5, 4 * look.wave(me.steps, 9), 0)
end

local function announce(me)
  local sign = me.signs[1] or foe.sign(me, { mark = "disc", mark_radius = my.reach, mark_width = 0.09 })
  sign.x, sign.z = me.x, me.z
  sign.mark_fill = me.time / my.announce
  if me.time == my.announce - 16 then
    sign.mark_glow, sign.mark_width = 1.6, 0.16
    sound("foe_is_sure", me)
  end
  local up = look.out(me.time / 30)
  figures.pose_warden(me, -14 * up, 0, up, me.time / my.announce)
  if me.time >= my.announce then foe.begin(me, "strike") end
end

local function strike(me, state)
  if me.time == 1 then
    local sign = me.signs[1]
    sign.mark_glow, sign.mark_color, sign.fade_ticks = 2, 0xFF7030E0, 12
    me.signs = {}
    sound("warden_strikes", me)
    qge.shake(0.3, 28)
    qge.spawn("ripple", me.x, me.z, { from = 0.8, to = my.reach + 0.9, life = 18, mark_width = 0.3, mark_color = 0xFF7A38D0 })
    qge.sparks { at = me, y = 0.1, count = 50, speed = 8, up = 3, seconds = 0.6, color = 0xFF7A38FF }
    qge.sparks { at = me, y = 0.1, count = 24, speed = 6, up = 1.5, gravity = 2, size = 0.3, seconds = 0.7, color = 0x6E7888C0, cover = 1, glow = 0 }
  end
  if me.time <= my.active then
    for _, one in ipairs(qge.hit(me, { distance = my.reach, team = 1 })) do
      if one.hurt then one:hurt(1, me, state) end
    end
  end
  local down = look.out(me.time / 4)
  local back = look.mix(0, 1, (me.time - my.rest * 0.65) / (my.rest * 0.35))
  figures.pose_warden(me, look.mix(look.mix(-14, 38, down), 5, back), 0, look.mix(1, look.mix(-0.35, 0, back), down), look.mix(1, 0, me.time / 14))
  if me.time >= my.rest then
    turns.give_back(me)
    foe.begin(me, "walk")
  end
end

function Warden.on_tick(me, state)
  me.time = me.time + 1
  local keeper = qge.find("Keeper")
  if me.doing == "arrive" then
    foe.rise(me, keeper, my)
    figures.pose_warden(me, 0, 0, 0)
  elseif me.doing == "announce" then announce(me)
  elseif me.doing == "strike" then strike(me, state)
  elseif keeper.hp > 0 then walk(me, keeper, state) end
end

function Warden.hurt(me, hit, from, state) foe.hurt(me, hit, from, state, my, false) end

return Warden
