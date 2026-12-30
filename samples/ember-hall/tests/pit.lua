-- Nothing throws him about. When the room is won he waits where a gift will appear, then he runs and dashes without a plan, across
-- pits, benches and the lamp and against walls. While he walks he must not move farther in a tick than he can walk.
-- tools/gates/ember_hall.py plays this in the cistern and in the chapel, with one husk and many lives.
local feel = require "feel"
local waves = require "waves"
local STEP = feel.keeper.speed / 60 + 0.02
local x, y, was, over = nil, nil, "walk", false
local across, short, turn, waited = 0, 0, 0, false

-- Whether his middle is over something low.
local function above_low(keeper)
  for _, kind in ipairs { "pit", "bench", "lamp" } do
    for _, low in ipairs(qge.things(kind)) do
      if math.abs(keeper.x - low.x) < low.sx / 2 - 0.15 and math.abs(keeper.y - low.y) < low.sy / 2 - 0.15 then return true end
    end
  end
end

return function(state, tick)
  if state.room ~= "cistern" and state.room ~= "chapel" or #waves.room(state).waves > 1 then return "end" end
  local keeper = qge.find("Keeper")
  if not state.won then
    local husk = qge.nearest("husk", keeper)
    if not husk then return "move 0 0" end
    if husk:distance(keeper) < 1.9 then return ("move 0 0; aim %.2f %.2f; press attack"):format(husk.x, husk.y) end
    local dx, dy = keeper:way_to(husk)
    return ("move %.2f %.2f"):format(dx or 0, dy or 0)
  end
  if was == "walk" and keeper.doing == "walk" and x then
    local far = qge.sqrt((keeper.x - x) ^ 2 + (keeper.y - y) ^ 2)
    if far > STEP then error(("he was thrown %.2f metres, from %.2f %.2f to %.2f %.2f"):format(far, x, y, keeper.x, keeper.y)) end
  end
  if keeper.doing == "dash" then over = over or above_low(keeper) end
  if was == "dash" and keeper.doing ~= "dash" then
    if above_low(keeper) then error("a dash ended in something low") end
    if over then across = across + 1 elseif keeper.leap < feel.keeper.dash_way - 0.05 then short = short + 1 end
    over = false
  end
  x, y, was = keeper.x, keeper.y, keeper.doing
  if state.quiet < feel.gifts.after + 20 then
    local door = qge.find("Door")
    local dx, dy = door.x - x, door.y - 2.6 - y
    local far = qge.sqrt(dx * dx + dy * dy)
    if far < 0.1 then waited = true return "move 0 0" end
    return ("move %.2f %.2f"):format(dx / math.max(far, 1), dy / math.max(far, 1))
  end
  if not waited then error("he was not in time where the gift appears") end
  if across >= 40 and short >= 5 then return "end" end
  if tick > 20000 then error(("only %d dashes went across and %d stopped at an edge"):format(across, short)) end
  if tick % 9 == 0 then turn = qge.random(360) end
  local dx, dy = qge.direction(turn)
  return ("move %.2f %.2f"):format(dx, dy) .. (tick % 27 == 0 and "; press dash" or "")
end
