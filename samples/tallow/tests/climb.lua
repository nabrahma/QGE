-- A bot that plays Tallow from the first room to the last bell, without going out once. It is asked in every tick and answers with the words of a
-- script. It knows the way as a list of places; to jump, to hold on to walls, to strike and to dodge it has to see for itself.
-- walk: along the floor, and a jump where it ends or a step comes. left, right: up the wall on that side, until he is so high. over: a wide gap, with
-- all that he can do. lift: onto the slab with this number. rest, strike: there, once.
local WAY = {
  { "nave", 32.5, 7 }, { "nave", 36, 10 }, { "nave", 61, 4 },
  { "crypt", 65.5, 2 }, { "crypt", 68.5, -1 }, { "crypt", 65.5, -4 }, { "crypt", 68, -10 }, { "crypt", 84, -10 }, { "crypt", 94, -9 }, { "crypt", 106, -8, "over" }, { "crypt", 109, -8 },
  { "cistern", 114, -8, "rest" }, { "cistern", 129, -6, "over" }, { "cistern", 133, 0, "lift", 2 }, { "cistern", 138, 0, "lift", 3 }, { "cistern", 143.5, -8, "over" }, { "cistern", 154, -8 },
  { "cistern", 156, 4.3, "right" }, { "cistern", 145, 4 }, { "cistern", 130, 4 }, { "cistern", 107, 4 },
  { "crypt", 100, 4 }, { "crypt", 77.2, 4, "strike" }, { "crypt", 71, 4 }, { "crypt", 62, 4, "over" }, { "crypt", 59, 4 },
  { "nave", 43.5, 7 }, { "nave", 40.6, 10 }, { "nave", 48, 21, "right" },
  { "tower", 48, 25, "right" }, { "tower", 50, 24, "rest" }, { "tower", 37, 26 }, { "tower", 34.6, 28 }, { "tower", 35.5, 31 }, { "tower", 37, 39.2, "right" }, { "tower", 38, 39 }, { "tower", 32, 50.4, "left" }, { "tower", 38.5, 50 },
  { "tower", 46, 50 }, { "tower", 50, 52 }, { "tower", 58, 57, "over" }, { "tower", 65, 57 },
  { "gallery", 70.8, 57 }, { "gallery", 84.5, 58, "over" }, { "gallery", 90, 57 }, { "gallery", 105, 59, "over" }, { "gallery", 111, 57, "rest" }, { "gallery", 117, 57 },
  { "bell", 126, 57 }, { "bell", 134, 57, "ringer" }, { "bell", 134, 57, "ring" },
}

local at, held, waits, done = 1, 0, 0, false
local was_x, was_z, was_room = 0, 0, ""

local function solid(x, z) return qge.land(x, z) == "solid" or qge.land(x, z) == "slope" end
local function floor_near(x, z)                            -- is there something to stand on, at most a metre down, and no thorns
  for _, thorns in ipairs(qge.things("thorns")) do
    if math.abs(x - thorns.x) < thorns.wide / 2 and z > thorns.z and z < thorns.z + 3 then return false end
  end
  for d = 0, 1 do if qge.land(x, z - 0.3 - d) then return true end end
  return false
end

local function jump(ticks)
  held = ticks or 24
  return "down jump"
end

local function strike(hero, foe)
  if hero.striking > 0 then return nil end
  local dx, dz = foe.x - hero.x, foe.z + foe.height / 2 - hero.z - 0.7
  if math.abs(dx) < 1.9 and math.abs(dz) < 1.4 then return ("move %.1f 0; press attack"):format(dx > 0 and 0.4 or -0.4) end
  if math.abs(dx) < 1.2 and dz > 0 and dz < 2.6 then return "move 0 1; press attack" end
end

local function foes(hero, state)
  for _, kind in ipairs { "moth", "beetle", "spitter", "drop" } do
    local foe = qge.nearest(kind, hero, 3)
    local words = foe and strike(hero, foe)
    if words then return words end
  end
  local foe = qge.nearest("beetle", hero, 2.4) or qge.nearest("spitter", hero, 2.4)
  if foe and hero.striking > 0 and math.abs(foe.z - hero.z) < 1 and hero.on_ground then      -- he is not ready yet: a step back
    return ("move %d 0"):format(foe.x > hero.x and -1 or 1)
  end
