-- The last one of a room fell, and in the same tick the danger is over: every shot and every ring becomes sparks, the signs on the
-- ground go, and nothing hurts him until the next room begins, for Keeper.hurt asks state.won. Nobody dies of a won fight.
return function(state)
  state.won = true
  for _, spit in ipairs(qge.things("spit")) do
    qge.sparks { at = spit, y = 0, count = 30, speed = 3, up = 3, gravity = 3, size = 0.16, seconds = 0.8, color = spit.tint }
    spit:remove()
  end
  for _, ring in ipairs(qge.things("ring")) do
    for turn = 0, 350, 10 do                               -- all along the ring, or it would vanish in the middle of the room
      local x, z = qge.direction(turn)
      qge.sparks { x = ring.x + x * ring.mark_radius, z = ring.z + z * ring.mark_radius, y = 0.1, count = 3, speed = 1.5, up = 2.5, gravity = 3, seconds = 0.8, color = 0xFF7A38FF }
    end
    ring:remove()
  end
  for _, sign in ipairs(qge.things("sign")) do
    if sign.fade_ticks == 0 then sign.fade_ticks = 6 end
  end
end
