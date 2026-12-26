-- The keeper of the lamps: runs, dashes and has three hits in a row. All his numbers stand in feel.lua.
local boons = require "boons"
local feel = require "feel"
local figures = require "figures"
local leap = require "leap"
local moment = require "moment"
local look = require "look"
local sound = require "sound"
local strike = require "strike"

local Keeper = {
  radius = 0.36, solid = true, weight = 6, drag = 10,
  team = 1,                                                -- foes are team 2
  doing = "walk", time = 0,                                -- what he does, and for how many ticks
  wish = "", wish_left = 0,                                -- what was pressed, and how long it still counts
  takes = false,                                           -- whether E was pressed just now
  leap = 0,                                                -- how far this dash goes
  row = 0, open = 0,                                       -- the last hit of the row, and how long the row can go on
  tired = 0, safe = 0,                                     -- ticks until he can dash, and until he can be hurt
  life = 0, hp = 0,                                        -- how many candles he has, and how many of them burn
  most = 0, embers = 0, warm = 0,                          -- the same for embers, and hits since the last one came back
  swing = 0,                                               -- counts his hits, so that one hit hurts nobody twice
  reel = 0,                                                -- ticks that he still leans back from a wound
}

function Keeper.on_spawn(me, state)
  me.most, me.life = boons.embers(state), boons.life(state)
  me.hp, me.embers = state.hp, state.embers                -- as he left the room before
  figures.body(me, "keeper", { name = "Figure" })               -- the tests ask what one sees of him
  me.fire = look.part(me.body, "coal", { 0.24, 0.3, 0.24 }, "#ffa600", { joint = "lamp", glow = 1.8, shadow = false,
    lamp = "#ffa04c", lamp_range = 10, lamp_power = 6, lamp_height = 0.35, trail = "#ffa850b0", trail_seconds = 0.12, trail_width = 0.16, lamp_flicker = 0.15, lamp_shadow = 1, lamp_gap = 0.45 })
end

-- The big lamp burns, or he took a boon.
function Keeper.warm_up(me, state, boon)
  me.embers = me.embers + (boon.embers or 0)
  me.most, me.life = boons.embers(state), boons.life(state)
  me.hp = boon.life and me.life or math.min(me.life, me.hp + (boon.heals or 0))
end

local function begin(me, doing) me.doing, me.time = doing, 0 end

-- ---- running ----
local function walk(me, input)
  local moving = input.move_x ~= 0 or input.move_z ~= 0
  if moving then
    me:move(input.move_x * feel.keeper.speed / 60, input.move_z * feel.keeper.speed / 60)
    me:look_at(me.x + input.move_x, me.z + input.move_z)
    if me.body.clip == "run" and (me.body:clip_at(0) or me.body:clip_at(14 / 60)) then     -- a foot comes down
      sound("step", me)
      qge.sparks { at = me, y = 0.08, count = 1, speed = 0.6, up = 0.4, gravity = 0, size = 0.45, seconds = 0.4, image = "dust", color = 0x8C96A890, cover = 1, glow = 0 }
    end
  end
  if me.reel > 0 and not moving then figures.show(me, "hurt", 11 - me.reel)
  elseif moving then figures.loop(me, "run")               -- wounded or not: his legs go on, see Keeper.hurt
  else figures.loop(me, "idle") end
end

-- ---- the dash ----
local function dash(me, state)
  local n = feel.keeper.dash
  if me.time <= n then
    local x, z = qge.direction(me.turn)
    local way = me.leap / n * (1.6 - 1.2 * (me.time - 1) / (n - 1))                  -- fast at first. All of it together is me.leap
    me:move(x * way, z * way)
  else                                                     -- he slid along a wall and is over a pit
    local x, z = leap.out(me)
    if x then me:move(x * 0.25, z * 0.25) end
  end
  if me.time % 2 == 0 and boons.sum(state, "trail") > 0 then qge.spawn("fire", me.x, me.z, { turn = me.turn }) end
  figures.show(me, "dash", me.time)                        -- the lamp streams behind him
  if me.time % 3 == 1 then look.shade(me) end
  if me.time >= n and (not leap.out(me) or me.time > 2 * n) then
    begin(me, "walk")
    me.tired, me.safe = feel.keeper.dash_rest + boons.sum(state, "dash_rest"), math.max(me.safe, feel.keeper.dash_safe)
  end
end

-- ---- a thrown ember ----
local function throw(me)
  local ember = feel.ember
  if me.time == ember.windup + 1 then
    local x, z = qge.direction(me.turn)
    qge.spawn("ember", me.x + x * 0.7, me.z + z * 0.7, { turn = me.turn, vx = x * ember.speed, vz = z * ember.speed })
    me.embers = me.embers - 1
    sound("throw", me)
    qge.sparks { at = me, turn = me.turn, width = 50, count = 10, speed = 5, up = 1 }
  end
  figures.show(me, "throw", me.time)                       -- he flings it off the staff
  if me.time >= ember.windup + ember.recover then begin(me, "walk") end
end

-- ---- what the player wants ----

