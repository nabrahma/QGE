-- A world of many rooms: whoever runs out of one comes into the next, and what was taken, opened or beaten stays so. `qge add rooms`
-- put this file here, and it is yours.
--
-- There is nothing to connect. Give the land of every room its own place in the world, `at` in [land] of its scene, so that the rooms lie next
-- to each other as in a real house. Where one ends and he goes on, the room that lies there is opened, and he is at the same place in it.
--
--   local rooms = require "rooms"
--   local WORLD = rooms { "nave", "shaft", "crypt" }                            -- scenes/nave.scene and so on. The first is where a new game begins
--   new_state   { world = WORLD.new() }                                         -- WORLD.new("crypt") begins there, for a test
--   on_start    WORLD.start(state.world)                                        -- game.scene stays the first room
--   on_tick     if WORLD.tick(state.world, qge.find "Hero") then return end     -- true while the picture is dark: everybody waits
--   on_draw     WORLD.draw(state.world)                                         -- the dark between two rooms, over everything else
--
--   WORLD.taken(state.world, me)      is this thing used up: a coin, a wall that broke, a foe that does not come back? In on_spawn: ask, and remove it
--   WORLD.take(state.world, me)       remember that it is
--   WORLD.rest(state.world, x, y)     from now on he comes back to this place, in this room
--   WORLD.back(state.world)           he goes there, as after a fall: every room is as in its scene again, without what was taken
--   WORLD.go(state.world, "crypt", x, y)     or to any other place
-- Each scene has its Hero, where he stands when one starts there. `state.world.room` is the name of the room, `state.world.seen` a table of those he was in.
local DARK = 10                                             -- ticks until it is dark, and until it is light again
local BLACK = 0x05060A00                                    -- the colour of the dark. The last two digits are made here
local INSIDE = 0.9                                          -- metres that he is put into the new room, so that he does not fall back

return function(names)
  local all, files, is_room = { names = names }, {}, {}
  for _, name in ipairs(names) do is_room[name] = true end

  -- What the scene says, read once. `state` never holds it.
  function all.scene(name)
    if not files[name] then files[name] = qge.scene(name) end
    return files[name]
  end

  function all.new(room)
    return { room = room or names[1], seen = {}, taken = {}, dark = DARK, to = "", to_x = 0, to_y = 0, place = false, rest_room = room or names[1], rest_x = 0, rest_y = 0, rests = false, soft = -1 }
  end

  function all.start(t)
    local here = qge.room().place or names[1]               -- the editor begins in the room that is open there
    if here ~= names[1] then
      t.room = here
    elseif t.room ~= names[1] then                          -- the first tick still belongs to the first room, and he who stands there is not lost
      t.begins = true
      qge.load_scene(t.room)
    end
  end

  local function key(t, me) return t.room .. ":" .. me.id end
  function all.taken(t, me) return t.taken[key(t, me)] == true end
  function all.take(t, me) t.taken[key(t, me)] = true end
  function all.rest(t, x, y) t.rests, t.rest_room, t.rest_x, t.rest_y = true, t.room, x, y end

  function all.go(t, room, x, y)
    if t.to ~= "" then return end
    t.to, t.place, t.to_x, t.to_y = room, x ~= nil, x or 0, y or 0
  end
  function all.back(t)
    if t.rests then all.go(t, t.rest_room, t.rest_x, t.rest_y) else all.go(t, t.rest_room) end
  end

  -- The room at this place of the world, and not the one he is in.
  function all.at(x, y, but)
    for _, name in ipairs(names) do
      local s = all.scene(name)
      if name ~= but and x >= s.x and x < s.x + s.wide and y >= s.y and y < s.y + s.high then return name end
    end
  end

  local function between(v, low, high) return math.max(low, math.min(high, v)) end

  -- A saved game can know a room that is no longer in the game. QGE has opened the first one then, so he is there, and nothing leads back.
  local function forget_rooms(t)
    if not is_room[t.rest_room] then t.rests, t.rest_room = false, names[1] end
    if t.to ~= "" and not is_room[t.to] then t.to = "" end
    if not is_room[t.room] then
      t.room, t.to, t.arrives, t.begins, t.keeps, t.soft = names[1], "", false, nil, false, -1
    end
  end

  function all.tick(t, hero)
    forget_rooms(t)
    if t.begins then
      t.begins = nil
      return true
    end
    if t.soft >= 0 then                                     -- the camera was with him at once, and is soft again from here on
      qge.room().camera_soft, t.soft = t.soft, -1
    end
    if t.arrives then
      t.arrives, t.seen[t.room] = false, true
      if t.place and hero then
        hero.x, hero.y, hero.vx, hero.vy = t.to_x, t.to_y, t.vx or 0, t.vy or 0
        if (t.face or 0) ~= 0 and hero.facing then hero.facing = t.face end
        t.soft, qge.room().camera_soft = qge.room().camera_soft, 0
      end
    end
    t.seen[t.room] = true
    if t.to ~= "" then
      t.dark = t.dark + 1
      if t.dark >= DARK then
        if hero and t.keeps then t.vx, t.vy, t.face = hero.vx, hero.vy, hero.facing or 0 else t.vx, t.vy, t.face = 0, 0, 0 end
        t.room, t.to, t.arrives, t.keeps = t.to, "", true, false
        qge.load_scene(t.room)
      end
      return true
    end
    if t.dark > 0 then t.dark = t.dark - 1 end
    if not hero then return false end
    local here = all.scene(t.room)
    local mid = hero.y + hero.height / 2
    if hero.x < here.x or hero.x >= here.x + here.wide or mid < here.y or mid >= here.y + here.high then
      local next_room = all.at(hero.x, mid, t.room)
      if next_room then
        local s, half = all.scene(next_room), hero.height / 2
        local up = mid >= here.y + here.high
        all.go(t, next_room, between(hero.x, s.x + INSIDE, s.x + s.wide - INSIDE), between(mid, s.y + INSIDE + half, s.y + s.high - INSIDE - half) - half)
        t.keeps = true
        if up then hero.vy = math.max(hero.vy, 17) end      -- he shall reach the floor up there
      end
    end
    return false
  end

  function all.draw(t)
    if t.dark == 0 then return end
    local left, top, right, bottom = qge.view()
    qge.draw_rect(left, top, right - left, bottom - top, BLACK + 255 * math.min(t.dark, DARK) // DARK)
  end

  return all
end