end

-- While he flies: strikes what is in front of him or above him, and goes on.
local function swat(hero, way)
  if hero.striking > 0 then return "" end
  for _, kind in ipairs { "moth", "beetle", "spitter", "drop" } do
    local foe = qge.nearest(kind, hero, 2.6)
    if foe then
      local dx, dz = (foe.x - hero.x) * way, foe.z + foe.height / 2 - hero.z - 0.7
      if dx > -0.4 and dx < 2.2 and math.abs(dz) < 1.5 then return "; press attack" end
    end
  end
  return ""
end

-- The ringer. Near him while he walks or is dizzy, over his waves, over himself when he runs, and never where a drop falls.
local function fight(hero, ringer)
  local side = hero.x > ringer.x and 1 or -1               -- on which side of him he is
  local far = math.abs(hero.x - ringer.x)
  local doing, press = ringer.doing, ""
  local ready = held < -4 and (hero.on_ground or hero.vz < 4 and hero.doubles > 0)
  if far < 3.3 and hero.striking <= 0 and doing ~= "dies" and hero.z < ringer.z + 3.4 then press = "; press attack" end
  for _, wave in ipairs(qge.things("wave")) do
    local dx = hero.x - wave.x
    if dx * wave.way > -0.5 and dx * wave.way < 2.6 and hero.on_ground and held < -4 then return "move 0 0; " .. jump(18) .. press end
  end
  for _, drop in ipairs(qge.things("drop")) do
    local dx = hero.x - drop.x
    if math.abs(dx) < 1.1 and drop.z > hero.z and drop.z < hero.z + 7 then return ("move %d 0"):format(dx > 0 and 1 or -1) .. press end
  end
  local room = side > 0 and 147 - hero.x or hero.x - 121   -- behind him
  if doing == "run" and ringer.time > 20 or doing == "leap" then
    if doing == "run" and far < 6.5 and ringer.time > 36 or doing == "leap" and room < 2 and far < 4 then      -- through under him, or over him
      if ready then press = press .. "; " .. jump(28) end
      return ("move %d 0"):format(-side) .. press
    end
    return ("move %d 0"):format(room > 1.5 and side or 0) .. press
  end
  if doing == "dies" then return "move 0 0" end
  local want = 2.7
  local way = far > want + 0.3 and -side or far < want - 0.3 and side or 0
  if way == 0 and hero.facing ~= -side then return ("move %.1f 0"):format(-side * 0.4) end
  return ("move %d 0"):format(way) .. (hero.facing == -side and press or "")
end

