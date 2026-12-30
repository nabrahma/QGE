-- One test for each boon that he has from the beginning. In the game as it is he has none, and there is nothing to test:
-- tools/gates/ember_hall.py plays this once for each, with its name in feel.start.
local boons = require "boons"
local feel = require "feel"
local seen = {}                                            -- what a test keeps in mind

local function at(foe, press) return ("move 0 0; aim %.2f %.2f; press %s"):format(foe.x, foe.y, press) end
local function to(keeper, foe)
  local dx, dy = keeper:way_to(foe)
  return ("move %.2f %.2f"):format(dx or 0, dy or 0)
end
local function must(right, words, ...) if not right then error(words:format(...)) end end

local TESTS = {}

function TESTS.swift(state, tick, keeper)
  if tick == 1 then return "aim 8 -3; move 1 0" end
  if tick == 5 then seen.x = keeper.x return "move 1 0; press dash" end
  if tick == 17 then
    must(keeper.doing == "walk" and keeper.x - seen.x > feel.keeper.dash_way + 0.6, "the dash went only %.2f metres", keeper.x - seen.x)
  end
  if tick == 21 then return "move -1 0; press dash" end    -- without the boon it is ready only in tick 29
  if tick >= 24 then
    must(keeper.doing == "dash", "the next dash does not come at once")
    return "end"
  end
end

function TESTS.fourth(state, tick, keeper)
  must(keeper.most == 4, "he can carry %d", keeper.most)
  if tick % 25 == 5 then return "aim 6 -3; press special" end
  if tick == 115 then
    must(keeper.embers == 0, "%d embers are left after four", keeper.embers)
    return "end"
  end
end

-- He waits until a husk is near and dashes through it. He never hits, so only the ground can have hurt it.
function TESTS.trail(state, tick, keeper)
  for _, husk in ipairs(qge.things("husk")) do
    if husk.hp < feel.husk.life then return "end" end
  end
  must(tick < 1200, "nobody was burnt")
  local husk = qge.nearest("husk", keeper, 2.2)
  if husk and husk.doing ~= "arrive" then return to(keeper, husk) .. "; press dash" end
end

-- Those who rise stand still, so the distance is exact.
function TESTS.staff(state, tick, keeper)
  if seen.husk then
    must(tick < seen.tick + 12, "a hit from %.2f metres does not reach", seen.far)
    return (seen.husk.gone or seen.husk.hp < feel.husk.life) and "end" or "move 0 0"
  end
  local husk = qge.nearest("husk", keeper)
  if not husk then return "move -0.7 0.7" end
  local far = husk:distance(keeper)
  if husk.doing == "arrive" and far > 3 and far < 3.2 then
    seen.husk, seen.tick, seen.far = husk, tick, far
    return at(husk, "attack")
  end
  if far < 3 then return ("move %.2f %.2f"):format((keeper.x - husk.x) / far * 0.5, (keeper.y - husk.y) / far * 0.5) end
  return to(keeper, husk)
end

-- Two hits into the air, the third one meets a whole husk: three of its four lives are gone.
function TESTS.hand(state, tick, keeper)
  if seen.husk then
    must(tick < seen.tick + 60, "the third hit met nobody")
    if seen.husk.hp == feel.husk.life then return "move 0 0" end
    must(seen.husk.hp == 1, "the third hit left it %d lives", seen.husk.hp)
    return "end"
  end
  local husk = qge.nearest("husk", keeper)
  if tick < 40 or not husk then return "move 0 0" end
  local far = husk:distance(keeper)
  if keeper.doing == "hit" then return "move 0 0" end
  if keeper.row == 2 and keeper.open > 0 and far < 2.6 then
    seen.husk, seen.tick = husk, tick
    return at(husk, "attack")
  end
  if far < 4.6 and not (keeper.row == 2 and keeper.open > 0) then
    return ("move 0 0; aim %.2f %.2f; press attack"):format(2 * keeper.x - husk.x, 2 * keeper.y - husk.y)
  end
  return "move 0 0"
end

function TESTS.candle(state, tick, keeper)
  must(keeper.life == feel.keeper.life + 1 and keeper.hp == keeper.life, "%d of %d candles burn", keeper.hp, keeper.life)
  return "end"
end

-- The ember takes two of its lives and the burst one more.
function TESTS.wild(state, tick, keeper)
  local husk = qge.nearest("husk", keeper)
  if seen.husk then
    must(tick < seen.tick + 60, "the ember met nobody")
    if seen.husk.hp == feel.husk.life then return "move 0 0" end
    must(seen.husk.hp == 1, "ember and burst left it %d lives", seen.husk.hp)
    return "end"
  end
  if husk and husk.doing == "walk" and husk:distance(keeper) < 5 and husk:sees(keeper) then
    seen.husk, seen.tick = husk, tick
    return at(husk, "special")
  end
end

function TESTS.breath(state, tick, keeper)
  must(tick < 900, "nobody hurt him")
  if keeper.hp == feel.keeper.life then return end
  for _, husk in ipairs(qge.things("husk")) do
    must(husk.doing == "hurt" or husk:distance(keeper) > 3.4, "a husk next to him still stands")
  end
  return "end"
end

function TESTS.warm(state, tick, keeper)
  if tick == 1 then return "aim 0 -6; press special" end
  local now = {}
  for _, husk in ipairs(qge.things("husk")) do now[husk.id] = husk.hp end
  for id, hp in pairs(seen.hp or {}) do
    if (now[id] or 0) < hp then seen.hits = (seen.hits or 0) + 1 end
  end
  seen.hp = now
  if (seen.hits or 0) >= 2 then
    must(keeper.embers == 3, "no ember came back after two hits")
    return "end"
  end
  local husk = qge.nearest("husk", keeper)
  if not husk then return end
  return husk:distance(keeper) < 2.2 and at(husk, "attack") or to(keeper, husk)
end

return function(state, tick)
  local id = state.boons[1]
  if not id then
    for _, boon in ipairs(boons.all()) do must(TESTS[boon.id], "there is no test for the boon %s", boon.id) end
    return "end"
  end
  return TESTS[id](state, tick, qge.find("Keeper")) or "move 0 0"
end
