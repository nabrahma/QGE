-- An enemy. It comes around the walls, says where it will strike, strikes, and rests.
-- The big one in the second room is the same kind: its scene file gives it other numbers.
local Imp = {
  model = "cone", tint = "#c8372d", scale = { 1.1, 1.3, 1.1 }, radius = 0.35,
  solid = true, team = 2, drag = 8,
  hp = 3,
  speed = 3,                                               -- metres per second
  reach = 2,                                               -- metres: this near it strikes
  blow = 1.2,                                              -- metres: how far its blow goes around the mark
  windup = 38,                                             -- ticks between the light on the ground and the blow
  rest = 50,                                               -- ticks after a blow. Now is the time to strike back
  stagger = 24,                                            -- ticks that a wound stops it
  heavy = false,                                           -- a heavy one goes on when it is hurt
  wait = 45,                                               -- ticks it still stands still. More of them in a scene: it comes later
}

local function drop_mark(me)
  if me.mark and not me.mark.gone then me.mark:remove() end
  me.mark = nil
end

function Imp.on_tick(me, state)
  me.pitch = 0
  if me.mark then
    if me.mark.gone then                                   -- it has struck
      me.mark, me.wait = nil, me.rest
    elseif me.mark.left > 6 then
      me.pitch = -25                                       -- leans back
    else
      me.pitch = 35                                        -- and jumps on the mark
      me:move((me.mark.x - me.x) / 4, (me.mark.z - me.z) / 4)
    end
    return
  end
  if me.wait > 0 then
    me.wait = me.wait - 1
    return
  end
  local hero = qge.find("Hero")
  if hero.hp <= 0 then return end
  if me:distance(hero) > me.reach or not me:sees(hero) then
    local dx, dz = me:way_to(hero)                         -- around the walls. nil when there is no way
    if dx then
      me:move(dx * me.speed / 60, dz * me.speed / 60)
      me.turn = qge.turn_to(dx, dz)
    end
  elseif #qge.things("mark") < 2 then                      -- never more than two at once, or nobody can win
    me:look_at(hero)
    me.mark = qge.spawn("mark", hero.x, hero.z, { size_of_blow = me.blow, left = me.windup })
  end
end

function Imp.hurt(me, amount, from, state)
  local dx, dz = qge.direction(from.turn)
  me.hp, me.flash_ticks = me.hp - amount, 6
  qge.play "stamp"
  qge.sparks { at = me, turn = from.turn, width = 100, speed = 7, count = 16 }
  if me.hp <= 0 then
    qge.sparks { at = me, count = 40, speed = 5, size = 0.16, seconds = 0.7, color = 0xC8372DFF, cover = 1, glow = 0 }
    qge.freeze(8)
    qge.shake(0.15, 14)
    me:remove()
    return
  end
  qge.freeze(4)                                            -- time stops for a moment: this is what makes a blow heavy
  qge.shake(0.06, 8)
  me.vx, me.vz = dx * 9, dz * 9
  if not me.heavy then
    drop_mark(me)
    me.wait = me.stagger
  end
end

function Imp.on_remove(me)
  drop_mark(me)
end

return Imp
