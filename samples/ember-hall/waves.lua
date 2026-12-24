-- Who comes, and when. One line for each room: waves one after the other, each a list of kinds, and the places where they rise.
local feel = require "feel"
local turns = require "turns"

local ROOMS = {
  porch = {
    waves = {
      { "husk", "husk" },
      { "husk", "husk", "spitter", "husk" },
      { "warden", "husk", "husk", "spitter", "husk" },
    },
    places = { { -6.5, -4 }, { 0, -5 }, { 6.5, -4 }, { -7.5, 1 }, { 7.5, 1 }, { -5, 4.5 }, { 5, 4.5 } },
  },
}

local waves = {}

function waves.new() return { wave = 1, sent = 0, wait = feel.waves.first, over = false } end

-- A place that is neither next to the keeper nor next to one who has just risen.
local function place(room)
  local keeper, free = qge.find("Keeper"), {}
  for _, at in ipairs(ROOMS[room].places) do
    local alone = keeper:distance(at[1], at[2]) > 4
    for _, foe in ipairs(turns.foes()) do alone = alone and foe:distance(at[1], at[2]) > 1.8 end
    if alone then free[#free + 1] = at end
  end
  if #free == 0 then return nil end
  return free[qge.random(#free)]
end

function waves.left() return #turns.foes() end

-- True in the tick in which the last one of the last wave is gone.
function waves.tick(state)
  local now = state.come
  if now.over then return false end
  local all = ROOMS[state.room].waves
  local wave = all[now.wave]
  now.wait = now.wait - 1
  if now.sent < #wave then
    if now.wait > 0 then return false end
    local at = place(state.room)
    if not at then return false end
    now.sent, now.wait = now.sent + 1, feel.waves.each
    qge.spawn(wave[now.sent], at[1], at[2])
  elseif waves.left() == 0 then
    if now.wave == #all then
      now.over = true
      return true
    end
    now.wave, now.sent, now.wait = now.wave + 1, 0, feel.waves.between
  end
  return false
end

-- Whether the one who falls now is the last of the room.
function waves.last(state)
  local now, all = state.come, ROOMS[state.room].waves
  return now.wave == #all and now.sent == #all[now.wave] and waves.left() == 1
end

return waves
