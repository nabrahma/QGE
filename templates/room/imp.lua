-- An enemy. It comes around the walls, says where it will strike, strikes, and rests.
-- Everything in this table can also stand in a scene file, for one thing alone. That is how the big one in the crypt is made.
local Imp = {
  model = "cone", tint = "#c8372d", scale = { 1.1, 1.3, 1.1 },
  radius = 0.35, solid = true, team = 2, drag = 8,
  hp = 3,
  speed = 3,                                               -- metres per second
  reach = 2,                                               -- metres: from here it strikes
  blow = 1.2,                                              -- metres around the light that its blow reaches
  windup = 38,                                             -- ticks from the light on the ground to the blow
  rest = 50,                                               -- ticks after a blow. Now is the time to strike back
  stagger = 24, push = 9,                                  -- ticks that a wound stops it, metres per second that it is pushed
  stop = 4, last_stop = 8,                                 -- ticks that time stands still when it is hit, and when it falls
  heavy = false,                                           -- a wound does not stop a heavy one
  wait = 45,                                               -- ticks until it moves. In a scene file: when it comes
}

local JUMP = 6                                             -- ticks before the blow in which it jumps on its light

local function strike(me)
  if me.light.gone then                                    -- it has struck
    me.light, me.wait = nil, me.rest
  elseif me.light.left > JUMP then
    me.pitch = -25                                         -- leans back
  else
    me.pitch = 35
    me:move((me.light.x - me.x) / 4, (me.light.z - me.z) / 4)
  end
end

function Imp.on_tick(me, state)
  me.pitch = 0
  if me.light then return strike(me) end
  me.wait = me.wait - 1
  local hero = qge.find("Hero")
  if me.wait > 0 or not hero or hero.hp <= 0 then return end
  if me:distance(hero) > me.reach or not me:sees(hero) then
    local dx, dz = me:way_to(hero)                         -- around the walls. nil when there is no way
    if dx then
      me:move(dx * me.speed / 60, dz * me.speed / 60)
      me.turn = qge.turn_to(dx, dz)
    end
  elseif #qge.things("mark") < 2 then                      -- never more than two at once, or nobody could win
    me:look_at(hero)
    me.light = qge.spawn("mark", hero.x, hero.z, { owner = me, mark_radius = me.blow, left = me.windup })
  end
end

function Imp.hurt(me, amount, from, state)
  local dx, dz = qge.direction(from.turn)
  me.hp, me.flash_ticks = me.hp - amount, 6
  me.vx, me.vz = dx * me.push, dz * me.push                -- `drag` ends it
  qge.play "stamp"
  qge.sparks { at = me, turn = from.turn, width = 100, speed = 7, count = 16 }
  if not me.heavy then me.light, me.wait = nil, me.stagger end
  if me.hp > 0 then
    qge.freeze(me.stop)                                    -- this is what makes a blow heavy
    qge.shake(0.06, 8)
  else
    qge.freeze(me.last_stop)
    qge.shake(0.15, 14)
    qge.sparks { at = me, count = 40, speed = 5, size = 0.16, seconds = 0.7, color = 0xC8372DFF, cover = 1, glow = 0 }
    qge.spawn("", me.x, me.z, { model = me.model, turn = me.turn, scale = { me.sx, me.sy, me.sz }, fade_ticks = 18,
      tint = "#ffd0c0e0", glow = 0.9, vx = dx * 5, vz = dz * 5 })                  -- its ghost, which flies on and fades
    me:remove()
  end
end

return Imp
