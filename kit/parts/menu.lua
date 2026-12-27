-- Menus and buttons, for the mouse, the keys and a gamepad alike. `qge add menu` put this file here, and it is yours: how it looks
-- stands in STYLE, and everything else may be changed as well.
--
--   local menu = require "menu"
--   local TITLE = menu {
--     title = "Ember Hall", x = 960, y = 420, width = 620,           -- the middle of the upper edge of the first line
--     { id = "begin", text = "Begin" },
--     { id = "loud", text = "Loudness", from = 0, to = 10 },         -- left and right change it
--     { id = "foes", text = "Foes", choices = { "few", "many" } },    -- 1 or 2
--     { id = "lines", text = "Dark lines", yes_no = true },
--     { id = "leave", text = "Leave", off = function(state) return state.locked end },       -- grey, and passed over
--   }
--   new_state   { menu = TITLE.new { loud = 7 } }                     -- what the lines are set to: state.menu.values.loud
--   on_tick     local id = TITLE.tick(state.menu, input, state)       -- "begin" when it was chosen, "loud" when it was changed,
--                                                                    -- "back" after Escape, B or the right mouse button
--   on_draw     TITLE.draw(state.menu, state)
--
-- More: bottom = 700 instead of y puts the last line there, columns = 3 lays the lines side by side, rows = 6 shows six at a time and rolls, hints = true writes the keys below.
-- The wheel rolls them. `text` may be a function of state. Lines that are other ones each time: items = function(state) return { ... } end
-- One button alone is a menu with one line. On a desk, keep it away from papers, for a click takes those too; the space bar belongs to
-- the menu as long as its tick is called, and not to the lens.

local STYLE = {
  size = 40, line = 68, gap = 6, title = 84,
  text = 0xE8ECF4FF, dim = 0xA4AEC0FF, off = 0x5C6474FF, light = 0xFFD8A0FF,
  back = 0x10141CD0, chosen = 0x2C3444F0, mark = 0xFFB04CFF, groove = 0xFFFFFF28,
  move_sound = nil, pick_sound = nil,                       -- names from assets/sounds
}
local FIRST, NEXT = 23, 5                                  -- ticks: how long a direction is held until it counts again, and from then on

local function wide(text) return qge.text_size(text, STYLE.size) end
local function said(sound) if sound then qge.play(sound) end end
local function push(v) return v > 0.5 and 1 or v < -0.5 and -1 or 0 end