-- A press is a wish. It is remembered for a moment and comes true as soon as it can, or he would seem deaf. Everything in the
-- room hears the keys through him, for only he knows which of them were pressed during the pause.
local function remember(me, input, state)
  me.takes = false
  if state.deaf then
    state.deaf = false
    return
  end
  me.wish_left = me.wish_left - 1
  if me.wish_left < 0 then me.wish = "" end
  me.takes = input:pressed("use")
  if input:pressed("attack") then me.wish, me.wish_left = "attack", feel.keeper.early end
  if input:pressed("special") and me.embers > 0 then me.wish, me.wish_left = "throw", feel.keeper.early end
  if input:pressed("dash") then me.wish, me.wish_left = "dash", feel.keeper.early end
  if me.wish == "" and input:down("attack") then me.wish, me.wish_left = "attack", 0 end       -- holding it goes on hitting
end

-- Whether he may leave what he does for this. A dash saves him from everything but the moment in which the heavy hit comes down.
local function may(me, wish)
  if me.doing == "walk" then return wish ~= "dash" or me.tired <= 0 end
  if me.doing == "throw" then return wish == "dash" and me.tired <= 0 end
  if me.doing ~= "hit" then return false end
  local hit = feel.hits[me.row]
  local swung = me.time - hit.windup
  if wish == "dash" then return me.tired <= 0 and not (hit.heavy and swung >= 1 and swung <= hit.active) end
  return wish == "walk" and swung > hit.active + hit.loose
end

-- The foe that his head turns to.
local function danger(me)
  local near, least
  for _, one in ipairs(qge.hit(me, { distance = 7, team = 2 })) do
    local far = me:distance(one)
    if not near or far < least then near, least = one, far end
  end
  return near
end

function Keeper.on_tick(me, state, input)
  me.time, me.tired, me.safe, me.open = me.time + 1, me.tired - 1, me.safe - 1, me.open - 1
  me.reel = math.max(0, me.reel - 1)
  if me.hp <= 0 then
    figures.show(me, "die", me.time)
    me.fire.glow, me.fire.lamp_power = look.mix(2, 0.2, me.time / 70), look.mix(6, 0.6, me.time / 70)
    return
  end
  remember(me, input, state)
  figures.watch(me, me.doing == "walk" and danger(me) or nil)
  local moving = input.move_x ~= 0 or input.move_z ~= 0
  if me.wish == "dash" and may(me, "dash") then
    if moving then me:look_at(me.x + input.move_x, me.z + input.move_z) end
    if me.doing == "hit" then me.open = feel.keeper.dash + feel.keeper.open end      -- a dash does not end the row
    begin(me, "dash")
    me.body:clip_stop()
    me.time, me.wish = 1, ""
    me.leap = leap.way(me, feel.keeper.dash_way + boons.sum(state, "dash_way"))
    sound("dash", me)
    qge.sparks { at = me, y = 0.1, turn = me.turn + 180, width = 80, count = 4, speed = 2, up = 0.4, gravity = 0,
      size = 0.8, seconds = 0.45, image = "dust", color = 0x8C96A8B0, cover = 1 }
  elseif me.wish == "attack" and may(me, "attack") then
    me:look_at(input.aim_x, input.aim_z)
    strike.help_aim(me, feel.keeper)
    me.row, me.swing = me.open > 0 and me.row % #feel.hits + 1 or 1, me.swing + 1
    begin(me, "hit")
    me.time, me.wish = 1, ""
  elseif me.wish == "throw" and may(me, "throw") then
    me:look_at(input.aim_x, input.aim_z)
    strike.help_aim(me, feel.ember)
    begin(me, "throw")
    me.time, me.wish = 1, ""
  elseif me.doing == "hit" and moving and may(me, "walk") then
    me.open = feel.keeper.open
    begin(me, "walk")
  end
  me.ghost, me.flies = me.doing == "dash", me.doing == "dash"                       -- through foes and over pits, not through walls
  if me.doing == "dash" then dash(me, state)
  elseif me.doing == "hit" then
    if strike.tick(me, state) then
      me.open = feel.keeper.open
      begin(me, "walk")
    end
  elseif me.doing == "throw" then throw(me)
  else walk(me, input) end
end

-- Whoever hits him calls this: keeper:hurt(1, me, state).
function Keeper.hurt(me, amount, from, state)
  if state.won or me.hp <= 0 or me.safe > 0 or me.doing == "dash" then return end
  local my = feel.keeper
  me.hp, me.safe, me.reel = me.hp - amount, my.grace, 10
  state.wounds = state.wounds + 1
  local x, z = qge.direction(from.turn)
  me.vx, me.vz = x * my.hurt_push * me.drag, z * my.hurt_push * me.drag
  me.body.flash_ticks = 5
  if me.hp > 0 then figures.flinch(me) end
  state.now.red = 40
  moment.stop(state, my.hurt_stop)
  moment.slow(state, my.hurt_slow)
  moment.kick(state, from.turn, my.hurt_shake)
  qge.sparks { at = me, turn = from.turn, width = 120, count = 22, speed = 6, color = 0xFF7038FF }
  sound(me.hp > 0 and "hurt" or "fall", me)
  local breath = boons.sum(state, "breath")
  if breath > 0 then
    qge.spawn("ripple", me.x, me.z, { to = breath, life = 16, mark_width = 0.3 })
    for _, foe in ipairs(qge.hit(me, { distance = breath, team = 2 })) do
      if not foe.gone and foe.hurt then
        me:look_at(foe)
        foe:hurt(feel.breath, me, state)
      end
    end
  end
  if me.hp <= 0 then me.doing, me.time = "fallen", 0 end
end

return Keeper
