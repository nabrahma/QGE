-- An ember comes back when three hits of the staff have met somebody, not sooner. This bot throws one into the air, then it hits.
local hits, before = 0, {}

return function(state, tick)
  local keeper = qge.find("Keeper")
  if tick == 1 then return "aim 0 6; press special" end
  for _, husk in ipairs(qge.things("husk")) do
    if before[husk.id] and husk.hp < before[husk.id] then hits = hits + 1 end
    before[husk.id] = husk.hp
  end
  if tick > 30 then
    if hits < 3 and keeper.embers ~= 2 then error("an ember came back after " .. hits .. " hits") end
    if hits >= 3 then
      if keeper.embers ~= 3 then error("no ember came back after " .. hits .. " hits") end
      return "end"
    end
  end
  local husk = qge.nearest("husk", keeper)
  if not husk then return "move 0 0" end
  if husk:distance(keeper) < 2.2 then return ("move 0 0; aim %.2f %.2f; press attack"):format(husk.x, husk.z) end
  local dx, dz = keeper:way_to(husk)
  return ("move %.2f %.2f"):format(dx or 0, dz or 0)
end
