-- The hero runs, jumps and strikes. How he moves stands in runner.lua. Save a change of a number, and the running game has it.
local runner = require "runner"
local RUN = runner { speed = 7.5, jump = 3.3 }

local Hero = {
  name = "Hero",                                           -- the other scripts look for him by this name
  model = "capsule", scale = { 1.1, 1.1, 1.4 }, tint = "#e8f2ff", shadow = false,
  shape = "box", size = { 0.5, 0.5, 1 }, solid = true,     -- the body. It grows with the scale
  team = 1,                                                -- enemies are team 2
  lamp = "#a8ccff", lamp_range = 6, lamp_power = 3, lamp_height = 0.8,
  reach = 1.9,                                             -- metres that a blow goes
  blow = 14, rest = 8,                                     -- ticks: how long it is, and until the next one
  grace = 60, stop = 6,                                    -- ticks after a wound: nothing hurts him, and time stands still
  time = 0, striking = 0, safe = 0,
}

function Hero.on_spawn(me, state)
  me.hp = state.hp
  me.cape = qge.spawn("", 0, 0.1, { parent = me, y = 0.1, model = "wedge", scale = { 0.5, 0.4, 0.6 }, tint = "#38507a", shadow = false })
  me.eyes = qge.spawn("", 0.12, 0.68, { parent = me, y = -0.26, model = "box", scale = { 0.24, 0.06, 0.1 }, tint = "#101828", shadow = false })
end

-- Up, down in the air, or where he looks. Whoever strikes something below him jumps off it.
local function strike(me, state, input)
  local turn = input.move_z > 0.5 and 180 or input.move_z < -0.5 and not me.on_ground and 0 or 90 * me.facing
  me.striking = me.blow + me.rest
  me.turn_of_blow = turn
  local x, z = qge.direction(turn)
  me.light = qge.spawn("", 0, 0.2, { parent = me, y = -0.3, turn = turn, fade_ticks = me.blow,
    mark = "arc", mark_radius = me.reach / me.sx, mark_open = 130, mark_width = 0, mark_color = 0xE8F2FF90, mark_glow = 1.5 })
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
  me.cape.x, me.eyes.x = -0.16 * me.facing, 0.12 * me.facing
  me.roll = -me.vx * 0.8                                   -- leans into the run
  me.hidden = me.safe > 0 and me.safe % 8 < 3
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
