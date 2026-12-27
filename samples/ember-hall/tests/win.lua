-- A bot that plays like somebody who has understood the game, from the first room to the end: it steps out of the light before
-- the blow falls, out of the way of embers, throws its own at those who keep away, hits whoever stands nearest, chooses a boon
-- and goes on. It is asked in every tick, may look at everything and changes nothing. While it plays it watches who strikes.
local feel = require "feel"
local waves = require "waves"
local AGAIN = false                                        -- tools/gates/ember_hall.py says true: then it plays for ten minutes

local function go(dx, dz, more) return ("move %.2f %.2f"):format(dx, dz) .. (more or "") end

-- How far it is to the walls, for the rooms are not equally large.
local function free(x, z)
  return not qge.ray(x[1], x[2], x[1] + z[1] * 2.5, x[2] + z[2] * 2.5, { radius = 0.4, walls = true })
end

-- Away from (x, z). When a wall or a pit is there: along it, to the side with more room.
local function away(keeper, x, z, late)
  local dx, dz = keeper.x - x, keeper.z - z
  local far = math.max(0.1, qge.sqrt(dx * dx + dz * dz))
  dx, dz = dx / far, dz / far
  local here = { keeper.x, keeper.z }
  for _, way in ipairs { { dx, dz }, { dx * 0.7 - dz * 0.7, dz * 0.7 + dx * 0.7 }, { dx * 0.7 + dz * 0.7, dz * 0.7 - dx * 0.7 }, { -dz, dx }, { dz, -dx } } do
    if free(here, way) then return go(way[1], way[2], late and "; press dash") end
  end
  return go(-dx, -dz, "; press dash")                      -- through it, for there is no other way
end

-- The oldest warden: out of its way when it runs, and through its ring.
local function dodge_elder(keeper)
  for _, ring in ipairs(qge.things("ring")) do
    local far = ring:distance(keeper)
    if ring.fade_ticks == 0 and far > ring.mark_radius - 0.7 and far - ring.mark_radius < 0.75 then
      return go((ring.x - keeper.x) / far, (ring.z - keeper.z) / far, "; press dash")
    end
  end
  local elder = qge.things("elder")[1]
  if not elder then return end
  local far = elder:distance(keeper)
  if elder.doing == "announce" then
    local left = (elder.broken and feel.elder.quick or feel.elder.announce) - elder.time
    if left < 42 and far < feel.elder.reach + 0.8 then return away(keeper, elder.x, elder.z, left < 14) end
  elseif elder.doing == "run" or elder.doing == "aim" and elder.time > feel.elder.aim - 6 then
    local x, z = qge.direction(elder.turn)
    local dx, dz = keeper.x - elder.x, keeper.z - elder.z
    local ahead, beside = dx * x + dz * z, dx * z - dz * x
    if ahead > 0 and math.abs(beside) < 2.6 then
      local side = beside > 0 and 1 or -1
      if not free({ keeper.x, keeper.z }, { z * side, -x * side }) then side = -side end
      return go(z * side, -x * side, elder.doing == "run" and ahead < 5 and "; press dash")
    end
  end
end

-- What to do about the danger that is nearest in time, or nil.
local function dodge(keeper)
  local step = dodge_elder(keeper)
  if step then return step end
  for _, spit in ipairs(qge.things("spit")) do             -- a step to the side, a dash when it is close
    local x, z = qge.direction(spit.turn)
    local dx, dz = keeper.x - spit.x, keeper.z - spit.z
    local ahead, beside = dx * x + dz * z, dx * z - dz * x
    if ahead > 0 and ahead < 3.5 and math.abs(beside) < 0.9 then
      local side = beside > 0 and 1 or -1
      if not free({ keeper.x, keeper.z }, { z * side, -x * side }) then side = -side end
      return go(z * side, -x * side, ahead < 1.6 and "; press dash")
    end
  end
  for _, sort in ipairs { { "husk", feel.husk, 14, 7 }, { "warden", feel.warden, 34, 10 } } do
    for _, foe in ipairs(qge.things(sort[1])) do
      local left = sort[2].announce - foe.time
      if foe.doing == "announce" and left < sort[3] and foe:distance(keeper) < sort[2].reach + 0.8 then
        return away(keeper, foe.x, foe.z, left < sort[4])
      end
    end
  end
