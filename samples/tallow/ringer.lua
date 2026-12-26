-- The ringer. He rang the last bell until he had become one, and he lets nobody near it.
-- Three things he does, each with a warning: he leaps and stone runs along the floor; he rings, and drops fall; he runs from wall to wall.
-- Below half of his strength he cracks, waits less, and leaps twice.
local WORLD = require "world"
local feel = require "feel"

local F = feel.ringer
local WAKES = 9                                            -- metres: so near he has to come
local ORDER = { "leap", "run", "ring", "leap", "ring", "run" }

local Ringer = {
  shape = "box", size = { 2.3, 3.3, 0.5 }, solid = true, ghost = true, team = 2, name = "Ringer",
  hp = F.hp, awake = false, doing = "sleep", time = 0, way = -1, turn = 0, again = false, stagger = 0,
  lamp = "#ff9a50", lamp_range = 0, lamp_power = 5, lamp_height = 2.4,
}

function Ringer.on_spawn(me, state)
  state.fight = false
  if WORLD.taken(state.world, me) then
    qge.find("Cord").ready = not state.won
    return me:remove()
  end
  me.look = qge.spawn("", 0, -0.35, { parent = me, z = -0.05, sprite = "ringer", sprite_height = 5.2, shadow = false })
end

local function begin(me, doing) me.doing, me.time, me.height = doing, 0, 3.3 end
local function cracked(me) return me.hp <= F.hp / 2 end
local function face(me, hero) me.way = hero.x > me.x and 1 or -1 end

local function wave(me)
  for _, way in ipairs { -1, 1 } do qge.spawn("wave", me.x + way * 1.4, me.y, { way = way, vx = way * F.waves }) end
end

local function wake(me, state)
  me.awake, me.lamp_range, state.fight = true, 9, true
  local s = WORLD.scene(state.world.room)
  me.bars = qge.spawn("", s.x + 2.5, me.y, { shape = "box", size = { 0.5, 4, 0.5 }, solid = true, fixed = true, sprite = "gate", sprite_height = 4, shadow = false })
  qge.play "gate"
  qge.play "bell"
  qge.shake(0.25, 40)
  begin(me, "roar")
end

local acts = {}

function acts.sleep(me, state, hero)
  me.look.frame = 15
  if hero.hp > 0 and math.abs(hero.x - me.x) < WAKES then wake(me, state) end
end

