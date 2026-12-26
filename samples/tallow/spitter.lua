-- A mushroom. It swells for a moment, and then a drop flies to where he stands.
local feel = require "feel"
local foe = require "foe"

local F = feel.spitter
local Spitter = {
  shape = "box", size = { 0.9, 1.3, 0.5 }, solid = true, fixed = true, ghost = true, team = 2,
  hp = F.hp, staggers = 10, stagger = 0, swell = 0, wait = 40,
}

function Spitter.on_spawn(me)
  me.wait = 30 + me.id * 7 % 40
  foe.look(me, "spitter", 1.9, -0.12)
end

-- How fast it has to fly up, so that it comes down on him after `ticks`.
local function spit(me, hero)
  local x, y = me.x, me.y + 1.5
  local dx, dy = hero.x - x, hero.y + 0.6 - y
  local time = math.max(0.45, math.min(1.1, math.abs(dx) / F.spit))
  local pull = qge.room().gravity * 0.5
  qge.spawn("drop", x, y, { vx = dx / time, vy = dy / time + pull * time / 2 })
  qge.play("spit", { x = me.x, y = me.y, vary = 0.2 })
  qge.sparks { x = x, y = y, count = 8, speed = 3, up = 2, size = 0.1, color = 0x9FE0C4FF, cover = 1, glow = 0 }
end

function Spitter.on_tick(me, state)
  me.wait, me.stagger = me.wait - 1, me.stagger - 1
  local hero = qge.find("Tallow")
  if me.swell > 0 then
    me.swell = me.swell + 1
    me.look.frame = math.min(3, me.swell * 4 // F.swell)
    if me.swell >= F.swell then
      if hero then spit(me, hero) end
      me.swell, me.wait = 0, F.rest
    end
    return
  end
  me.look.frame = 0
  if me.wait <= 0 and hero and hero.hp > 0 and me:distance(hero) < F.sees and me:sees(hero) then me.swell = 1 end
end

Spitter.on_touch = foe.touch

function Spitter.hurt(me, amount, from, state)
  me.swell, me.wait = 0, math.max(me.wait, 40)
  foe.hurt(me, amount, from, state, 0x5FA8A0FF)
end

return Spitter
