-- The hero runs, jumps and strikes. How he moves stands in runner.lua. Save a change of a number, and the running game has it.
local runner = require "runner"
local RUN = runner { speed = 7.5, jump = 3.3 }

local Hero = {
  name = "Hero",                                           -- the other scripts look for him by this name
  shape = "box", size = { 0.55, 0.5, 1.4 }, solid = true,  -- the body. What one sees of him hangs on it: me.look
  team = 1,                                                -- enemies are team 2
  lamp = "#a8ccff", lamp_range = 6, lamp_power = 3, lamp_height = 0.8,
  reach = 1.9,                                             -- metres that a blow goes
  blow = 14, rest = 8,                                     -- ticks: how long it is, and until the next one
  grace = 60, stop = 6,                                    -- ticks after a wound: nothing hurts him, and time stands still
  time = 0, striking = 0, safe = 0,
}

function Hero.on_spawn(me, state)
  me.hp = state.hp
  me.look = qge.spawn("", 0, 0, { parent = me, sprite = "hero_idle", sprite_height = 2.2, shadow = false })
end

-- Which picture of which sheet: they are drawn by art/hero.lua. `frame` alone: that one stands still.
local function show(me)
  local look = me.look
  look.flip = me.facing < 0
  if me.striking > me.rest then
    look.sprite, look.frames, look.frame = "hero_strike", 1, 1 + (me.blow + me.rest - me.striking) * 4 // me.blow
  elseif not me.on_ground then
    look.sprite, look.frames, look.frame = "hero_jump", 1, me.vz > 4 and 0 or me.vz > -4 and 1 or 2
  elseif math.abs(me.vx) > 1 then
    look.sprite, look.frame, look.frames, look.frame_rate = "hero_run", 0, 8, 16
  else
    look.sprite, look.frame, look.frames, look.frame_rate = "hero_idle", 0, 6, 6
  end
end

-- Up, down in the air, or where he looks. Whoever strikes something below him jumps off it.
local function strike(me, state, input)
  local turn = input.move_z > 0.5 and 180 or input.move_z < -0.5 and not me.on_ground and 0 or 90 * me.facing
  me.striking = me.blow + me.rest
  me.turn_of_blow = turn
  local x, z = qge.direction(turn)
  local flip = turn == -90                                 -- mirrored, it goes the other way round
  me.light = qge.spawn("", 0.6 * x, 0.6 * z - 0.4, { parent = me, y = -0.3, roll = flip and 0 or turn - 90, flip = flip, fade_ticks = me.blow,
    sprite = "slash", sprite_height = 2.4, frames = 4, frame_rate = 60 / 14 * 4, shadow = false })
  qge.play("paper", { x = me.x, z = me.z, vary = 0.2 })
  local met = false
  for _, other in ipairs(qge.hit(me, { distance = me.reach, width = 130, turn = turn, team = 2 })) do
    if other.hurt then
      met = true
      other:hurt(1, me, state)
    end
  end
  if met and z < 0 then RUN.bounce(me, 2.4) elseif met then RUN.push(me, -x * 4, me.vz, 5) end
end

function Hero.on_tick(me, state, input)
  me.time, me.safe, me.striking = me.time + 1, me.safe - 1, me.striking - 1
  if me.hp <= 0 then
    me.roll, me.vx = math.min(90, me.time * 9), 0          -- he falls over and lies there. main.lua brings him back
    return
  end
  if state.map or state.won then return RUN.stop(me) end   -- he waits while one looks at the map
  local did = RUN.tick(me, input, { wall = state.claws })
  if did.jumped or did.kicked then qge.play("paper", { x = me.x, z = me.z, volume = 0.5, vary = 0.3 }) end
  if did.landed and did.landed > 8 then
    qge.sparks { at = me, z = me.z + 0.05, count = 6, speed = 2, up = 1, size = 0.2, gravity = 4, color = 0x90A4C080, cover = 1, glow = 0 }
  end
  if input:pressed("attack") and me.striking <= 0 then strike(me, state, input) end
  show(me)
  me.look.hidden = me.safe > 0 and me.safe % 8 < 3
  if me.crushed then me.safe = 0; me:hurt(1, me, state) end
end

-- Whoever hits him calls this: hero:hurt(1, me, state).
function Hero.hurt(me, amount, from, state)
  if me.hp <= 0 or me.safe > 0 then return end
  me.hp = me.hp - amount
  state.hp, me.safe, me.flash_ticks = me.hp, me.grace, 12
  RUN.push(me, from.x < me.x and 7 or -7, 9, 14)
  if me.hp <= 0 then me.time = 0 end
  qge.play "stamp"
  qge.freeze(me.stop)
  qge.shake(0.25, 20)
  qge.flash(0xFF203038, 12)
end

return Hero
