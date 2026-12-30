-- The hero walks, strikes and dashes. Save a change of a number, and the running game has it.
local Hero = {
  name = "Hero",                                           -- the other scripts look for him by this name
  model = "capsule", tint = "#48a8ff", scale = { 1.6, 1.6, 1.6 },
  radius = 0.25, solid = true, weight = 5,                 -- the body on the ground. It grows with the scale
  team = 1,                                                -- enemies are team 2
  lamp = "#a8ccff", lamp_range = 4, lamp_power = 1.5, lamp_height = 1.6,           -- one finds him in the dark, too
  full = 5,                                                -- how much he can take
  speed = 5.5,                                             -- metres per second
  windup = 5, swing = 4, recover = 9,                      -- ticks: the sword goes back, comes around, and rests
  step = 8,                                                -- metres per second: he steps into the blow
  reach = 2.4, wide = 150,                                 -- metres and degrees: whom the sword reaches
  dash = 12, dash_speed = 18, dash_rest = 14,              -- ticks, metres per second, ticks until the next dash
  early = 8,                                               -- ticks: a press that is this much too early still counts
  grace = 45, stop = 7,                                    -- ticks after a wound: nothing hurts him, and time stands still
  doing = "walk", time = 0,                                -- what he does now, and for how many ticks
  wish = "", wish_left = 0,                                -- what was pressed, and how long it still counts
  tired = 0, safe = 0,                                     -- ticks until he can dash, and until he can be hurt
  side = 1, blade = 70,                                    -- where the sword is: degrees beside the way he looks
}

function Hero.on_spawn(me, state)
  me.hp = me.full
  me.sword = qge.spawn("", 0, 0, { parent = me, z = 0.45, model = "box", scale = { 0.09, 0.85, 0.09 }, tint = "#dfe8ff", glow = 0.6 })
  qge.spawn("", 0, -0.17, { parent = me, z = 0.68, model = "box", scale = { 0.3, 0.2, 0.12 }, tint = "#102040" })     -- his eyes
end

local function walk(me, input)
  if input.move_x == 0 and input.move_y == 0 then return end
  me:move(input.move_x * me.speed / 60, input.move_y * me.speed / 60)
  me:look_at(me.x + input.move_x, me.y + input.move_y)
end

local function dash(me)
  local x, y = qge.direction(me.turn)
  me:move(x * me.dash_speed / 60, y * me.dash_speed / 60)
  qge.sparks { at = me, z = 0.6, count = 3, speed = 0.4, up = 0, gravity = 0, size = 0.25, seconds = 0.25, color = 0x48A8FFA0 }
  if me.time == me.dash then
    me.doing, me.time, me.tired = "walk", 0, me.dash_rest
  end
end

local function strike(me, state)
  local swung = me.time - me.windup                        -- ticks since the sword began to come around
  if swung <= 0 then
    me.blade = 70 + 60 * me.time / me.windup               -- back, from 70 degrees to 130
  elseif swung <= me.swing then
    me.blade = 130 - 200 * swung / me.swing                -- and around to -70, on his other side
    local x, y = qge.direction(me.turn)
    me:move(x * me.step / 60, y * me.step / 60)
    if swung == 1 then                                     -- the light that the sword leaves in the air. It opens and fades
      me.light = qge.spawn("", 0, 0, { z = 0.75, fade_ticks = me.swing + 8,
        mark = "arc", mark_radius = me.reach, mark_width = 0, mark_color = 0xD8E8FFD0, mark_glow = 0.5 })
    end
    me.light.x, me.light.y, me.light.turn = me.x, me.y, me.turn + me.side * (130 + me.blade) / 2
    me.light.mark_open = 130 - me.blade
  elseif swung == me.swing + me.recover then
    me.doing, me.time = "walk", 0
    me.side = -me.side                                     -- the next blow comes from the other side
  end
  if swung == 1 then qge.play "paper" end
  if swung == 2 then                                       -- now the sword is in front of him
    for _, enemy in ipairs(qge.hit(me, { distance = me.reach, width = me.wide, team = 2 })) do
      enemy:hurt(1, me, state)
    end
  end
end

function Hero.on_tick(me, state, input)
  me.time, me.tired, me.safe = me.time + 1, me.tired - 1, me.safe - 1
  if me.hp <= 0 then
    me.pitch = math.min(90, me.time * 9)                   -- he falls over and lies there. main.lua opens the room again
    return
  end

  -- A press is a wish. It is remembered for a moment and comes true as soon as it can, or the hero would seem deaf.
  me.wish_left = me.wish_left - 1
  if me.wish_left < 0 then me.wish = "" end
  if input:pressed("attack") then me.wish, me.wish_left = "attack", me.early end
  if input:pressed("dash") then me.wish, me.wish_left = "dash", me.early end

  if me.wish == "dash" and me.doing ~= "dash" and me.tired <= 0 then       -- also in the middle of a blow, for it saves him
    if input.move_x ~= 0 or input.move_y ~= 0 then me:look_at(me.x + input.move_x, me.y + input.move_y) end
    me.doing, me.time, me.wish = "dash", 0, ""
  elseif me.wish == "attack" and me.doing == "walk" then
    me:look_at(input.aim_x, input.aim_y)
    me.doing, me.time, me.wish = "strike", 0, ""
  end

  if me.doing == "dash" then dash(me) elseif me.doing == "strike" then strike(me, state) else walk(me, input) end
  me.ghost = me.doing == "dash"                            -- in a dash he goes through enemies, but not through walls
  if me.doing ~= "strike" then me.blade = 70 end
  me.sword.turn = me.blade * me.side
  local x, y = qge.direction(me.sword.turn)
  me.sword.x, me.sword.y = x * 0.6, y * 0.6                -- counted from the hero, for the sword hangs on him
end

-- Whoever hits him calls this: hero:hurt(1, me, state).
function Hero.hurt(me, amount, from, state)
  if me.hp <= 0 or me.safe > 0 or me.doing == "dash" then return end
  me.hp, me.safe, me.flash_ticks = me.hp - amount, me.grace, 12
  if me.hp <= 0 then me.time = 0 end
  qge.play "stamp"
  qge.freeze(me.stop)
  qge.shake(0.3, 24)
  qge.flash(0xFF203038, 12)
end

return Hero
