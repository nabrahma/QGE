-- The three hits of the keeper: where they reach, whom they hurt, and how he stands meanwhile. A hit goes back (windup), can hurt
-- (active) and comes to rest (recover); how long, how far and how hard stands in feel.hits.
local boons = require "boons"
local feel = require "feel"
local look = require "look"
local sound = require "sound"

local strike = {}

-- Towards the nearest foe who is almost where the player aims. Nobody can aim as exactly as he means it.
function strike.help_aim(me, help)
  local nearest, best = nil, help.help_reach + 1
  for _, foe in ipairs(qge.hit(me, { distance = help.help_reach, width = 2 * help.help, team = 2 })) do
    local far = me:distance(foe)
    if far < best then nearest, best = foe, far end
  end
  if nearest then me:look_at(nearest) end
end

-- Whoever is in reach and was not hurt by this very hit yet.
local function reach(me, hit, state)
  for _, foe in ipairs(qge.hit(me, { distance = hit.reach, width = hit.wide, team = 2 })) do
    if not foe.gone and foe.hurt and foe.swing ~= me.swing and me:sees(foe) then
      foe.swing = me.swing
      foe:hurt(hit, me, state)
      if me.embers < me.most then me.warm = me.warm + 1 end
      if me.warm >= feel.ember.back + boons.sum(state, "back") then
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

-- One tick of a hit. True in its last one.
function strike.tick(me, state)
  local hit = boons.hit(state, me.row)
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
  return swung == hit.active + hit.recover
end

return strike
