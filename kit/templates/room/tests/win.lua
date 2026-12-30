-- A bot that plays from the start to the end: it runs from marks, strikes who is near, and walks out of the door.
-- It is asked in every tick and answers with the words of a script. It may look at everything and change nothing.
local function walk(dx, dy)
  return ("move %.2f %.2f"):format(dx, dy)
end

return function(state, tick)
  if state.over then return "expect state.falls == 0; end" end
  local hero = qge.find("Hero")
  local mark, imp = qge.nearest("mark", hero, 2.6), qge.nearest("imp", hero)
  if mark and hero:distance(mark) < mark.mark_radius + 0.5 then
    local dx, dy = hero.x - mark.x, hero.y - mark.y
    local far = math.max(0.1, qge.sqrt(dx * dx + dy * dy))
    return walk(dx / far, dy / far) .. (mark.left < 8 and "; press dash" or "")
  end
  if not imp then
    local dx, dy = hero:way_to(qge.nearest("door", hero))
    return walk(dx or 0, dy or 1)
  end
  if hero:distance(imp) < 2 then
    return ("move 0 0; aim %.2f %.2f; press attack"):format(imp.x, imp.y)
  end
  local dx, dy = hero:way_to(imp)
  return walk(dx or 0, dy or 0)
end
