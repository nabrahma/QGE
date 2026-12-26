-- Plays all three visitors as a careful person does: takes both papers, turns the page, compares, stamps and gives them back.
local step, seen, wait = 1, 0, 0
local TODAY = 12

local function decide()                                  -- only from what lies on the desk and stands in the window
  local v = require("visitors")[seen]
  local day, month = v.till:match("(%d+) (%a+)")
  return v.face == v.photo and v.name == v.permit and month == "JUNE" and tonumber(day) >= TODAY and "admitted" or "refused"
end

return function(state, tick)
  if state.phase == "over" then return "expect state.right == 3; expect state.notices == 0; expect drawn \"3 of 3\"; end" end
  if state.phase ~= "desk" then return end
  if state.visitor ~= seen then seen, step, wait = state.visitor, 1, 25 end
  if wait > 0 then wait = wait - 1 return end
  local passport, permit = qge.paper(state.passport), qge.paper(state.permit)
  local now = step
  step, wait = step + 1, 12
  if now == 1 then return ("drag %d %d 860 780 15"):format(passport.x, passport.y) end
  if now == 2 then return ("drag %d %d 1560 780 15"):format(permit.x, permit.y) end
  if now == 3 then return ("click %d %d"):format(passport.x, passport.y) end
  if now == 4 then
    if passport.page ~= 2 then error "the page did not turn" end
    return "key " .. (decide() == "admitted" and 1 or 2)
  end
  if now == 5 then return ("click %d %d right"):format(passport.x, passport.y) end
  if now == 6 then return ("expect state.verdict == %q; drag %d %d 1080 420 15"):format(decide(), permit.x, permit.y) end
  if now == 7 then return ("drag %d %d 860 420 15"):format(passport.x, passport.y) end
end
