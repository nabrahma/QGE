-- Films: short scenes that play by themselves in a room. The camera goes somewhere, people walk and talk, and the player may skip it.
-- `qge add film` put this file here, and it is yours.
--
--   local film = require "film"
--   local OPENING = film {
--     talks = TALKS,                                                  -- of talk.lua, when somebody talks in it
--     { fade = 1 },                                                   -- black at once
--     { camera = { 0, 1, 0 }, distance = 9, pitch = 25, turn = 30 },    -- at once
--     { fade = 0, ticks = 60, with = true },                           -- with: the next step begins at the same time
--     { camera = { 4, 1, -2 }, distance = 6, ticks = 150 },             -- slowly
--     { walk = "Mara", to = { 3, -1 }, speed = 1.5, clip = "walk", rest = "idle" },
--     { look = "Mara", at = "Keeper" },
--     { play = "wave", who = "Mara" },
--     { talk = "first" },
--     { wait = 30 },
--     { sound = "bell" },
--     { run = function(state) state.met = true end },
--     { camera = "back", ticks = 40 },                                 -- to how it was before the film
--   }
--   new_state   { film = OPENING.new() }
--   on_start    OPENING.start(state.film, state)
--   on_tick     if OPENING.tick(state.film, input, state) then return end          -- true while it plays
--   on_draw     OPENING.draw(state.film, state)
--
-- The things of the room go on meanwhile: whoever must not begins on_tick with `if state.film.on then return end`.
-- Skipping (the right mouse button or Y, held) does all that is left at once: people stand where they would, and every `run` is done. Only an
-- answer in a talk stops it, for nobody else can give that.
local HOLD = 45                                            -- ticks
local BARS = 96                                            -- how high the black bars above and below are. 0: none

local function soft(part) return part * part * (3 - 2 * part) end
local function mix(from, to, part) return from + (to - from) * part end
local CAMERA = { distance = "camera_distance", pitch = "camera_pitch", turn = "camera_turn", angle = "camera_angle" }

local function look(room, x, y, z) room.camera_at_x, room.camera_at_y, room.camera_at_z = x, y, z end

-- The point that the camera looks at now, whether it follows somebody or not.
local function looks_at(room)
  local name = room.camera_follow
  local who = name ~= "" and (qge.find(name) or qge.things(name)[1])
  if who then return { who.x + room.camera_at_x, who.y + room.camera_at_y, who.z + room.camera_at_z } end
  return { room.camera_at_x, room.camera_at_y, room.camera_at_z }
end

local function somebody(name, step)
  local who = qge.find(name)
  assert(who, step .. ": there is no thing with the name " .. name .. " in this room")
  return who
end

