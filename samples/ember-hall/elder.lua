-- The oldest warden, in the last room. It brings its shield down when he is near and runs at him when he is far. When half of its
-- life is gone it breaks open, calls husks, and from then on every blow sends a ring over the ground. Whoever dashes through the
-- ring is not hurt. It asks everything that was asked before, all at once.
local feel = require "feel"
local foe = require "foe"
local figures = require "figures"
local look = require "look"
local moment = require "moment"
local sound = require "sound"
local turns = require "turns"
local waves = require "waves"

local my = feel.elder
local Elder = foe.kind {
  radius = 0.8, weight = 80, scale = { 1.45, 1.45, 1.45 },
  broken = false,                                          -- half of its life is gone
  calm = 0,                                                -- ticks until it may call again
}

function Elder.on_spawn(me, state)
  foe.come(me, my)
  figures.warden(me)
  figures.pose_warden(me, 0, 0, 0)
  me.trunk.tint, me.shield.tint = "#8a7f90", "#6d6472"     -- an older stone than that of the others
end

-- Once it is broken, the stone never stops glowing.
local function pose(me, lean, side, lift, heat)
  figures.pose_warden(me, lean, side, lift, math.max(heat or 0, me.broken and 0.45 or 0))
end

local function hurt_near(me, distance, state)
  for _, one in ipairs(qge.hit(me, { distance = distance, team = 1 })) do
    if one.hurt then one:hurt(1, me, state) end
  end
end

local function begin(me, doing, name)
  foe.begin(me, doing)
  sound(name, me)
end

local function walk(me, keeper, state)
  local far = me:distance(keeper)
  if me.broken and me.calm <= 0 and #qge.things("husk") == 0 then return begin(me, "call", "elder_calls") end
  local dx, dz = me:way_to(keeper)
  if dx and far > my.near then foe.step(me, dx, dz, me.broken and my.angry or my.speed) end
  if far > my.near and dx then me.turn = qge.turn_to(dx, dz) else me:look_at(keeper) end
  pose(me, 5, 4 * qge.sin(me.steps * 9), 0)
  if me.time < my.think or not turns.ask(me, "near") then return end
  if far <= my.near + 0.3 then
    if turns.may_begin(state) then begin(me, "announce", "warden_announces") end
  elseif far > my.far and me:sees(keeper) then
    if turns.may_begin(state) then begin(me, "aim", "warden_announces") end
  end
end

-- ---- the shield comes down ----
local function announce(me)
  local whole = me.broken and my.quick or my.announce
  local sign = me.signs[1] or foe.sign(me, { mark = "disc", mark_radius = my.reach, mark_width = 0.1 })
  sign.x, sign.z, sign.mark_fill = me.x, me.z, me.time / whole
  local up = look.out(me.time / 30)
  pose(me, -14 * up, 0, up, me.time / whole)
  if me.time >= whole then foe.begin(me, "strike") end
end

local function strike(me, state)
  if me.time == 1 then
    me.signs[1].mark_glow, me.signs[1].mark_color = 2, 0xFF7030E0
    foe.drop_signs(me, 12)
    sound("warden_strikes", me)
    qge.shake(0.38, 32)
    qge.sparks { at = me, y = 0.1, count = 60, speed = 10, up = 3, seconds = 0.6, color = 0xFF7A38FF }
    if me.broken then qge.spawn("ring", me.x, me.z, { mark_radius = my.reach }) end
  end
  if me.time <= my.active then hurt_near(me, my.reach, state) end
  local down, back = look.out(me.time / 4), look.mix(0, 1, (me.time - my.rest * 0.65) / (my.rest * 0.35))
  pose(me, look.mix(look.mix(-14, 38, down), 5, back), 0, look.mix(1, look.mix(-0.35, 0, back), down), 1 - me.time / 14)
  if me.time >= my.rest then
    turns.give_back(me)
    foe.begin(me, "walk")
  end
end