end

local function fight(keeper)
  local step = dodge(keeper)
  if step then return step end
  local spitter = qge.nearest("spitter", keeper, 9)
  if spitter and keeper.embers > 0 and keeper:sees(spitter) and spitter.doing ~= "arrive" then
    return ("move 0 0; aim %.2f %.2f; press special"):format(spitter.x, spitter.z)
  end
  local near, best = nil, 99
  for _, kind in ipairs { "husk", "spitter", "warden", "elder" } do
    local foe = qge.nearest(kind, keeper)
    if foe and foe:distance(keeper) - foe.radius < best then near, best = foe, foe:distance(keeper) - foe.radius end
  end
  if not near then return "move 0 0" end
  if best < 2 then return ("move 0 0; aim %.2f %.2f; press attack"):format(near.x, near.z) end
  local dx, dz = keeper:way_to(near)
  return go(dx or 0, dz or 0)
end

local function watch()
  local near, far = 0, 0
  for _, kind in ipairs { "husk", "spitter", "warden", "elder" } do
    for _, foe in ipairs(qge.things(kind)) do
      if foe.turn_of == "near" then near = near + 1 elseif foe.turn_of == "far" then far = far + 1 end
    end
  end
  if near > feel.turns.near or far > feel.turns.far then error(("%d have a turn from near and %d from afar"):format(near, far)) end
end

local ROOMS = { "porch", "gallery", "cistern", "chapel", "hearth" }
local way, wounds = {}, 0                                  -- the rooms that he saw, and his wounds when the last foe fell
local ends, asked = 0, false                               -- how often he came to the end, and whether he asked for a new game

local function must(right, words, ...) if not right then error(words:format(...)) end end

-- All rooms in their order, one boon for each door, and no danger once a room is won.
local function account(state)
  if state.room ~= way[#way] then
    way[#way + 1] = state.room
    must(state.room == ROOMS[#way], "room %d is %s", #way, state.room)
  end
  must(#state.boons == #way - 1 + state.open, "in %s, door open %d, he has %d boons", state.room, state.open, #state.boons)
  if not state.won then wounds = state.wounds return end
  must(state.wounds == wounds, "a wound in %s after the last foe fell", state.room)
  must(#qge.things("spit") + #qge.things("ring") == 0, "something still flies in %s after the last foe fell", state.room)
  must(state.quiet < 20 or #qge.things("sign") == 0, "a sign still lies on the ground in %s", state.room)
end

return function(state, tick)
  if asked and state.quiet == 0 then
    asked, way = false, {}
    if state.room ~= feel.start.room or #state.boons > 0 or state.wounds + state.falls > 0 then error("a new game begins with something from the old one") end
  end
  if AGAIN and tick >= 35900 then                          -- the engine stops in tick 36000, and he is not asked in every tick
    if ends == 0 then error("ten minutes, and he never came to the end") end
    return "end"
  end
  watch()
  account(state)
  local keeper = qge.find("Keeper")
  if state.quiet == 0 then return fight(keeper) end
  if not waves.room(state).next then                       -- the last room
    if state.quiet < 320 then return "move 0 0" end
    must(#way == #ROOMS, "he saw only %d rooms", #way)
    if not AGAIN then return "end" end
    if not asked then ends, asked = ends + 1, true end
    return "press use"
  end
  local goal = qge.nearest("gift", keeper) or state.open == 1 and qge.find("Door")
  if not goal then return "move 0 0" end
  if goal.kind == "gift" and goal:distance(keeper) < feel.gifts.near - 0.2 then return "move 0 0; press use" end
  local dx, dz = keeper:way_to(goal)
  if not dx then dx, dz = qge.direction(qge.turn_to(goal.x - keeper.x, goal.z - keeper.z)) end
  return go(dx, dz)
end
