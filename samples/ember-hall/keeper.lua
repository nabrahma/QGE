-- The keeper of the lamps: runs, dashes and has three hits in a row. All his numbers stand in feel.lua.
local feel = require "feel"
local moment = require "moment"
local look = require "look"
local sound = require "sound"

local Keeper = {
  radius = 0.36, solid = true, weight = 6, drag = 10,
  team = 1,                                                -- foes are team 2
  doing = "walk", time = 0,                                -- what he does, and for how many ticks
  wish = "", wish_left = 0,                                -- what was pressed, and how long it still counts
  row = 0, open = 0,                                       -- the last hit of the row, and how long the row can go on
  tired = 0, safe = 0,                                     -- ticks until he can dash, and until he can be hurt
  most = feel.ember.most, embers = feel.ember.most, warm = 0,                        -- embers, and hits since the last one came back
  swing = 0,                                               -- counts his hits, so that one hit hurts nobody twice
  reel = 0,                                                -- ticks that he still leans back from a wound
  steps = 0,                                               -- how far he ran, for the bobbing and the dust
  staff_turn = 25, staff_pitch = 12, grip = 0.05,          -- where the staff is, so that it comes back smoothly
}

function Keeper.on_spawn(me, state)
  me.hp = feel.keeper.life
  look.keeper(me)
end

local function begin(me, doing) me.doing, me.time = doing, 0 end

-- ---- running ----
local function walk(me, input)
  local moving = input.move_x ~= 0 or input.move_z ~= 0
  if moving then
    me:move(input.move_x * feel.keeper.speed / 60, input.move_z * feel.keeper.speed / 60)
    me:look_at(me.x + input.move_x, me.z + input.move_z)
    me.steps = me.steps + 1
    if me.steps % 14 == 0 then
      qge.sparks { at = me, y = 0.08, count = 3, speed = 0.8, up = 0.7, gravity = 1, size = 0.16, seconds = 0.4, color = 0x8C96A890, cover = 1, glow = 0 }
    end
  end
  me.staff_turn, me.staff_pitch = look.mix(me.staff_turn, 25, 0.3), look.mix(me.staff_pitch, moving and 32 or 12, 0.3)
  me.grip = look.mix(me.grip, 0.12, 0.3)
  local bob = moving and qge.sin(me.steps * 26) * 0.035 or qge.sin(me.time * 3) * 0.012
  look.pose_keeper(me, (moving and 17 or 0) - 3 * me.reel, 1 + bob, me.staff_turn, me.staff_pitch, me.grip + bob)
end

-- ---- the dash ----
local function dash(me)
  local n = feel.keeper.dash
  local x, z = qge.direction(me.turn)
  local way = feel.keeper.dash_way / n * (1.6 - 1.2 * (me.time - 1) / (n - 1))       -- fast at first. All of it together is dash_way
  me:move(x * way, z * way)
  if me.time % 3 == 1 then look.shade(me) end
  me.staff_turn, me.staff_pitch, me.grip = 180, 62, 0.7                              -- the lamp streams behind him
  look.pose_keeper(me, 42, 0.86, me.staff_turn, me.staff_pitch, me.grip)
  if me.time >= n then
    begin(me, "walk")
    me.tired, me.safe = feel.keeper.dash_rest, math.max(me.safe, feel.keeper.dash_safe)
  end
end

-- ---- the three hits ----

-- Towards the nearest foe who is almost where the player aims. Nobody can aim as exactly as he means it.
local function help_aim(me, help)
  local nearest, best = nil, help.help_reach + 1
  for _, foe in ipairs(qge.hit(me, { distance = help.help_reach, width = 2 * help.help, team = 2 })) do
    local far = me:distance(foe)
    if far < best then nearest, best = foe, far end
  end
  if nearest then me:look_at(nearest) end
end

