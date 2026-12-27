-- It walks on its ground, turns at walls and edges, and hurts whoever touches it.
local Crawler = {
  model = "sphere", tint = "#c8502d", scale = { 1.1, 0.8, 0.8 }, shadow = false,
  shape = "box", size = { 0.9, 1, 0.5 }, solid = true, ghost = true, team = 2,
  hp = 3, speed = 2, way = 1, stagger = 0, time = 0,
}

function Crawler.on_tick(me, state)
  me.time, me.stagger = me.time + 1, me.stagger - 1
  if me.stagger > 0 or not me.on_ground then return end
  if me.on_wall == me.way or not qge.land(me.x + me.way * 0.7, me.y - 0.3) then me.way = -me.way end
  me.vx = me.way * me.speed
  me.y = me.y
  me.roll = qge.sin(me.time * 12) * 8                      -- waddles
end

function Crawler.on_touch(me, other, state)
  if other.kind == "hero" then other:hurt(1, me, state) end
end

function Crawler.hurt(me, amount, from, state)
  me.hp, me.flash_ticks, me.stagger = me.hp - amount, 6, 16
  me.vx, me.vy = from.x < me.x and 6 or -6, 4
  qge.play("stamp", { x = me.x, y = me.y })
  qge.freeze(4)
  qge.shake(0.08, 8)
  qge.sparks { at = me, y = me.y + 0.4, count = 12, speed = 6 }
  if me.hp <= 0 then
    qge.sparks { at = me, y = me.y + 0.4, count = 30, speed = 5, size = 0.16, seconds = 0.7, color = 0xC8502DFF, cover = 1, glow = 0 }
    me:remove()
  end
end

return Crawler
