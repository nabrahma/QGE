local Hero = {
  model = "capsule", tint = "#3a7bd5", scale = { 0.8, 0.9, 0.8 },
  radius = 0.35, solid = true, team = 1, weight = 5,
  speed = 4.5, dash_speed = 16,
}

function Hero.on_spawn(me, state)
  me.hp, me.busy, me.dash = 100, 0, 0
end

function Hero.hurt(me, amount, from, state)
  if me.dash > 0 then return end
  me.hp = me.hp - amount
  me.flash_ticks = 6
  qge.play("hurt", { vary = 0.2 })
  if me.hp > 0 then return end
  qge.shake(0.4, 30)
  state.best = math.max(state.best, state.score)
  state.score, state.since = 0, 0
  me:remove()
end

function Hero.on_tick(me, state, input)
  me.busy = math.max(0, me.busy - 1)
  me.dash = math.max(0, me.dash - 1)
  me.ghost = me.dash > 0
  if input:pressed("dash") and me.dash == 0 and me.busy == 0 then
    me.dash = 9
    me.dash_x, me.dash_z = input.move_x, input.move_z
    if me.dash_x == 0 and me.dash_z == 0 then me.dash_x, me.dash_z = qge.direction(me.turn) end
  end
  if me.dash > 0 then
    me:move(me.dash_x * me.dash_speed / 60, me.dash_z * me.dash_speed / 60)
  elseif me.busy == 0 then
    me:move(input.move_x * me.speed / 60, input.move_z * me.speed / 60)
    if input.move_x ~= 0 or input.move_z ~= 0 then me:look_at(me.x + input.move_x, me.z + input.move_z) end
  end
  if input:pressed("attack") and me.busy == 0 then
    me.busy = 14
    qge.play("swing", { vary = 0.5, volume = 0.7 })
    me:look_at(input.aim_x, input.aim_z)
    local found = qge.hit(me, { distance = 2.2, width = 130 })
    for _, other in ipairs(found) do
      if other.hurt then other:hurt(12 + qge.random(6), me, state) end
    end
    if #found > 0 then
      qge.freeze(3)
      qge.shake(0.08, 8)
    end
  end
  if input:pressed("special") then
    local dx, dz = qge.direction(me.turn)
    qge.play("shot", { pitch = 1.2, vary = 0.3 })
    qge.spawn("arrow", me.x + dx, me.z + dz, { turn = me.turn, vx = dx * 18, vz = dz * 18, team = me.team, from = me })
  end
end

return Hero
