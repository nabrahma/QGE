-- A beetle with a stone on its back. It walks to and fro, and when it sees him at its height it lowers its head and runs.
local feel = require "feel"
local foe = require "foe"

local F = feel.beetle
local Beetle = {
  shape = "box", size = { 1.1, 0.95, 0.5 }, solid = true, ghost = true, team = 2, climbs = 0.3,
  hp = F.hp, staggers = F.stagger, stagger = 0, way = 1, time = 0, runs = 0, tired = 0,
}

function Beetle.on_spawn(me) foe.look(me, "beetle", 1.45, -0.11) end

local function ahead(me) return qge.land(me.x + me.way * 0.8, me.y - 0.3) ~= nil and me.on_wall ~= me.way end

function Beetle.on_tick(me, state)
  me.time, me.stagger, me.tired = me.time + 1, me.stagger - 1, me.tired - 1
  if me.stagger > 0 or not me.on_ground then return end
  local hero = qge.find("Tallow")
  if me.runs > 0 then
    me.runs = me.runs - 1
    if not ahead(me) then me.runs, me.tired = 0, 60 end
    me.vx = me.runs > 66 and 0 or me.way * F.run           -- it ducks first: that is the warning
    if me.runs == 0 then me.tired = 60 end
  else
    if not ahead(me) then me.way = -me.way end
    me.vx = me.tired > 30 and 0 or me.way * F.speed
    local dx = hero and hero.x - me.x or 99
    if hero and hero.hp > 0 and me.tired <= 0 and math.abs(dx) < F.sees and math.abs(hero.y - me.y) < 1 and dx * me.way > 0 then
      me.runs = 86
      qge.play("chirr", { x = me.x, y = me.y, vary = 0.2 })
    end
  end
  local look = me.look
  look.flip = me.way < 0
  if me.runs > 66 then look.frame = 4 + (me.time // 5) % 2
  else look.frame = math.abs(me.vx) < 0.1 and 0 or (me.time // (me.runs > 0 and 3 or 8)) % 4 end
end

Beetle.on_touch = foe.touch

function Beetle.hurt(me, amount, from, state)
  if foe.hurt(me, amount, from, state, 0x8FA58CFF) then return end
  me.vx, me.vy, me.runs = from.x < me.x and 5 or -5, 3.5, 0
  me.way = from.x < me.x and -1 or 1
end

return Beetle
