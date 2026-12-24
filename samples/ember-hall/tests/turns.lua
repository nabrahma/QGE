-- Never more than two may strike at once, and two blows never begin together. This bot kills until six are in the room, then
-- it only runs in a circle and counts.
local feel = require "feel"
local last, most, begun = -100, 0, 0

-- Hits whoever is near, and runs when somebody lifts an arm. A bot cannot take this from win.lua next to it.
local function fight()
  local keeper = qge.find("Keeper")
  local husk = qge.nearest("husk", keeper)
  if not husk then return "move 0 0" end
  local dx, dz, far = husk.x - keeper.x, husk.z - keeper.z, husk:distance(keeper)
  if husk.doing == "announce" and far < 3 then return ("move %.2f %.2f; press dash"):format(-dz / far, dx / far) end
  if far < 2.2 then return ("move 0 0; aim %.2f %.2f; press attack"):format(husk.x, husk.z) end
  dx, dz = keeper:way_to(husk)
  return ("move %.2f %.2f"):format(dx or 0, dz or 0)
end

return function(state, tick)
  local husks, mine = qge.things("husk"), 0
  for _, husk in ipairs(husks) do
    if husk.turn_of == "near" then mine = mine + 1 end
    if (husk.doing == "announce" or husk.doing == "strike") and husk.turn_of ~= "near" then error("husk " .. husk.id .. " strikes without a turn") end
    if husk.doing == "announce" and husk.time == 0 then    -- it began in the tick before this one
      if state.ticks - last < feel.turns.gap then error(("two blows begin %d ticks apart"):format(state.ticks - last)) end
      last, begun = state.ticks, begun + 1
    end
  end
  if mine > feel.turns.near then error(mine .. " have a turn") end
  if #husks == 6 then most = math.max(most, mine) end
  if begun >= 8 and most == feel.turns.near then return "end" end
  if state.come.wave < 3 or state.come.sent < 6 then return fight() end
  return ("move %.2f %.2f"):format(qge.sin(tick * 2), qge.cos(tick * 2))
end
