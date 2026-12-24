-- The hero: walks, strikes and dashes. Change a number, save, and the running game has it.
-- Every value in this table can also stand in a scene file, and is then only for the one thing there.
local Hero = {
  model = "capsule", tint = "#4a9cf0", scale = { 1.6, 1.6, 1.6 }, radius = 0.25,   -- the body grows with the scale
  solid = true, team = 1, weight = 5,
  lamp = "#a8ccff", lamp_range = 4, lamp_power = 1.5, lamp_height = 1.6,           -- one finds him in the dark, too
  hp = 5, full = 5,
  speed = 5.5,                                             -- metres per second
  windup = 5, swing = 4, recover = 9,                      -- ticks: the sword goes back, around, and comes to rest
  reach = 2.4, wide = 150,                                 -- metres and degrees: whom the sword reaches
  dash = 12, dash_speed = 18, dash_rest = 14,              -- ticks, metres per second, ticks until the next one
  early = 8,                                               -- ticks: a press this much too early still counts
  grace = 45,                                              -- ticks after a wound in which nothing else can hurt
  -- What it is doing now, and since how many ticks.
  doing = "walk", time = 0, side = 1, blade = 70, safe = 0, tired = 0, wish = "", wish_time = 0, down = 0,
}

function Hero.on_spawn(me, state)
  me.sword = qge.spawn("part", 0, 0, { parent = me, model = "box", tint = "#dfe8ff", glow = 0.6, scale = { 0.09, 0.09, 0.85 } })
  qge.spawn("part", 0, 0.17, { parent = me, y = 0.68, model = "box", tint = "#102040", scale = { 0.3, 0.12, 0.2 } })     -- his eyes
end

local function start(me, doing)
  me.doing, me.time, me.wish = doing, 0, ""
end

local function walk(me, input)
  if input.move_x == 0 and input.move_z == 0 then return end
  me:move(input.move_x * me.speed / 60, input.move_z * me.speed / 60)
  me:look_at(me.x + input.move_x, me.z + input.move_z)
end

local function dash(me)
  local dx, dz = qge.direction(me.turn)
  me:move(dx * me.dash_speed / 60, dz * me.dash_speed / 60)
  qge.sparks { at = me, y = 0.6, count = 3, speed = 0.4, up = 0, gravity = 0, size = 0.25, seconds = 0.25, color = 0x4A9CF0A0 }
  if me.time == me.dash then
    me.tired = me.dash_rest
    start(me, "walk")
  end
end

local function strike(me, state)
  local dx, dz = qge.direction(me.turn)
  if me.time <= me.windup + me.swing then me:move(dx * 3 / 60, dz * 3 / 60) end     -- a step into the blow
  if me.time > me.windup and me.time <= me.windup + me.swing then
    for i = 1, 3 do                                        -- the light that the sword leaves behind in the air
      local turn = me.turn + me.side * (me.blade - i * 17)
      local x, z = qge.direction(turn)
      qge.spawn("part", me.x + x * 1.7, me.z + z * 1.7, { y = 0.75, turn = turn, model = "box", tint = "#d8e8ff70", glow = 0.8, scale = { 0.55, 0.05, 0.9 }, left = 8 })
    end
  end
  if me.time == me.windup + 2 then                         -- the sword is in front of him now
    qge.play "paper"
    for _, other in ipairs(qge.hit(me, { distance = me.reach, width = me.wide, team = 2 })) do other:hurt(1, me, state) end
  end
  if me.time == me.windup + me.swing + me.recover then
    me.side = -me.side                                     -- the next blow comes from the other side
    start(me, "walk")
  end
end

-- Where the sword is, in degrees beside the way he looks.
local function hold_sword(me)
  local angle = 70
  if me.doing == "strike" then
    angle = 70 + 60 * math.min(1, me.time / me.windup)
    if me.time > me.windup then angle = math.max(-70, 130 - 200 * (me.time - me.windup) / me.swing) end
  end
  me.blade = angle
  me.sword.turn = angle * me.side
  me.sword.x, me.sword.z = qge.direction(me.sword.turn)
  me.sword.x, me.sword.y, me.sword.z = me.sword.x * 0.6, 0.45, me.sword.z * 0.6
end

function Hero.on_tick(me, state, input)
  if me.hp <= 0 then
    me.down = me.down + 1
    me.pitch = math.min(90, me.down * 9)
    return
  end
  me.time, me.safe, me.tired = me.time + 1, math.max(0, me.safe - 1), math.max(0, me.tired - 1)

  -- A press is a wish: it is remembered for a moment and comes true as soon as it can. Without this he seems to be deaf.
  me.wish_time = me.wish_time + 1
  if me.wish_time > me.early then me.wish = "" end
  for _, action in ipairs { "attack", "dash" } do
    if input:pressed(action) then me.wish, me.wish_time = action, 0 end
  end
  if me.wish == "dash" and me.doing ~= "dash" and me.tired == 0 then      -- also in the middle of a blow: it saves him
    if input.move_x ~= 0 or input.move_z ~= 0 then me:look_at(me.x + input.move_x, me.z + input.move_z) end
    start(me, "dash")
  elseif me.wish == "attack" and me.doing == "walk" then
    me:look_at(input.aim_x, input.aim_z)
    start(me, "strike")
  end

  if me.doing == "dash" then dash(me) elseif me.doing == "strike" then strike(me, state) else walk(me, input) end
  me.ghost = me.doing == "dash"                            -- goes through enemies, not through walls
  hold_sword(me)
end

-- Whoever strikes calls this: other:hurt(1, me, state).
function Hero.hurt(me, amount, from, state)
  if me.hp <= 0 or me.safe > 0 or me.doing == "dash" then return end
  me.hp, me.safe, me.flash_ticks = me.hp - amount, me.grace, 12
  qge.play "stamp"
  qge.freeze(7)
  qge.shake(0.3, 24)
  qge.flash(0xFF203060, 14)
end

return Hero
