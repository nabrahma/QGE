-- The rules of the last fight, one after the other. In the game as it is he begins in the porch, and there is nothing to test:
-- tools/gates/ember_hall.py plays this from the last room on, with so many lives that he need not dodge.
local feel = require "feel"
local my = feel.elder
local step, seen, began = "others", {}, 0

local function must(right, words, ...) if not right then error(words:format(...)) end end

local function away(keeper, from)
  local far = math.max(0.1, from:distance(keeper))
  return ("move %.2f %.2f"):format((keeper.x - from.x) / far, (keeper.z - from.z) / far)
end

local function to(keeper, foe)
  local dx, dz = keeper:way_to(foe)
  return ("move %.2f %.2f"):format(dx or 0, dz or 0)
end

local function hit(keeper, foe)
  if foe:distance(keeper) - foe.radius > 1.6 then return to(keeper, foe) end
  return ("move 0 0; aim %.2f %.2f; press attack"):format(foe.x, foe.z)
end

-- Each gives what to do, and the name of the next step when it has seen enough.
local STEPS = {}

function STEPS.others(_, keeper, elder)
  if elder and elder.doing == "walk" then return "move 0 0", "run" end
  local foe = qge.nearest("husk", keeper) or qge.nearest("spitter", keeper)
  return foe and hit(keeper, foe) or "move 0 0"
end

-- Whoever stays away is run down. He goes aside, it meets the wall, and that costs it `dazed` ticks.
function STEPS.run(_, keeper, elder)
  must(not elder.broken, "it broke with %d of %d", elder.hp, my.life)
  if elder.doing == "run" then seen.ran = true end
  if elder.doing == "dazed" then seen.dazed = elder.time end
  if elder.doing == "walk" and seen.dazed then
    must(seen.ran, "it was dazed and never ran")
    if seen.dazed == my.dazed - 1 then return "move 0 0", "half" end
    seen.dazed = nil                                       -- this one did not reach a wall
  end
  if elder.doing == "run" or elder.doing == "aim" and elder.time > my.aim then
    local x, z = qge.direction(elder.turn)
    return ("move %.2f %.2f"):format(z, -x)
  end
  return elder:distance(keeper) < 7 and away(keeper, elder) or "move 0 0"
end

function STEPS.half(_, keeper, elder)
  must(elder.broken == (elder.hp <= my.life / 2), "it has %d of %d and broken is %s", elder.hp, my.life, elder.broken)
  must(elder.broken or #qge.things("ring") == 0, "a ring before it broke")
  if not elder.broken then return hit(keeper, elder) end
  must(elder.doing == "call", "it broke and does not call but %s", elder.doing)
  return "move 0 0", "called"
end

function STEPS.called(_, keeper, elder)
  local husks = #qge.things("husk")
  if elder.doing == "call" then return "move 0 0" end
  seen.called = seen.called or husks
  must(seen.called == my.calls, "%d came when it called", seen.called)
  if husks > 0 then return hit(keeper, qge.nearest("husk", keeper)) end
  return "move 0 0", #qge.things("ring") == 0 and "stand"
end

-- Near until the shield goes up, then out of its reach, and the ring comes. `dash` says whether he goes through it.
local function ring(keeper, elder, dash)
  local one = qge.things("ring")[1]
  if not one or one.fade_ticks > 0 then
    seen.hp = keeper.hp
    if elder.doing == "announce" then return elder:distance(keeper) < 6.5 and away(keeper, elder) or "move 0 0" end
    return elder:distance(keeper) > my.near and to(keeper, elder) or "move 0 0"
  end
  local far = one:distance(keeper)
  if one.mark_radius > far + 1 then return "move 0 0", seen.hp - keeper.hp end
  if dash and far - one.mark_radius < 0.6 then
    return ("move %.2f %.2f; press dash"):format((one.x - keeper.x) / far, (one.z - keeper.z) / far)
  end
  return "move 0 0"
end

function STEPS.stand(_, keeper, elder)
  local move, lost = ring(keeper, elder, false)
  must(not lost or lost == 1, "a ring went over him and took %d", lost)
  return move, lost and "fade"
end

function STEPS.fade() return "move 0 0", #qge.things("ring") == 0 and "dash" end

function STEPS.dash(_, keeper, elder)
  local move, lost = ring(keeper, elder, true)
  must(not lost or lost == 0, "he dashed through a ring and lost %d", lost)
  return move, lost and "again"
end

-- After a while it calls once more. Whoever is there when it falls, falls with it, and the room is quiet.
function STEPS.again(state, keeper, elder)
  if not elder then
    must(seen.husks > 0, "nobody was there to fall with it")
    must(#qge.things("husk") == 0, "%d still stand", #qge.things("husk"))
    return "move 0 0", "peace"
  end
  seen.husks, seen.wounds = #qge.things("husk"), state.wounds
  local lifted = false                                     -- it falls while a husk lifts its arm, and that sign has to go, too
  for _, husk in ipairs(qge.things("husk")) do lifted = lifted or husk.doing == "announce" and husk.time < 15 end
  if elder.hp <= 2 and not lifted then return "move 0 0" end
  return hit(keeper, elder)
end

function STEPS.peace(state)
  must(state.won and #qge.things("ring") == 0, "it fell, and the danger is not over")
  must(state.wounds <= seen.wounds + 1, "a wound after its fall")                     -- the one may be from the tick before
  must(state.quiet < 20 or #qge.things("sign") == 0, "a sign still lies on the ground")
  return "move 0 0", state.quiet > 60 and "end"
end

return function(state, tick)
  if state.room ~= "hearth" then return "end" end
  if tick - began > 2400 then error("the step '" .. step .. "' does not come to its end") end
  local move, next = STEPS[step](state, qge.find("Keeper"), qge.things("elder")[1])
  if next == "end" then return "end" end
  if next then step, began = next, tick end
  return move
end
