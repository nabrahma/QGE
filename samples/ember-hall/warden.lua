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
  figures.go(me, 1.67)
  figures.watch(me, keeper)
end

local function announce(me)
  local sign = me.signs[1] or foe.sign(me, { mark = "disc", mark_radius = my.reach, mark_width = 0.09 })
  sign.x, sign.z = me.x, me.z
  sign.mark_fill = me.time / my.announce
  if me.time == my.announce - 16 then
    sign.mark_glow, sign.mark_width = 1.6, 0.16
    sound("foe_is_sure", me)
  end
  figures.show(me, "announce", me.time)
  figures.heat_warden(me, me.time / my.announce)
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
    qge.sparks { at = me, y = 0.1, count = 12, speed = 5, up = 0.8, gravity = 0, size = 1.2, seconds = 0.8, image = "dust", color = 0x6E7888C0, cover = 1, glow = 0 }
  end
  if me.time <= my.active then
    for _, one in ipairs(qge.hit(me, { distance = my.reach, team = 1 })) do
      if one.hurt then one:hurt(1, me, state) end
    end
  end
  figures.show(me, "attack", me.time)
  figures.heat_warden(me, look.mix(1, 0, me.time / 14))
  if me.time >= my.rest then
    turns.give_back(me)
    foe.begin(me, "walk")
  end
end

function Warden.on_tick(me, state)
  me.time = me.time + 1
  local keeper = qge.find("Keeper")
  if me.doing == "arrive" then foe.rise(me, keeper, my)
  elseif me.doing == "announce" then announce(me)
  elseif me.doing == "strike" then strike(me, state)
  elseif keeper.hp > 0 then walk(me, keeper, state)
  else figures.loop(me, "idle") end
end

function Warden.hurt(me, hit, from, state) foe.hurt(me, hit, from, state, my, false) end

return Warden
