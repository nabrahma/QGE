-- Who may strike now. A foe asks for a turn before it comes near, and gives it back when it is done, hurt or gone.
-- So there are never more at once than a person can watch, however many are in the room.
local feel = require "feel"

local turns = {}
local FOES = { "husk" }

-- How many have a turn of this sort, "near" or "far".
function turns.taken(sort)
  local n = 0
  for _, kind in ipairs(FOES) do
    for _, foe in ipairs(qge.things(kind)) do
      if foe.turn_of == sort then n = n + 1 end
    end
  end
  return n
end

function turns.ask(me, sort)
  if me.turn_of == "" and turns.taken(sort) < feel.turns[sort] then me.turn_of = sort end
  return me.turn_of == sort
end

function turns.give_back(me) me.turn_of = "" end

-- Two blows never begin at the same moment, or no step would lead out of both.
function turns.may_begin(state)
  if state.ticks - state.last_blow < feel.turns.gap then return false end
  state.last_blow = state.ticks
  return true
end

return turns
