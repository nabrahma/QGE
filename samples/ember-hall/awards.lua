-- What a player can earn for good: it stays when he begins anew. The ids are the names that Steam would know them by.
local awards = {}

awards.list = {
  { id = "FIRST_ROOM", name = "A light in the dark", says = "Win your first fight" },
  { id = "UNTOUCHED", name = "Not a scratch", says = "Win a fight without a wound" },
  { id = "MANY_HITS", name = "One sweep", says = "Hurt three at once with one blow" },
  { id = "OLDEST", name = "Older than the hall", says = "Break the oldest warden", hidden = true },
  { id = "WARM_AGAIN", name = "The hall is warm again", says = "Light the great lamp" },
  { id = "NO_FALL", name = "Still standing", says = "Light the great lamp without falling once" },
}

-- In the tick after the last foe of a room fell. last: it was the last room, where the oldest warden is.
function awards.won(state, last)
  qge.achieve("FIRST_ROOM")
  if state.wounds == state.came_with then qge.achieve("UNTOUCHED") end
  if last then qge.achieve("OLDEST") end
end

-- The hall burns.
function awards.whole(state)
  qge.achieve("WARM_AGAIN")
  if state.falls == 0 then qge.achieve("NO_FALL") end
end

return awards