return function(def)
  local all = {}

  -- ---- one step: how it begins, and how it goes on until it says true ----
  local begins, goes = {}, {}

  function begins.camera(f, now, step)
    local room = qge.room()
    now.from = { at = looks_at(room) }
    for name, setting in pairs(CAMERA) do now.from[name] = room[setting] end
  end
  function goes.camera(f, now, step, state, input, all_at_once)
    local room, back = qge.room(), step.camera == "back"
    local want = back and f.before or step
    local at = back and f.before.at or step.camera
    local part = (all_at_once or not step.ticks) and 1 or soft(math.min(1, now.ticks / step.ticks))
    for name, setting in pairs(CAMERA) do
      if want[name] then room[setting] = mix(now.from[name], want[name], part) end
    end
    if back and part == 1 then
      room.camera_follow = f.before.follow
      look(room, f.before.offset[1], f.before.offset[2], f.before.offset[3])
      return true
    end
    room.camera_follow = ""
    look(room, mix(now.from.at[1], at[1], part), mix(now.from.at[2], at[2], part), mix(now.from.at[3], at[3], part))
    return part == 1
  end

  function begins.walk(f, now, step)
    if step.clip then somebody(step.walk, "walk"):play(step.clip) end
  end
  function goes.walk(f, now, step, state, input, all_at_once)
    local who = somebody(step.walk, "walk")
    local dx, dz, by = step.to[1] - who.x, step.to[2] - who.z, (step.speed or 2) / 60
    local far = qge.sqrt(dx * dx + dz * dz)
    if far > 0.01 then who:look_at(step.to[1], step.to[2]) end
    -- Straight on, through whatever is in the way: a film knows where it wants people to be.
    if far <= by or all_at_once then who.x, who.z = step.to[1], step.to[2] else who.x, who.z = who.x + dx / far * by, who.z + dz / far * by end
    if far > by and not all_at_once then return false end
    if step.rest then who:play(step.rest) end
    return true
  end

  function goes.look(f, now, step)
    local who = somebody(step.look, "look")
    if type(step.at) == "table" then who:look_at(step.at[1], step.at[2]) else who:look_at(somebody(step.at, "look")) end
    return true
  end

  function goes.play(f, now, step)
    somebody(step.who, "play"):play(step.play)
    return true
  end

  function begins.talk(f, now, step, state) def.talks.start(state.talk, step.talk, state) end
  function goes.talk(f, now, step, state, input, all_at_once)
    if all_at_once then
      def.talks.skip(state.talk, state)
      return state.talk.id == ""
    end
    return not def.talks.tick(state.talk, input, state)
  end

  function begins.fade(f, now) now.from = f.dark end
  function goes.fade(f, now, step, state, input, all_at_once)
    local part = (all_at_once or not step.ticks) and 1 or math.min(1, now.ticks / step.ticks)
    f.dark = mix(now.from, step.fade, part)
    return part == 1
  end

  function goes.wait(f, now, step, state, input, all_at_once) return all_at_once or now.ticks >= step.wait end
  function goes.sound(f, now, step, state, input, all_at_once)
    if not all_at_once then qge.play(step.sound, step.options) end
    return true
  end
  function goes.music(f, now, step)
    qge.music(step.music ~= "" and step.music or nil, step.options)
    return true
  end
  function goes.run(f, now, step, state)
    step.run(state)
    return true
  end

  local function verb(step, i)
    for name in pairs(goes) do
      if step[name] ~= nil then return name end
    end
    error("step " .. i .. " of the film does nothing that film.lua knows")
  end
  local VERBS = {}
  for i, step in ipairs(def) do VERBS[i] = verb(step, i) end

  -- ---- the film ----
  function all.new() return { on = false, next = 1, active = {}, dark = 0, bars = 0, held = 0, asked = 0, before = {} } end

  function all.start(f, state)
    local room = qge.room()
    f.on, f.next, f.active, f.held, f.skips = true, 1, {}, 0, false
    f.before = { at = looks_at(room), follow = room.camera_follow, offset = { room.camera_at_x, room.camera_at_y, room.camera_at_z } }
    for name, setting in pairs(CAMERA) do f.before[name] = room[setting] end
  end

  local function go_on(f, state, input)                    -- begins what is next, unless something runs that it has to wait for
    while f.next <= #def do
      local last = f.active[#f.active]
      if last and def[last.step] and not def[last.step].with then return end
      local now = { step = f.next, ticks = 0 }
      f.active[#f.active + 1] = now
      f.next = f.next + 1
      if begins[VERBS[now.step]] then begins[VERBS[now.step]](f, now, def[now.step], state) end
      if not def[now.step].with then return end
    end
  end

  -- A saved game may come from before the film was changed. A step that is gone is over, and one that is another one now begins.
  local NEEDS = { camera = "table", fade = "number" }      -- what `begins` has kept in now.from
  local function mend(f, state)
    for i = #f.active, 1, -1 do
      local now = f.active[i]
      local verb = VERBS[now.step]
      if not verb then
        table.remove(f.active, i)
      elseif NEEDS[verb] and type(now.from) ~= NEEDS[verb] then
        now.ticks = 0
        begins[verb](f, now, def[now.step], state)
      end
    end
  end

  -- True as long as it plays.
  function all.tick(f, input, state)
    f.bars = math.max(0, math.min(1, f.bars + (f.on and 1 or -1) / 20))
    f.asked = math.max(0, f.asked - 1)
    if not f.on then return false end
    mend(f, state)
    local talking = state.talk and state.talk.id ~= ""
    if input:down("dash") or input:down("attack") then f.asked = talking and 0 or 120 end             -- whoever presses anything is told how
    f.held = input:down("special") and f.held + 1 or 0
    if f.held > 0 then f.asked = 120 end
    if f.held >= HOLD then f.skips = true end
    for _ = 1, f.skips and 2 * #def + 2 or 1 do
      go_on(f, state, input)
      local left = {}
      for _, now in ipairs(f.active) do
        now.ticks = now.ticks + 1
        local step = def[now.step]                         -- nil: the game was saved in a film that has become shorter since
        if step and not goes[VERBS[now.step]](f, now, step, state, input, f.skips) then left[#left + 1] = now end
      end
      f.active = left
      if #left == 0 and f.next > #def then
        f.on, f.skips = false, false
        return false
      end
      if f.skips and state.talk and state.talk.id ~= "" then             -- an answer is needed: from here on it plays again
        f.skips, f.held = false, 0
        break
      end
    end
    return true
  end

  function all.draw(f, state)
    local left, top, right, bottom = qge.view()
    if f.bars > 0 and BARS > 0 then
      local high = math.floor(BARS * soft(f.bars))
      qge.draw_rect(left, top, right - left, high - top, 0x000000FF)
      qge.draw_rect(left, 1080 - high, right - left, bottom - 1080 + high, 0x000000FF)
    end
    if f.dark > 0 then qge.draw_rect(left, top, right - left, bottom - top, math.floor(f.dark * 255)) end
    if def.talks then def.talks.draw(state.talk, state) end
    if f.on and f.asked > 0 then
      qge.draw_text("Skip: hold " .. qge.key("special"), 1880, 30, 28, 0xFFFFFFB0, "right")
      qge.draw_rect(1880 - 200, 72, 200 * math.min(HOLD, f.held) // HOLD, 4, 0xFFB04CFF)
    end
  end

  return all
end