return function(state, tick)
  local hero = qge.find("Tallow")
  local t = state.world
  if state.falls > 0 then error(("he went out in %s, on the way to place %d"):format(t.room, at)) end
  if state.quiet == 260 then return "expect state.updraught == true; expect state.falls == 0; end" end
  if state.won or t.dark > 0 or not hero or hero.hp <= 0 then held = 0 return "move 0 0; up jump" end
  if WAY[at][1] ~= t.room then                             -- a new room, or he has fallen back into the last one
    local next_at = at
    while WAY[next_at] and WAY[next_at][1] ~= t.room do next_at = next_at + 1 end
    if not WAY[next_at] then
      next_at = at
      while WAY[next_at][1] ~= t.room do next_at = next_at - 1 end
    end
    at, waits, done = next_at, 0, false
  end
  if t.room == was_room and math.abs(hero.x - was_x) + math.abs(hero.z - was_z) > 3 then      -- thorns have sent him back: on from the place that is nearest
    local best = 1e9
    for i = at, 1, -1 do
      if WAY[i][1] ~= t.room then break end
      local much = math.abs(WAY[i][2] - hero.x) + 2 * math.abs(WAY[i][3] - hero.z)
      if WAY[i][4] ~= "rest" and much < best then at, best = i, much end
    end
  end
  was_x, was_z, was_room = hero.x, hero.z, t.room
  local to = WAY[at]
  local x, z, how = to[2], to[3], to[4] or "walk"
  waits = waits + 1
  if waits > (how == "ringer" and 6000 or 1500) then error(("he does not get to place %d, %s %s %s: he is at %.1f %.1f"):format(at, to[1], x, z, hero.x, hero.z)) end
  local function next_place() at, waits, done = at + 1, 0, false end

  held = held - 1
  local keys = held == 0 and "; up jump" or ""
  local way = x > hero.x and 1 or -1
  local far = math.abs(x - hero.x)

  if how == "ringer" then
    local ringer = qge.find("Ringer")
    if not ringer then next_place() return "move 0 0" .. keys end
    return fight(hero, ringer) .. keys
  end
  if how == "ring" and far < 0.6 then return "move 0 0" .. (tick % 30 == 0 and "; press use" or "") .. keys end

  if how == "left" or how == "right" then
    if hero.z >= z then next_place() return "move 0 0" .. keys end
    way = how == "left" and -1 or 1
    if hero.on_ground and (far < 1 or not floor_near(hero.x + way * 0.7, hero.z)) and held < -4 then keys = "; " .. jump(26)
    elseif hero.on_wall ~= 0 and not hero.on_ground and hero.vz < 1 and held < -4 then keys = "; " .. jump(18) end
    return ("move %d 0"):format(way) .. keys .. swat(hero, way)
  end

  if how == "lift" then
    local slab = qge.things("lift")[to[5]]
    local moth = hero.on_ground and qge.nearest("moth", hero, 3)
    local words = moth and strike(hero, moth)
    if words then return words .. keys end
    if hero.stands_on == slab then next_place() return "move 0 0" .. keys end
    if hero.on_ground then
      if slab.x - hero.x < 4.6 and slab.z < hero.z + 1.2 and slab.z > hero.z - 2.5 and held < -4 then return "move 1 0; " .. jump(20) end
      local edge = hero.stands_on and hero.stands_on.x + 0.9 or 130.6
      return ("move %.1f 0"):format(hero.x < edge - 0.2 and 0.6 or hero.x > edge + 0.2 and -0.6 or 0) .. keys
    end
    return ("move %d 0"):format(slab.x > hero.x + 0.2 and 1 or slab.x < hero.x - 0.2 and -1 or 0) .. keys .. swat(hero, hero.facing)
  end

  if how ~= "ringer" and (how ~= "over" or hero.on_ground) then
    local words = foes(hero, state)
    if words then return words .. keys end
  end

  if far < 0.5 and math.abs(hero.z - z) < 0.7 and hero.on_ground then
    if how == "rest" and not done then done = true return "move 0 0; press use" .. keys end
    if how == "rest" and waits < 1500 and hero.resting then next_place() return "move 0 0" .. keys end
    if how == "strike" and not done then done = true return "move -0.4 0; press attack" .. keys end
    next_place()
    return "move 0 0" .. keys
  end

  if how == "over" then
    if hero.on_ground then
      if held < -4 and (not floor_near(hero.x + way * 0.55, hero.z) or solid(hero.x + way * 0.9, hero.z + 0.4)) then keys = "; " .. jump(30) end
    elseif held < -1 and hero.vz < 2 and state.updraught and hero.doubles > 0 then keys = "; " .. jump(30)
    elseif held < 0 and hero.vz < 0 and state.draught and hero.dashes > 0 and far > 2.5 then keys = keys .. "; press dash" end
    return ("move %d 0"):format(far > 0.3 and way or 0) .. keys .. swat(hero, way)
  end

  -- walking
  if z < hero.z - 1 and far < 1.6 and hero.on_ground and qge.land(hero.x, hero.z - 0.1) == "low" then return "move 0 -1; press jump" end
  if hero.on_ground and held < -4 then
    local gap = z > hero.z - 2 and far > 1 and not floor_near(hero.x + way * 0.6, hero.z)
    local up = z > hero.z + 0.5 and far < 2.5 and not solid(hero.x, hero.z + 2.2) and not solid(hero.x, hero.z + 3)
    if gap or up or solid(hero.x + way * 0.9, hero.z + 0.4) then keys = "; " .. jump(24) end
  end
  return ("move %.1f 0"):format(far < 0.3 and 0 or far < 1 and way * 0.6 or way) .. keys
end
