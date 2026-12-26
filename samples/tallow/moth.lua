-- Moths love flames. It hovers where it lives, comes when it sees him, and flies back when he is gone.
local feel = require "feel"
local foe = require "foe"

local F = feel.moth
local Moth = {
  shape = "circle", radius = 0.35, solid = true, ghost = true, team = 2, falls = 0,
  hp = F.hp, staggers = F.stagger, stagger = 0, time = 0, home_x = 0, home_y = 0, height = 0.7,
}

function Moth.on_spawn(me)
  me.home_x, me.home_y = me.x, me.y
  me.time = me.id * 37                                     -- not all in step
  foe.look(me, "moth", 1.35, -0.32)
end

function Moth.on_tick(me, state)
  me.time, me.stagger = me.time + 1, me.stagger - 1
  local hero = qge.find("Tallow")
  local x, y, pace = me.home_x, me.home_y + 0.4 * qge.sin(me.time * 3), 1.6
  if hero and hero.hp > 0 and me:distance(hero) < F.sees and me:sees(hero) then
    x, y, pace = hero.x, hero.y + 0.6 + 0.5 * qge.sin(me.time * 6), F.speed
  end
  local dx, dy = x - me.x, y - me.y
  local far = qge.sqrt(dx * dx + dy * dy)
  if me.stagger <= 0 then                                  -- it has some weight, so it flies past him and turns
    local to_x, to_y = 0, 0
    if far > 0.1 then to_x, to_y = dx / far * pace, dy / far * pace end
    me.vx, me.vy = me.vx + (to_x - me.vx) * 0.06, me.vy + (to_y - me.vy) * 0.06
  end
  if math.abs(me.vx) > 0.3 then me.look.flip = me.vx < 0 end
  me.look.frame = (me.time // 4) % 4
  me.look.roll = me.stagger > 0 and me.stagger * 12 or 0
end

Moth.on_touch = foe.touch

function Moth.hurt(me, amount, from, state)
  local dx, dy = me.x - from.x, me.y - from.y - 0.6
  local far = math.max(0.2, qge.sqrt(dx * dx + dy * dy))
  if foe.hurt(me, amount, from, state, 0xCBBFD6FF) then return end
  me.vx, me.vy = dx / far * 9, dy / far * 9
end

return Moth