return function(def)
  local all = {}
  local columns, width = def.columns or 1, def.width or 620
  local left = def.x - width // 2
  local cell = (width - (columns - 1) * STYLE.gap) // columns

  local function items(m, state) return def.items and def.items(state, m) or def end
  local function is_off(item, state)
    if type(item.off) == "function" then return item.off(state) end
    return item.off
  end
  local function text_of(item, state)
    if type(item.text) == "function" then return item.text(state) end
    return item.text
  end
  local function rows(list) return math.min(def.rows or 1000, (#list + columns - 1) // columns) end

  local function top_of(list) return def.y or def.bottom - rows(list) * (STYLE.line + STYLE.gap) end

  -- Where line i is on the screen, or nil when it is rolled away.
  local function place(m, list, i)
    local row = (i - 1) // columns - m.first
    if row < 0 or row >= rows(list) then return nil end
    return left + (i - 1) % columns * (cell + STYLE.gap), top_of(list) + row * (STYLE.line + STYLE.gap)
  end
  local function bar(x) return x + cell // 2, cell // 2 - 110 end           -- of a line with a number: where it begins, and how long it is

  local function roll(m, list)                             -- so that the chosen line is seen
    local row, high = (m.at - 1) // columns, rows(list)
    m.first = math.max(0, math.min(m.first, row, (#list + columns - 1) // columns - high))
    if row >= m.first + high then m.first = row - high + 1 end
  end

  -- The next line in this direction that is not off. Past the end it begins again, but not in a grid: there one would lose the way.
  local function go(m, list, state, by)
    local at = m.at
    for _ = 1, #list do
      at = at + by
      if columns > 1 and (at < 1 or at > #list) then return end
      at = (at - 1) % #list + 1
      if not is_off(list[at], state) then
        if at ~= m.at then said(STYLE.move_sound) end
        m.at = at
        return
      end
    end
  end

  -- The wheel moves the lines, and the chosen one stays in sight. -by: up is towards the first.
  local function turn(m, list, state, by)
    local every, high = (#list + columns - 1) // columns, rows(list)
    m.first = math.max(0, math.min(every - high, m.first - by))
    local row = (m.at - 1) // columns
    local seen = math.max(m.first, math.min(m.first + high - 1, row))
    if seen == row then return end
    m.at = math.min(#list, m.at + (seen - row) * columns)
    if is_off(list[m.at], state) then go(m, list, state, seen > row and columns or -columns) end
  end

  -- What a line is set to, or nil. In a saved game it may be from before the line was changed: a fifth choice of two.
  local function value_of(m, item)
    local v = m.values[item.id]
    if v == nil then return nil end
    if item.choices then return type(v) == "number" and math.max(1, math.min(#item.choices, v)) or 1 end
    if item.from then return type(v) == "number" and math.max(item.from, math.min(item.to, v)) or item.from end
    return v
  end

  local function change(m, item, by, round)
    local v, new = m.values[item.id], nil
    if item.choices then
      new = (v or 1) + by
      if round then new = (new - 1) % #item.choices + 1 end
      new = math.max(1, math.min(#item.choices, new))
    elseif item.yes_no then
      new = not v
    else
      new = math.max(item.from, math.min(item.to, (v or item.from) + by * (item.step or 1)))
    end
    if new == v then return nil end
    m.values[item.id] = new
    said(STYLE.move_sound)
    return item.id
  end

  -- Keys that are down at first belong to whatever opened the menu.
  function all.new(values)
    local m = { at = 1, first = 0, wait = 0, x = 0, y = 0, mouse_x = -1, mouse_y = -1, pick = true, back = true, values = {} }
    for name, value in pairs(values or {}) do m.values[name] = value end
    return m
  end

  function all.tick(m, input, state)
    local list = items(m, state)
    if #list == 0 then return nil end
    m.at = math.min(m.at, #list)
    for _, item in ipairs(list) do
      if item.id then m.values[item.id] = value_of(m, item) end
    end
    if is_off(list[m.at], state) then go(m, list, state, 1) end

    local x, y, gamepad = input:steer()
    x, y = push(x), push(y)
    if y ~= 0 then x = 0 end                               -- one thing at a time
    local steps = x ~= m.x or y ~= m.y
    if steps then m.wait = FIRST else m.wait = m.wait - 1 end
    if m.wait <= 0 then steps, m.wait = true, NEXT end
    m.x, m.y = x, y

    local changed
    if steps and y ~= 0 then go(m, list, state, y * columns) end
    if steps and x ~= 0 then
      local item = list[m.at]
      if item.choices or item.yes_no or item.from then changed = change(m, item, x, false) elseif columns > 1 then go(m, list, state, x) end
    end
    local by = input:wheel()
    if by ~= 0 then turn(m, list, state, by) end
    roll(m, list)

    -- The mouse chooses by moving over a line. When it lies still, it leaves the choice to the keys.
    local over
    for i = 1, #list do
      local lx, ly = place(m, list, i)
      if lx and input.x >= lx and input.x < lx + cell and input.y >= ly and input.y < ly + STYLE.line and not is_off(list[i], state) then over = i end
    end
    local moved = by ~= 0 or m.mouse_x >= 0 and (input.x ~= m.mouse_x or input.y ~= m.mouse_y)       -- where it lay when the menu opened says nothing
    if over and over ~= m.at and (moved or input.pressed) then
      m.at = over
      said(STYLE.move_sound)
    end
    m.mouse_x, m.mouse_y = math.max(0, input.x), math.max(0, input.y)

    qge.close_lens()                                       -- on a desk the space bar would open it
    local pick = input:down("dash") or input:down [[jump]] or (not gamepad and input:down("use"))       -- not in quotes, for QGE gives a key for it to every game that has it in quotes
    local back = input:down("menu") or input:down(gamepad and "use" or "special")
    local picked, left_it = pick and not m.pick, back and not m.back
    m.pick, m.back = pick, back
    if left_it then return "back" end

    local item, clicked = list[m.at], input.pressed and over
    if item.from and clicked then                          -- the bar goes where one clicks
      local lx = place(m, list, m.at)
      local bx, long = bar(lx)
      local part = math.max(0, math.min(1, (input.x - bx) / long))
      m.values[item.id] = item.from
      return change(m, item, math.floor(part * (item.to - item.from) / (item.step or 1) + 0.5), false) or item.id
    end
    if (picked or clicked) and not is_off(item, state) and not item.from then
      said(STYLE.pick_sound)
      if item.choices or item.yes_no then return change(m, item, 1, true) end
      return item.id
    end
    return changed
  end

  function all.draw(m, state)
    local list = items(m, state)
    local top, high = top_of(list), rows(list)
    if def.title then qge.draw_text(def.title, def.x, top - STYLE.title - 50, STYLE.title, STYLE.light, "middle") end
    for i, item in ipairs(list) do
      local x, y = place(m, list, i)
      if x then
        local here, value = i == m.at, value_of(m, item)
        local color = is_off(item, state) and STYLE.off or here and STYLE.text or STYLE.dim
        local ty = y + (STYLE.line - STYLE.size) // 2 - 4
        qge.draw_rect(x, y, cell, STYLE.line, here and STYLE.chosen or STYLE.back)
        if here then qge.draw_rect(x, y, 6, STYLE.line, STYLE.mark) end
        if item.choices or item.yes_no or item.from then
          qge.draw_text(text_of(item, state), x + 28, ty, STYLE.size, color)
          if item.from then
            local bx, long = bar(x)
            local part = ((value or item.from) - item.from) / (item.to - item.from)
            qge.draw_rect(bx, y + STYLE.line // 2 - 4, long, 8, STYLE.groove)
            qge.draw_rect(bx, y + STYLE.line // 2 - 4, math.floor(long * part), 8, here and STYLE.mark or STYLE.dim)
            qge.draw_text(tostring(value or item.from), x + cell - 28, ty, STYLE.size, color, "right")
          else
            local word = item.choices and item.choices[value or 1] or value and "yes" or "no"
            qge.draw_text(word, x + cell - 28, ty, STYLE.size, here and STYLE.light or color, "right")
          end
        else
          qge.draw_text(text_of(item, state), x + cell // 2, ty, STYLE.size, color, "middle")
        end
      end
    end
    local every = (#list + columns - 1) // columns
    if every > high then                                   -- how far it is rolled
      local tall = high * (STYLE.line + STYLE.gap) - STYLE.gap
      qge.draw_rect(left + width + 10, top, 6, tall, STYLE.groove)
      qge.draw_rect(left + width + 10, top + tall * m.first // every, 6, tall * high // every, STYLE.dim)
    end
    if def.hints then
      local y = top + high * (STYLE.line + STYLE.gap) + 44
      local key = qge.key [[jump]]                         -- in a game with a jump the space bar and A are that
      qge.draw_text((key ~= "" and key or qge.key("dash")) .. ": choose", left + cell // 2, y, 28, STYLE.dim, "middle")
    end
  end

  return all
end