local function begin_hit(me, input)
  me:look_at(input.aim_x, input.aim_z)
  help_aim(me, feel.keeper)
  me.row = me.open > 0 and me.row % #feel.hits + 1 or 1
  me.swing = me.swing + 1
  begin(me, "hit")
end

-- Whoever is in reach and was not hurt by this very hit yet.
local function reach(me, hit, state)
  for _, foe in ipairs(qge.hit(me, { distance = hit.reach, width = hit.wide, team = 2 })) do
    if not foe.gone and foe.hurt and foe.swing ~= me.swing and me:sees(foe) then
      foe.swing = me.swing
      foe:hurt(hit, me, state)
      if me.embers < me.most then me.warm = me.warm + 1 end
      if me.warm >= feel.ember.back then
        me.warm, me.embers = 0, me.embers + 1
        sound("ember_back", me)
      end
    end
  end
end

-- Where the staff is. The first two sweep from one side to the other, the third comes down from above.
local function side_of(me) return me.row == 2 and -1 or 1 end
local function swept(me, hit, swung) return side_of(me) * look.mix(135, -95, look.out(swung / (hit.active + 1))) end
local function lifted(hit, swung) return look.mix(-58, 100, look.out(swung / 3)) end

local function pose_hit(me, hit)
  local swung = me.time - hit.windup
  local back = look.out(me.time / hit.windup)
  local rest = look.mix(0, 1, (swung - hit.active - hit.loose) / (hit.recover - hit.loose))
  if hit.heavy then
    if swung <= 0 then
      me.staff_turn, me.staff_pitch, me.grip = 0, look.mix(20, -58, back), look.mix(0.3, 1, back)
      look.pose_keeper(me, -16 * back, 1 + 0.12 * back, me.staff_turn, me.staff_pitch, me.grip)
    else
      local down = look.out(swung / 3)
      me.staff_pitch, me.grip = lifted(hit, swung), look.mix(1, 0.5, down)
      look.pose_keeper(me, look.mix(-16, 34, down) * (1 - rest), look.mix(1.12, 0.8 + 0.2 * rest, down), 0, me.staff_pitch, me.grip)
    end
    return
  end
  if swung <= 0 then
    me.staff_turn = side_of(me) * look.mix(60, 135, back)
    look.pose_keeper(me, -6 * back, 1 - 0.06 * back, me.staff_turn, 86, 0.72)
  else
    me.staff_turn = swept(me, hit, swung)
    look.pose_keeper(me, 16 * (1 - rest), 1, me.staff_turn, 86, 0.72)
  end
  me.staff_pitch, me.grip = 86, 0.72
end

local function strike(me, state)
  local hit = feel.hits[me.row]
  local swung = me.time - hit.windup                       -- ticks since the staff began to come around
  if swung == 1 then sound(hit.heavy and "swing_heavy" or "swing_light", me) end
  if swung > -2 and swung <= hit.active then               -- the step goes with the blow
    local x, z = qge.direction(me.turn)
    me:move(x * hit.step / (hit.active + 2), z * hit.step / (hit.active + 2))
  end
  pose_hit(me, hit)
  if swung >= 1 and swung <= hit.active then
    if not hit.heavy then
      look.sweep(me, true, swept(me, hit, swung - 1), swept(me, hit, swung), swung / hit.active, hit.reach)
    elseif swung <= 3 then
      look.sweep(me, false, lifted(hit, swung - 1), lifted(hit, swung), swung / 3, hit.reach - 0.3)
    end
    reach(me, hit, state)
    if hit.heavy and swung == 3 then                       -- the lamp meets the ground, whether it met somebody or not
      local x, z = qge.direction(me.turn)
      qge.sparks { x = me.x + x * 1.9, z = me.z + z * 1.9, y = 0.15, count = 26, speed = 5, up = 3.5, seconds = 0.5 }
      qge.spawn("ripple", me.x + x * 1.9, me.z + z * 1.9, { y = 0.01 })
      qge.shake(0.08, 12)
    end
  end
  if swung == hit.active + hit.recover then
    me.open = feel.keeper.open
    begin(me, "walk")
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
  local out = look.out((me.time - ember.windup) / 4)
  me.staff_turn, me.staff_pitch, me.grip = 10, look.mix(-35, 72, out), look.mix(0.8, 0.6, out)       -- he flings it off the staff
  look.pose_keeper(me, look.mix(-12, 20, out), 1, me.staff_turn, me.staff_pitch, me.grip)
  if me.time >= ember.windup + ember.recover then begin(me, "walk") end
