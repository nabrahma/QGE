-- Nothing hurts him in a dash. This bot waits in the light until the last moment and dashes at the husk, so that he is still
-- inside when the blow falls. After three such blows it is content.
local feel = require "feel"
local blows, hp, dashed = 0, feel.keeper.life, false

return function(state, tick)
  local keeper = qge.find("Keeper")
  if (dashed or keeper.doing == "dash") and keeper.hp < hp then error("he was hurt in the dash") end
  hp, dashed = keeper.hp, keeper.doing == "dash"
  if keeper.hp <= 0 then error("he fell after only " .. blows .. " blows") end
  for _, husk in ipairs(qge.things("husk")) do
    local far = husk:distance(keeper)
    if husk.doing == "strike" and husk.time == 1 and dashed and far < feel.husk.reach then blows = blows + 1 end
    if husk.doing == "announce" and husk.time == feel.husk.announce - 1 and far < feel.husk.reach then
      return ("move %.2f %.2f; press dash"):format((husk.x - keeper.x) / far, (husk.z - keeper.z) / far)
    end
  end
  return blows >= 3 and "end" or "move 0 0"
end
