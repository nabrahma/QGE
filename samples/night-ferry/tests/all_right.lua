-- Somebody who looks closely. What is printed on the papers comes from the list, so there he sees what does not fit; he never reads `wrong`.
local QUEUE = require "queue"
return function(state)
  if state.phase == "over" then
    if state.right ~= #QUEUE then error("only " .. state.right .. " right") end
    return "end"
  end
  if state.phase ~= "look" or state.ticks < 40 then return end
  local one = QUEUE[state.place]
  local fine = not one.photo and not one.ticket_name and not one.day and not one.good_until
  local ticket = qge.paper(state.ticket)
  if state.ticks == 40 then return "key " .. (fine and 1 or 2) end
  if state.ticks == 50 then return ("click %d %d right"):format(ticket.x + 180, ticket.y + 20) end
end
