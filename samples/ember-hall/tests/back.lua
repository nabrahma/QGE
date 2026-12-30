-- An ember comes back when three hits of the staff have met somebody, not sooner. This bot throws one into the air, then it hits.
local hits, before = 0, {}

return function(state, tick)
  local keeper = qge.find("Keeper")
  if tick == 1 then return "aim 0 -6; press special" end
  local now = {}
  for _, husk in ipairs(qge.things("husk")) do now[husk.id] = husk.hp end
  for id, hp in pairs(before) do                           -- who is gone was hit, too
    if (now[id] or 0) < hp then hits = hits + 1 end
  end
  before = now
  if tick > 30 then
    if hits < 3 and keeper.embers ~= 2 then error("an ember came back after " .. hits .. " hits") end
    if hits >= 3 then
      if keeper.embers ~= 3 then error("no ember came back after " .. hits .. " hits") end
      return "end"
    end
  end
  local husk = qge.nearest("husk", keeper)
  if not husk then return "move 0 0" end
  if husk:distance(keeper) < 2.2 then return ("move 0 0; aim %.2f %.2f; press attack"):format(husk.x, husk.y) end
  local dx, dy = keeper:way_to(husk)
  return ("move %.2f %.2f"):format(dx or 0, dy or 0)
end
