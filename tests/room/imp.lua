local Imp = {
  model = "cone", tint = "#b03a2e", scale = { 0.6, 1.1, 0.6 },
  radius = 0.25, solid = true, team = 2, drag = 8,
  pace = 1, reach = 0.9,
}

function Imp.on_spawn(me, state)
  me.hp = me.hp or 25
  me.wait, me.windup = 0, 0
end

function Imp.hurt(me, amount, from, state)
  me.hp = me.hp - amount
  me.flash_ticks, me.wait, me.windup = 8, 20, 0
  local dx, dz = me.x - from.x, me.z - from.z
  local far = math.max(0.1, qge.sqrt(dx * dx + dz * dz))
  me.vx, me.vz = dx / far * 6, dz / far * 6
  qge.play("hit", { x = me.x, z = me.z, vary = 0.4 })
  qge.sparks { at = me, turn = qge.turn_to(dx, dz), width = 90, color = 0xFF6040FF }
  if me.hp <= 0 then
    state.score = state.score + 1
    me:remove()
  end
end

function Imp.on_tick(me, state, input)
  if me.wait > 0 then
    me.wait = me.wait - 1
    return
  end
  if not me.target or me.target.gone then me.target = qge.nearest("hero", me) end
  local hero = me.target
  if not hero then return end
  if me.windup > 0 then
    me.windup = me.windup - 1
    if me.windup == 0 then
      me.wait = 40
      if me:distance(hero) < me.reach + 0.3 then hero:hurt(4, me, state) end
    end
  elseif me:distance(hero) < me.reach then
    me.windup = 18
    me:look_at(hero)
  else
    local dx, dz = me:way_to(hero)
    if dx then
      me:move(dx * me.pace * 2 / 60, dz * me.pace * 2 / 60)
      me.turn = qge.turn_to(dx, dz)
    end
  end
end

return Imp
