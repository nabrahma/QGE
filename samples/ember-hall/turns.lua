-- Who may strike now. A foe asks for a turn before it comes near, and gives it back when it is done, hurt or gone.
-- So there are never more at once than a person can watch, however many are in the room.
local feel = require "feel"

local turns = {}
local FOES = { "husk", "spitter", "warden", "elder" }

-- Everybody who fights against the keeper.
function turns.foes()
  local all = {}
  for _, kind in ipairs(FOES) do
    for _, foe in ipairs(qge.things(kind)) do all[#all + 1] = foe end
  end
  return all
end

-- How many have a turn of this sort, "near" or "far".
function turns.taken(sort)
  local n = 0
  for _, foe in ipairs(turns.foes()) do
    if foe.turn_of == sort then n = n + 1 end
  end
  return n
end

function turns.ask(me, sort)
  if me.turn_of == "" and turns.taken(sort) < feel.turns[sort] then me.turn_of = sort end
  return me.turn_of == sort
end

-- Those who strike together come from different sides, or one hides the other. Says on which side of him the other one is who
-- has a turn: 1 or -1 when it is less than `apart` degrees away from me, seen from the keeper, and 0 when there is room enough.
function turns.crowded(me, keeper, apart)
  local mine = qge.turn_to(me.x - keeper.x, me.z - keeper.z)
  for _, foe in ipairs(turns.foes()) do
    if foe ~= me and foe.turn_of == "near" then
      local between = (qge.turn_to(foe.x - keeper.x, foe.z - keeper.z) - mine + 180) % 360 - 180
      if math.abs(between) < apart then return between >= 0 and 1 or -1 end
    end
  end
  return 0
end

function turns.give_back(me) me.turn_of = "" end

-- Two blows never begin at the same moment, or no step would lead out of both.
function turns.may_begin(state)
  if state.ticks - state.last_blow < feel.turns.gap then return false end
  state.last_blow = state.ticks
  return true
end

return turns