end

-- ---- what the player wants ----

-- A press is a wish. It is remembered for a moment and comes true as soon as it can, or he would seem deaf.
local function remember(me, input)
  me.wish_left = me.wish_left - 1
  if me.wish_left < 0 then me.wish = "" end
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

function Keeper.on_tick(me, state, input)
  me.time, me.tired, me.safe, me.open = me.time + 1, me.tired - 1, me.safe - 1, me.open - 1
  me.reel = math.max(0, me.reel - 1)
  if me.hp <= 0 then
    local down = look.out(me.time / 26)
    look.pose_keeper(me, 86 * down, 1 - 0.25 * down, 70, look.mix(10, 92, down), 0.12)
    me.fire.glow, me.fire.lamp_power = look.mix(2, 0.2, me.time / 70), look.mix(6, 0.6, me.time / 70)
    return
  end
  remember(me, input)
  local moving = input.move_x ~= 0 or input.move_z ~= 0
  if me.wish == "dash" and may(me, "dash") then
    if moving then me:look_at(me.x + input.move_x, me.z + input.move_z) end
    if me.doing == "hit" then me.open = feel.keeper.dash + feel.keeper.open end      -- a dash does not end the row
    begin(me, "dash")
    me.time, me.wish = 1, ""
    sound("dash", me)
    qge.sparks { at = me, y = 0.1, turn = me.turn + 180, width = 80, count = 9, speed = 2.5, up = 1, gravity = 1,
      size = 0.22, seconds = 0.45, color = 0x8C96A8B0, cover = 1, glow = 0 }
  elseif me.wish == "attack" and may(me, "attack") then
    begin_hit(me, input)
    me.time, me.wish = 1, ""
  elseif me.wish == "throw" and may(me, "throw") then
    me:look_at(input.aim_x, input.aim_z)
    help_aim(me, feel.ember)
    begin(me, "throw")
    me.time, me.wish = 1, ""
  elseif me.doing == "hit" and moving and may(me, "walk") then
    me.open = feel.keeper.open
    begin(me, "walk")
  end
  me.ghost = me.doing == "dash"                            -- through foes, but not through walls
  if me.doing == "dash" then dash(me)
  elseif me.doing == "hit" then strike(me, state)
  elseif me.doing == "throw" then throw(me)
  else walk(me, input) end
end

-- Whoever hits him calls this: keeper:hurt(1, me, state).
function Keeper.hurt(me, amount, from, state)
  if me.hp <= 0 or me.safe > 0 or me.doing == "dash" then return end
  local my = feel.keeper
  me.hp, me.safe, me.reel = me.hp - amount, my.grace, 10
  state.wounds = state.wounds + 1
  local x, z = qge.direction(from.turn)
  me.vx, me.vz = x * my.hurt_push * me.drag, z * my.hurt_push * me.drag
  me.cloak.flash_ticks, me.hood.flash_ticks = 5, 5
  state.now.red = 40
  moment.stop(state, my.hurt_stop)
  moment.slow(state, my.hurt_slow)
  moment.kick(state, from.turn, my.hurt_shake)
  qge.sparks { at = me, turn = from.turn, width = 120, count = 22, speed = 6, color = 0xFF7038FF }
  sound(me.hp > 0 and "hurt" or "fall", me)
  if me.hp <= 0 then me.doing, me.time = "fallen", 0 end
end

return Keeper
