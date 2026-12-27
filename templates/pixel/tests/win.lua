-- A bot that plays from the start to the end. It is asked in every tick and answers with the words of a script. It may look at everything
-- and change nothing; what it remembers itself is in its own locals.
local TO = { cave = { 40, 7 }, shaft = { 54, 18 }, hall = { 81, 17 } }           -- where it goes in each room
local held = 0                                             -- ticks that it still holds the jump

return function(state, tick)
  if state.won then return "expect state.hp > 0; end" end
  local hero = qge.find("Hero")
  local to = TO[state.world.room]
  if state.world.room == "shaft" and not state.claws then to = { 45, -4 } end
  local way = to[1] > hero.x and 1 or -1
  if math.abs(to[1] - hero.x) < 0.6 and to[2] < hero.y - 1 and qge.land(hero.x, hero.y - 0.1) == "low" then
    return "move 0 -1; press jump"                         -- down through the platform
  end
  if state.world.room == "shaft" and state.claws and hero.y > 17 then way = 1 end
  local words = ("move %d 0; "):format(way)

  local foe = qge.nearest("crawler", hero, 2.6)
  if foe and math.abs(foe.y - hero.y) < 1 then
    if hero.striking <= 0 then return ("move %.1f 0; press attack"):format(foe.x > hero.x and 0.4 or -0.4) end
    return ("move %d 0"):format(foe.x > hero.x and -1 or 1)
  end

  held = held - 1
  local wall = qge.land(hero.x + way * 0.9, hero.y + 0.4) == "solid"
  if hero.on_ground and wall and held < -4 then held = 20
  elseif state.claws and hero.on_wall ~= 0 and not hero.on_ground and hero.vy < 0 and held < -4 then held = 20 end
  return words .. (held == 20 and "down jump" or held == 0 and "up jump" or "")
end
