-- What people say: lines that write themselves, answers to choose from, and which talk fits now. `qge add talk` put this file here,
-- and it is yours: how it looks stands in STYLE. It uses menu.lua for the answers. Three lines of words fit into the box.
--
--   local talk = require "talk"
--   local TALKS = talk {
--     people = { mara = { name = "Mara", face = "mara", color = 0xFFC890FF, voice = "blip", pitch = 1.2 } },        -- face: an image. All may be left out
--     { id = "first", about = "mara", once = true,
--       { "mara", "You there. Is the lamp still burning?" },
--       { "mara", "Well?", answers = { { "It is.", go = "good" }, { "It went out.", go = "bad" } } },
--       { "mara", "Good. Then there is time.", label = "good", go = "end" },
--       { "mara", "Then hurry.", label = "bad", run = function(state) state.hurry = true end } },
--     { id = "wounded", about = "mara", needs = { hp = { 0, 2 } }, { "mara", "You are bleeding." } },
--     { id = "always", about = "mara", { "mara", "Go on." } },
--   }
--   new_state   { talk = TALKS.new() }
--   on_tick     if TALKS.tick(state.talk, input, state) then return end        -- true while somebody talks: the game waits
--               ...  TALKS.start(state.talk, TALKS.find(state.talk, state, "mara"), state)
--   on_draw     TALKS.draw(state.talk, state)
--
-- TALKS.find takes the talk about somebody that fits best: all its `needs` are true, and it has more of them than the others. So a
-- general one is always there, and a special one goes before it as soon as it fits. Among equals the one that was said least often comes, and
-- then the first in the list. needs = { met = true, hp = { 0, 2 }, room = "hall" } looks at state: equal to this, or from 0 to 2.
-- needs may be a function of state, too. after = "first": only when that one was said. once = true: never again. weight = 5 counts like five needs.
-- An answer may have needs = function(state). When none of them fits, the line goes on like one without answers: to its go, or to the next one.
-- A line may have run = function(state), label and go: the label of a line in this talk, the id of another talk, or "end".
local menu = require "menu"

local STYLE = {
  x = 360, bottom = 1010, width = 1200, tall = 290, size = 40, name = 34, edge = 36, face = 260,
  back = 0x0C1018E8, line = 0xFFB04CFF, text = 0xF0EEE8FF, light = 0xFFD8A0FF,
}
local LETTERS = 0.8                                         -- in a tick: 48 in a second
local VOICE = 4                                            -- ticks from one sound of a voice to the next

