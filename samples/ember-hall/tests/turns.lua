-- Never more than two may strike at once, and two blows never begin together. This bot only runs in a circle and counts.
local feel = require "feel"
local last, most = -100, 0

return function(state, tick)
  local mine, begun = 0, 0
  for _, husk in ipairs(qge.things("husk")) do
    if husk.turn_of == "near" then mine = mine + 1 end
    if (husk.doing == "announce" or husk.doing == "strike") and husk.turn_of ~= "near" then error("husk " .. husk.id .. " strikes without a turn") end
    if husk.doing == "announce" and husk.time == 1 then begun = begun + 1 end
  end
  most = math.max(most, mine)
  if mine > feel.turns.near then error(mine .. " have a turn") end
  if begun > 1 then error(begun .. " blows begin in one tick") end
  if tick >= 1500 then
    if most < 2 then error("never two at once, so nothing was tested") end
    return "end"
  end
  return ("move %.2f %.2f"):format(qge.sin(tick * 2), qge.cos(tick * 2))
end
