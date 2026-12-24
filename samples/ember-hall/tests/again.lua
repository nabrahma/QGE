-- From the blow that ends it until he walks again: under three seconds, in the same room, with all candles and embers.
local feel = require "feel"
local fell, x

return function(state, tick)
  local keeper = qge.find("Keeper")
  if not fell then
    if keeper.hp <= 0 then fell = tick end
    return "move 0 0"
  end
  if tick - fell >= 180 then error("three seconds after his fall he does not walk yet") end
  if state.falls == 0 then return "move 0 0" end
  if state.room ~= feel.start.room or keeper.hp ~= feel.keeper.life or keeper.embers ~= feel.ember.most then
    error(("he stands in %s with %d candles and %d embers"):format(state.room, keeper.hp, keeper.embers))
  end
  x = x or keeper.x
  return keeper.x > x + 0.5 and "end" or "move 1 0"
end