-- ---- it runs at him ----
local function aim(me, keeper)
  if me.time <= my.aim then me:look_at(keeper) end
  local sign = me.signs[1] or foe.sign(me, { mark = "line", mark_radius = my.run_way, mark_width = 2.4 })
  sign.x, sign.z, sign.turn, sign.mark_fill = me.x, me.z, me.turn, me.time / my.announce_run
  pose(me, look.mix(5, -20, look.out(me.time / 20)), 0, 0, me.time / my.announce_run)
  if me.time >= my.announce_run then begin(me, "run", "elder_runs") end
end

local function run(me, state)
  local x, z = qge.direction(me.turn)
  local free = me:move(x * my.run / 60, z * my.run / 60)
  hurt_near(me, 1.7, state)
  qge.sparks { at = me, y = 0.1, count = 5, speed = 2, up = 1.4, gravity = 2, size = 0.28, seconds = 0.6, color = 0x6E7888C0, cover = 1, glow = 0 }
  pose(me, 32, 0, 0, 1)
  local wall = qge.ray(me.x, me.z, me.x + x * 1.8, me.z + z * 1.8, { walls = true })
  if me.time * my.run / 60 < my.run_way and (free or not wall) then return end
  foe.drop_signs(me, 8)
  if wall then                                             -- it ran against stone, and that costs it some time
    qge.shake(0.3, 24)
    sound("warden_strikes", me)
    qge.sparks { at = me, y = 1, count = 40, speed = 6, up = 4, size = 0.2, seconds = 0.8, color = 0x9AA8B8FF, cover = 1, glow = 0 }
  end
  me.stun = wall and my.dazed or my.think
  begin(me, "dazed", "ember_lands")
end

local function dazed(me)
  pose(me, 24 + 4 * qge.sin(me.time * 12), 8 * qge.sin(me.time * 7), -0.2)
  if me.time >= me.stun then
    turns.give_back(me)
    foe.begin(me, "walk")
  end
end

-- ---- it breaks open and calls ----
local function call(me, state)
  pose(me, -20 * look.out(me.time / 15), 3 * qge.sin(me.time * 40), look.out(me.time / 15), 1)
  if me.time % 12 == 1 then qge.spawn("ripple", me.x, me.z, { from = 1, to = 6, life = 26, mark_width = 0.25, mark_color = 0xFF7A3890 }) end
  if me.time == 1 then qge.shake(0.2, 60) end
  if me.time >= 20 and me.time % 14 == 6 and #qge.things("husk") < my.calls then waves.come(state, "husk") end
  if me.time >= my.call then
    me.calm = my.calm
    foe.begin(me, "walk")
  end
end

function Elder.on_tick(me, state)
  me.time, me.calm = me.time + 1, me.calm - 1
  local keeper = qge.find("Keeper")
  if me.doing == "arrive" then
    foe.rise(me, keeper, my)
    pose(me, 0, 0, 0)
  elseif me.doing == "announce" then announce(me)
  elseif me.doing == "strike" then strike(me, state)
  elseif me.doing == "aim" then aim(me, keeper)
  elseif me.doing == "run" then run(me, state)
  elseif me.doing == "dazed" then dazed(me)
  elseif me.doing == "call" then call(me, state)
  elseif keeper.hp > 0 then walk(me, keeper, state) end
end

function Elder.hurt(me, hit, from, state)
  if me.hp <= hit.damage then                              -- with it, everybody whom it called falls apart
    for _, husk in ipairs(qge.things("husk")) do
      look.fall_apart(husk, qge.turn_to(husk.x - me.x, husk.z - me.z), 4, feel.husk.pieces)
      husk:remove()
    end
  end
  foe.hurt(me, hit, from, state, my, false)
  if me.gone or me.broken or me.hp > my.life / 2 then return end
  me.broken = true
  foe.drop_signs(me, 6)
  turns.give_back(me)
  moment.stop(state, 10)
  moment.slow(state, 20)
  begin(me, "call", "elder_calls")
end

return Elder
