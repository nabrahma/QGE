-- Two who strike together come from different sides, so that none hides behind the other. This bot runs in small circles and
-- measures the angle between them whenever a second one lifts its arm.
local all, pairs_seen = 0, 0

return function(state, tick)
  local keeper, up = qge.find("Keeper"), {}
  for _, husk in ipairs(qge.things("husk")) do
    if husk.doing == "announce" then up[#up + 1] = husk end
  end
  if #up == 2 and (up[1].time == 1 or up[2].time == 1) then
    local one, two = qge.turn_to(up[1].x - keeper.x, up[1].y - keeper.y), qge.turn_to(up[2].x - keeper.x, up[2].y - keeper.y)
    all, pairs_seen = all + math.abs((one - two + 180) % 360 - 180), pairs_seen + 1
  end
  if pairs_seen == 6 then
    if all / 6 < 75 then error(("they came only %.0f degrees apart"):format(all / 6)) end
    return "end"
  end
  return ("move %.2f %.2f"):format(qge.sin(tick * 2) / 2, -qge.cos(tick * 2) / 2)
end
