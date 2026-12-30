-- From one room to the next, and everything on the way that a careful bot never tries: he is wounded on purpose, falls on purpose
-- and presses E during the pause. tools/gates/ember_hall.py plays it in a copy with one husk and one spitter in each room, once as the
-- game is and once with all nine boons. In the game as it is there is nothing to test here.
local feel = require "feel"
local waves = require "waves"
local step, seen, began = "wounded", {}, 0

local function must(right, words, ...) if not right then error(words:format(...)) end end

local function to(keeper, other)
  local dx, dy = keeper:way_to(other)
  if not dx then dx, dy = qge.direction(qge.turn_to(other.x - keeper.x, other.y - keeper.y)) end
  return ("move %.2f %.2f"):format(dx, dy)
end

local function throw(at) return ("move 0 0; aim %.2f %.2f; press special"):format(at.x, at.y) end

-- The husk with the staff. The spitter with two embers, the second one when its own shots are in the air.
local function fight(keeper)
  local husk, spitter = qge.nearest("husk", keeper), qge.nearest("spitter", keeper)
  if husk and husk.doing ~= "arrive" then
    if husk:distance(keeper) > 1.9 then return to(keeper, husk) end
    return ("move 0 0; aim %.2f %.2f; press attack"):format(husk.x, husk.y)
  end
  if husk or not spitter or spitter.doing == "arrive" then return "move 0 0" end
  if not keeper:sees(spitter) or spitter:distance(keeper) > 9 then return to(keeper, spitter) end
  if spitter.hp <= feel.ember.damage and #qge.things("spit") == 0 then return "move 0 0" end
  if keeper.embers == 0 then return to(keeper, spitter) end
  return #qge.things("ember") == 0 and throw(spitter) or "move 0 0"
end

local STEPS = {}

function STEPS.wounded(state) return "move 0 0", (state.wounds > 0 or seen.all) and "fight" end

-- The last one falls while its shots fly. They must be gone, and he stays as he was until the lamp heals him.
function STEPS.fight(state, keeper)
  if not state.won then
    seen.shots = #qge.things("spit")
    return fight(keeper)
  end
  if not seen.hp then
    must(seen.shots > 0, "no shot was in the air when the last one fell")
    seen.hp = keeper.hp
  end
  must(#qge.things("spit") == 0, "%d shots still fly", #qge.things("spit"))
  if state.quiet < feel.lamp.wait + feel.lamp.fly then
    must(keeper.hp == seen.hp, "he had %d candles, and now %d before the lamp burns", seen.hp, keeper.hp)
  elseif state.quiet > feel.lamp.wait + feel.lamp.fly + 10 then
    must(seen.all or seen.hp < keeper.life, "he has no wound to heal")
    must(keeper.hp == math.min(keeper.life, seen.hp + 1), "the lamp burns, and he has %d candles after %d", keeper.hp, seen.hp)
    return "move 0 0", seen.all and "leave" or "offer"
  end
  return "move 0 0"
end

-- He stands in front of a gift. What he presses during the pause must not take it.
function STEPS.offer(state, keeper)
  must(state.open == 0, "the door is open, and he has not chosen")
  local gift = qge.nearest("gift", keeper)
  if not gift then return "move 0 0" end
  if gift:distance(keeper) > feel.gifts.near - 0.2 then return to(keeper, gift) end
  if gift.time < 30 then return "move 0 0" end
  return "move 0 0; press menu", "paused"
end

function STEPS.paused(state, _, ticks)
  if ticks == 10 then return "press use" end
  if ticks == 20 then
    must(state.paused, "no pause")
    return "press menu"
  end
  must(#state.boons == 0, "he took a boon during the pause")
  return nil, ticks == 40 and "take"
end

function STEPS.take(state)
  if #state.boons == 0 then return "press use" end
  must(#state.boons == 1 and state.open == 1, "he took one, has %d, and open is %d", #state.boons, state.open)
  seen.boon = state.boons[1]
  return nil, "leave"
end

function STEPS.leave(state, keeper)
  if state.room == "gallery" then return "move 0 0", seen.all and "end" or "fall" end
  must(state.room == "porch", "the porch leads to %s", state.room)
  must(#qge.things("gift") == 0, "there is something to choose")
  return state.open == 1 and to(keeper, qge.find("Door")) or "move 0 0"
end

-- He falls in the second room and begins it again, with what he had chosen.
function STEPS.fall(state, keeper)
  if state.falls == 0 then return "move 0 0" end
  must(state.room == "gallery", "he fell in the gallery and stands in %s", state.room)
  must(#state.boons == 1 and state.boons[1] == seen.boon, "he fell and lost his boon")
  must(keeper.hp == keeper.life and keeper.embers == keeper.most, "he begins again with %d candles and %d embers", keeper.hp, keeper.embers)
  return nil, "end"
end

return function(state, tick)
  if #waves.room(state).waves > 1 then return "end" end
  seen.all = #feel.start.boons == 9
  if tick - began > 2400 then error("the step '" .. step .. "' does not come to its end") end
  local move, next = STEPS[step](state, qge.find("Keeper"), tick - began)
  if next == "end" then return "end" end
  if next then step, began = next, tick end
  return move
end