function acts.roar(me)
  me.look.frame = 11 + (me.time // 6) % 2
  if me.time > 80 then begin(me, "wait") end
end

function acts.wait(me, state, hero)                        -- he walks up to him
  if me.time == 1 then face(me, hero) end
  local far = math.abs(hero.x - me.x)
  me.vx = far > 3 and me.way * 1.8 or 0
  me.look.frame = far > 3 and 4 + (me.time // 8) % 4 or (me.time // 12) % 4
  if me.time < (cracked(me) and F.wait * 0.6 or F.wait) then return end
  me.vx, me.turn = 0, me.turn % #ORDER + 1
  face(me, hero)
  me.again = cracked(me)
  begin(me, ORDER[me.turn])
end

function acts.leap(me, state, hero)
  if me.time <= F.duck then
    me.look.frame = 8
    if me.time == 1 then qge.play("creak", { x = me.x, y = me.y }) end
    return
  end
  if me.time == F.duck + 1 then
    local pull = qge.room().gravity
    face(me, hero)
    me.vy = pull * F.leap / 60 / 2
    me.vx = math.max(-12, math.min(12, (hero.x - me.x) * 60 / F.leap))
    me.look.frame = 9
    return
  end
  if me.on_ground and me.time > F.duck + 5 then
    me.vx = 0
    if me.look.frame == 9 then
      me.look.frame, me.time = 10, F.duck + 100
      qge.play("slam", { x = me.x, y = me.y })
      qge.shake(0.35, 26)
      qge.sparks { x = me.x, y = me.y, count = 40, speed = 7, up = 3, size = 0.28, seconds = 0.7, color = 0x8A8078FF, cover = 1, glow = 0 }
      wave(me)
    elseif me.time > F.duck + 100 + F.lands then
      if me.again then
        me.again = false
        begin(me, "leap")
      else begin(me, "wait") end
    end
  end
end

function acts.ring(me, state, hero)
  me.look.frame = me.time < 24 and 8 or 11 + (me.time // 7) % 2
  if me.time == 24 then
    qge.play("bell", { x = me.x, y = me.y })
    qge.shake(0.2, 50)
    local s, many = WORLD.scene(state.world.room), F.drops + (cracked(me) and 3 or 0)
    for i = 1, many do                                     -- spread over the room, and one of them above him
      local x = s.x + 4 + (s.wide - 8) * (i - 0.5) / many + (qge.random(100) - 50) / 60
      if i == many // 2 + 1 then x = hero.x end
      qge.spawn("drop", x, me.y + 9.5 + i % 3 * 1.5, { falls = 0.28, vy = 0 })
    end
  end
  if me.time > 24 + F.ring then begin(me, "wait") end
end

function acts.run(me, state, hero)
  if me.time <= F.aim then
    me.look.frame = 13
    if me.time == 1 then qge.play("creak", { x = me.x, y = me.y, pitch = 1.3 }) end
    if me.time % 6 == 0 then qge.sparks { x = me.x - me.way, y = me.y, count = 3, speed = 3, up = 1, size = 0.2, seconds = 0.4, color = 0x8A807880, cover = 1, glow = 0 } end
    return
  end
  me.look.frame, me.height = 14, 2.3                       -- he runs bent, so one can jump over him
  me.vx = me.way * F.runs
  if me.on_wall == me.way then
    me.vx, me.vy = -me.way * 4, 6
    qge.play("slam", { x = me.x, y = me.y, pitch = 1.2 })
    qge.shake(0.3, 20, me.way * 90)
    qge.sparks { x = me.x + me.way * 1.2, y = me.y + 1.5, count = 26, speed = 7, size = 0.24, seconds = 0.6, color = 0x8A8078FF, cover = 1, glow = 0 }
    begin(me, "dizzy")
  elseif me.time > F.aim + 200 then begin(me, "wait") end
end

function acts.dizzy(me)                                    -- the moment to strike
  if me.on_ground then me.vx = 0 end
  me.look.frame = 15
  if me.time > F.dizzy then begin(me, "wait") end
end

function acts.dies(me, state)
  me.vx, me.look.frame = 0, 15
  if me.time % 7 == 0 then
    qge.sparks { x = me.x + (qge.random(200) - 100) / 80, y = me.y + qge.random(30) / 10, count = 16, speed = 5, size = 0.16, color = 0xFFC060FF }
    qge.play("stone", { x = me.x, y = me.y, vary = 0.4 })
    qge.shake(0.12, 10)
  end
  if me.time < 130 then return end
  qge.play "bell"
  qge.play "burst"
  qge.flash(0xFFE8C060, 40)
  qge.shake(0.4, 50)
  qge.sparks { x = me.x, y = me.y + 1.6, count = 120, speed = 11, up = 3, size = 0.26, seconds = 1.4, color = 0xC8924CFF, cover = 1, glow = 0 }
  WORLD.take(state.world, me)
  me.bars:remove()
  state.fight = false
  qge.find("Cord").ready = true
  me:remove()
end

function Ringer.on_tick(me, state)
  local hero = qge.find("Tallow")
  if state.map or not hero then return end
  me.time = me.time + 1
  me.look.flip = me.way < 0
  acts[me.doing](me, state, hero)                          -- the last thing: when he dies, it removes him
end

function Ringer.on_touch(me, other, state)
  if other.kind == "tallow" and me.awake and me.doing ~= "dies" and me.doing ~= "dizzy" then other:hurt(1, me, state) end
end

function Ringer.hurt(me, amount, from, state)
  if not me.awake or me.doing == "dies" then return end
  me.hp = me.hp - amount
  me.look.flash_ticks = 6
  qge.play("hit", { x = me.x, y = me.y, pitch = 0.7, vary = 0.15 })
  qge.freeze(me.hp > 0 and 4 or 24)
  qge.shake(0.08, 8)
  qge.sparks { x = from.x + me.way * -0.3, y = from.y + 0.9, count = 10, speed = 6, size = 0.1, color = 0xFFD080FF }
  if me.hp == F.hp // 2 then
    me.look.sprite = "ringer_cracked"
    qge.play("stone", { x = me.x, y = me.y, pitch = 0.7 })
    qge.sparks { x = me.x, y = me.y + 2.4, count = 40, speed = 7, size = 0.2, seconds = 0.8, color = 0xC8924CFF, cover = 1, glow = 0 }
  end
  if me.hp <= 0 then
    me.hp = 0
    for _, kind in ipairs { "drop", "wave" } do for _, one in ipairs(qge.things(kind)) do one:remove() end end
    qge.slow(0.25, 70)
    begin(me, "dies")
  end
end

return Ringer
