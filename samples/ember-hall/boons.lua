-- What he can choose between two rooms. Each line: its name, what it does in the player's words, and which numbers it adds to.
-- Whoever uses such a number asks boons.sum for it, so a new boon that only changes numbers is one line here.
local feel = require "feel"

local ALL = {
  { id = "swift", name = "Quick feet", says = "The dash goes farther, and the next one comes almost at once", dash_way = 0.9, dash_rest = -8 },
  { id = "fourth", name = "A fourth ember", says = "You can carry one ember more", embers = 1 },
  { id = "trail", name = "Burning steps", says = "The ground burns where you dashed", trail = 1 },
  { id = "staff", name = "Longer staff", says = "Every hit reaches farther", reach = 0.45 },
  { id = "hand", name = "Heavy hand", says = "The third hit wounds more and throws farther", damage = 1, push = 1 },
  { id = "candle", name = "One more candle", says = "One life more, and all of them burn again", life = 1 },
  { id = "wild", name = "Wild embers", says = "Embers burst and hurt everybody near", burst = 1.9 },
  { id = "breath", name = "Second breath", says = "When you are hurt, everybody near is thrown back", breath = 3.4 },
  { id = "warm", name = "Warm hands", says = "An ember comes back after two hits, not three", back = -1 },
}

local boons = {}

function boons.all() return ALL end

function boons.get(id)
  for _, boon in ipairs(ALL) do
    if boon.id == id then return boon end
  end
end

-- What all that he has adds to a number.
function boons.sum(state, what)
  local sum = 0
  for _, id in ipairs(state.boons) do sum = sum + (boons.get(id)[what] or 0) end
  return sum
end

function boons.life(state) return feel.keeper.life + boons.sum(state, "life") end
function boons.embers(state) return feel.ember.most + boons.sum(state, "embers") end

-- A hit of the row as it is with all that he has.
function boons.hit(state, row)
  local hit = {}
  for name, value in pairs(feel.hits[row]) do hit[name] = value end
  hit.reach = hit.reach + boons.sum(state, "reach")
  if hit.heavy then
    hit.damage, hit.push = hit.damage + boons.sum(state, "damage"), hit.push + boons.sum(state, "push")
  end
  return hit
end

-- Three that he does not have yet, by chance.
function boons.offer(state)
  local left, three = {}, {}
  for _, boon in ipairs(ALL) do
    local has = false
    for _, id in ipairs(state.boons) do has = has or id == boon.id end
    if not has then left[#left + 1] = boon.id end
  end
  while #three < 3 and #left > 0 do three[#three + 1] = table.remove(left, qge.random(#left)) end
  return three
end

return boons