return function(def)
  local all, talks = {}, {}
  for i, one in ipairs(def) do
    talks[one.id] = one
    for n, line in ipairs(one) do
      if line.go and line.go ~= "end" then one.goes = true end
      if line.label then one[line.label] = n end
    end
  -- When the `needs` of all answers say no, it is a line like any other. Else nobody could ever go on.
  local function asks(t, line) return line.answers and t.answers.list and #t.answers.list > 0 end
    one.place = i
  end
  local people = def.people or {}

  -- ---- which one ----
  local function fits(t, state, one)
    if one.once and (t.said[one.id] or 0) > 0 then return nil end
    if one.after and (t.said[one.after] or 0) == 0 then return nil end
    local count = (one.weight or 0) + (one.after and 1 or 0)
    if type(one.needs) == "function" then
      if not one.needs(state) then return nil end
      return count + 1
    end
    for name, wanted in pairs(one.needs or {}) do
      local is = state[name]
      if type(wanted) == "table" then
        if type(is) ~= "number" or is < wanted[1] or is > (wanted[2] or is) then return nil end
      elseif is ~= wanted then
        return nil
      end
      count = count + 1
    end
    return count
  end

  function all.find(t, state, about)
    local best, most, least
    for _, one in ipairs(def) do
      local count = one.about == about and fits(t, state, one)
      local said = t.said[one.id] or 0
      if count and (not best or count > most or (count == most and said < least)) then best, most, least = one.id, count, said end
    end
    return best
  end

  -- ---- the talk that runs ----
  local function line_now(t)                               -- nil also when a saved game names a talk or a line that is gone
    local one = talks[t.id]
    return one and one[t.line]
  end
  local function allowed(state, answer) return not answer.needs or answer.needs(state) end
  local function answers_of(line, state)
    local list = {}
    for i, answer in ipairs(line.answers or {}) do
      if allowed(state, answer) then list[#list + 1] = { id = tostring(i), text = answer[1] } end
    end
    return list
  end
  local ANSWERS = menu { x = STYLE.x + STYLE.width - 330, bottom = STYLE.bottom - STYLE.tall - 10, width = 640, items = function(_, m) return m.list or {} end }

  local function enter(t, state)                           -- lines without words only do something
    while true do
      local line = line_now(t)
      t.ticks, t.answers = 0, ANSWERS.new()
      if not line then
        t.id = ""
        return
      end
      if line.run then line.run(state) end
      t.answers.list = answers_of(line, state)
      if line[2] then return end
      all.go(t, line.go)
    end
  end

  function all.go(t, where)
    local one = talks[t.id]
    if where == "end" then
      t.id = ""
    elseif where and one[where] then
      t.line = one[where]
    elseif where then
      t.id, t.line = talks[where] and where or "", 1
      if t.id ~= "" then t.said[where] = (t.said[where] or 0) + 1 end
    else
      t.line = t.line + 1
    end
  end

  function all.new() return { id = "", line = 0, ticks = 0, said = {}, down = true, answers = ANSWERS.new() } end

  -- id may be nil, as all.find gives it when nobody has anything to say. True: it began.
  function all.start(t, id, state)
    if not id then return false end
    if not talks[id] then error("talk: there is no talk with the id " .. tostring(id), 2) end
    t.id, t.line, t.down = id, 1, true
    t.said[id] = (t.said[id] or 0) + 1
    enter(t, state)
    return true
  end

  local function length(line) return utf8.len(line[2]) / LETTERS end

  -- True as long as somebody talks.
  function all.tick(t, input, state)
    local line = line_now(t)
    if line and not line[2] then                           -- a saved game, and the lines are other ones since: here nothing is said any more
      enter(t, state)
      line = line_now(t)
    end
    if not line then
      if t.id ~= "" then t.id, t.answers = "", ANSWERS.new() end
      return false
    end
    qge.close_lens()                                       -- on a desk the space bar would open it
    local _, _, gamepad = input:steer()
    local down = input:down("dash") or input:down [[jump]] or input:down("attack") or (not gamepad and input:down("use"))
    local pressed = down and not t.down
    t.down = down
    local whole = t.ticks >= length(line)
    if not whole then
      t.ticks = pressed and math.ceil(length(line)) or t.ticks + 1               -- whoever reads faster has it all at once
      local who = people[line[1]]
      if who and who.voice and t.ticks % VOICE == 1 then qge.play(who.voice, { pitch = who.pitch or 1, vary = 0.3, volume = 0.6 }) end
      return true
    end
    if line.answers then t.answers.list = answers_of(line, state) end                -- those of now, for the same reason
    if asks(t, line) then
      local id = ANSWERS.tick(t.answers, input, state)
      if id and id ~= "back" then
        local answer = line.answers[tonumber(id)]
        if answer.run then answer.run(state) end
        all.go(t, answer.go)
        t.down = true
        enter(t, state)
      end
    elseif pressed then
      all.go(t, line.go)
      enter(t, state)
    end
    return t.id ~= ""
  end

  -- To the end, or to the next answer, which nobody else can give. All that lines `run` is done.
  function all.skip(t, state)
    for _ = 1, 1000 do
      local line = line_now(t)
      if not line or asks(t, line) then return end
      all.go(t, line.go)
      enter(t, state)
    end
  end

  function all.draw(t, state)
    local line = line_now(t)
    if not line or not line[2] then return end
    local who = people[line[1]] or { name = line[1] }
    local face = line.face or who.face
    local x, inner = STYLE.x + STYLE.edge, STYLE.width - 2 * STYLE.edge
    if face then x, inner = x + STYLE.face, inner - STYLE.face end
    local _, high = qge.text_size(line[2], STYLE.size, inner)
    local tall = math.max(high + STYLE.name + 2 * STYLE.edge + 14, STYLE.tall)
    local top = STYLE.bottom - tall
    qge.draw_rect(STYLE.x, top, STYLE.width, tall, STYLE.back)
    qge.draw_rect(STYLE.x, top, STYLE.width, 4, who.color or STYLE.line)
    if face then qge.draw_image(face, STYLE.x + 10, STYLE.bottom - STYLE.face, STYLE.face) end
    qge.draw_text(who.name or line[1], x, top + STYLE.edge - 10, STYLE.name, who.color or STYLE.light)
    local part = math.min(100, math.floor(t.ticks * 100 / length(line)))
    qge.draw_text(line[2], x, top + STYLE.edge + STYLE.name + 4, STYLE.size, STYLE.text, "left", inner, part)
    if part < 100 then return end
    if asks(t, line) then
      ANSWERS.draw(t.answers, state)
    else
      local key = qge.key [[jump]]                         -- in a game with a jump the space bar and A are that
      qge.draw_text(key ~= "" and key or qge.key("dash"), STYLE.x + STYLE.width - 24, STYLE.bottom - 44, 26, STYLE.line, "right")
    end
  end

  return all
end
