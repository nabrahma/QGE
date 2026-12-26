-- What makes a moment heavy: time that stands still or runs slowly, and the camera.
-- It goes on while the room stands still, for the on_tick of main.lua goes on, too.
local feel = require "feel"

local moment = {}

-- far: from how far the camera looks in this room, or nil for the usual.
function moment.new(far)
  far = far or feel.camera.distance
  return { stop = 0, slow = 0, kick_x = 0, kick_z = 0, close = 0, far = far, distance = far, red = 0, whole = false }
end

-- Time stands still for so many ticks.
function moment.stop(state, ticks)
  qge.freeze(ticks)
  state.now.stop = math.max(state.now.stop, ticks)
end

-- Then everything takes more than twice as long, until so many ticks are over.
function moment.slow(state, ticks)
  state.now.slow = math.max(state.now.slow, ticks)
end

-- The picture jumps along with a blow, and swings back and forth on its way.
function moment.kick(state, turn, metres)
  local x, z = qge.direction(turn)
  state.now.kick_x, state.now.kick_z = x * metres * feel.camera.kick, z * metres * feel.camera.kick
  qge.shake(metres, metres > 0.1 and 24 or 9, turn)
end

-- The last one of a room fell: the camera comes near and time is slow.
function moment.last(state)
  moment.stop(state, feel.camera.last_stop)
  moment.slow(state, feel.camera.last_slow)
  state.now.close = feel.camera.close_ticks
end

-- Once in every tick, before everything else. Says whether the room stands still in this one.
function moment.tick(state, input)
  local now, camera, room = state.now, feel.camera, qge.room()
  local still = now.stop > 0
  now.stop = math.max(0, now.stop - 1)
  now.red = math.max(0, now.red - 1)
  if not still and now.slow > 0 then                       -- it begins when time goes on again
    qge.slow(feel.camera.slow, now.slow)
    now.slow = 0
  end

  now.close = math.max(0, now.close - 1)
  local wanted = now.close > 0 and camera.close or now.whole and camera.whole or now.far
  now.distance = now.distance + (wanted - now.distance) * (now.close > 0 and 0.16 or now.whole and 0.02 or 0.05)
  room.camera_distance = now.distance

  local keeper = qge.find("Keeper")
  local x, z = (input.aim_x - keeper.x) * camera.lean, (input.aim_z - keeper.z) * camera.lean
  local far = qge.sqrt(x * x + z * z)
  if far > camera.lean_most then x, z = x / far * camera.lean_most, z / far * camera.lean_most end
  if keeper.hp <= 0 then x, z = 0, 0 end
  if now.whole then                                        -- the last picture shows the hall, wherever he stands
    local lamp, part = qge.find("Lamp"), (now.distance - now.far) / (camera.whole - now.far)
    x, z = (lamp.x - keeper.x) * camera.whole_x * part, (lamp.z + camera.whole_z - keeper.z) * camera.whole_x * part
  end
  if not still then now.kick_x, now.kick_z = now.kick_x * camera.kick_fades, now.kick_z * camera.kick_fades end
  room.camera_at_x, room.camera_at_z = x + now.kick_x, z + now.kick_z
  return still
end

return moment
