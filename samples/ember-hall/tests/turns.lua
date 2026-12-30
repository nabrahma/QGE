-- Never more than two may strike at once from near, and two blows never begin together. This bot fights until six husks are in
-- the room, then it only runs in a circle and counts. Those who strike from afar are watched by win.lua.
local feel = require "feel"
local last, who, most, begun = -100, 0, 0, 0

-- Hits whoever is near, and runs when somebody lifts an arm. A bot cannot take this from win.lua next to it.
local function fight()
  local keeper, foe, far = qge.find("Keeper"), nil, 99
  for _, kind in ipairs { "husk", "spitter" } do
    local one = qge.nearest(kind, keeper)
    if one and one:distance(keeper) < far then foe, far = one, one:distance(keeper) end
  end
  if not foe then return "move 0 0" end
  local dx, dy = foe.x - keeper.x, foe.y - keeper.y
  if foe.kind == "husk" and foe.doing == "announce" and far < 3 then return ("move %.2f %.2f; press dash"):format(dy / far, -dx / far) end
  if far < 2.2 then return ("move 0 0; aim %.2f %.2f; press attack"):format(foe.x, foe.y) end
  dx, dy = keeper:way_to(foe)
  return ("move %.2f %.2f"):format(dx or 0, dy or 0)
end

return function(state, tick)
  local foes, near, far = 0, 0, 0
  for _, kind in ipairs { "husk", "spitter", "warden" } do
    for _, foe in ipairs(qge.things(kind)) do
      foes = foes + 1
      if foe.turn_of == "near" then near = near + 1 elseif foe.turn_of == "far" then far = far + 1 end
      if foe.doing == "announce" or foe.doing == "strike" then
        if foe.turn_of ~= (kind == "spitter" and "far" or "near") then error(kind .. " " .. foe.id .. " strikes without a turn") end
      end
      -- It began in the tick before this one. While time stands still, the same beginning is seen again.
      if foe.doing == "announce" and foe.time == 0 and not (foe.id == who and state.ticks == last) then
        if state.ticks - last < feel.turns.gap then error(("two blows begin %d ticks apart"):format(state.ticks - last)) end
        last, who, begun = state.ticks, foe.id, begun + 1
      end
    end
  end
  if near > feel.turns.near then error(near .. " have a turn from near") end
  if far > feel.turns.far then error(far .. " have a turn from afar") end
  if foes >= 6 then most = math.max(most, near) end
  if begun >= 8 and most == feel.turns.near then return "end" end
  if state.come.wave < 3 or state.come.sent < 6 then return fight() end
  return ("move %.2f %.2f"):format(qge.sin(tick * 2), -qge.cos(tick * 2))
end
