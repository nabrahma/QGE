-- The Last Ferry: a ticket desk at night. Look at the face, the card and the ticket, and stamp who may board.
local QUEUE = require "queue"

local game = {
  desk = { color = 0x231E28FF, mat = false },
  stamps = {
    board = { text = "BOARD", color = 0x1E6E50F0, frame = "double", size = 34 },
    stay = { text = "STAY", color = 0xA8302CF0, frame = "double", size = 34 },
  },
}

local PIXEL = 4                                            -- units of the screen to a pixel of the pictures
local STANDS, OUTSIDE = 560, 1960                          -- where a face is when it is spoken to, and where it comes from
local COME, GO = 50, 60                                    -- ticks

function game.new_state()
  return { place = 0, phase = "come", ticks = 0, card = 0, ticket = 0, boarded = false, right = 0, answers = {} }
end

local function begin(state)
  state.place, state.phase, state.ticks = state.place + 1, "come", 0
  if not QUEUE[state.place] then state.phase = "over" end
end

local function hand_over(state)
  local one = QUEUE[state.place]
  state.phase, state.ticks = "look", 0
  state.card = qge.add_paper("card", 860, 420, 356)
  state.ticket = qge.add_paper("ticket", 1300, 420, 3)
  qge.set_picture(state.card, "photo", one.photo or "photo_" .. one.face)
  qge.set_text(state.card, "name", one.name)
  qge.set_text(state.card, "home", one.home)
  qge.set_text(state.card, "until", one.good_until or "30 November")
  qge.set_text(state.ticket, "name", one.ticket_name or one.name)
  qge.set_text(state.ticket, "day", one.day or "12 November")
  qge.slide_paper(state.card, 900, 790, 24)
  qge.slide_paper(state.ticket, 1530, 800, 30)
end

function game.on_start(state)
  qge.add_paper("rules", 340, 800, 358)
  begin(state)
end

function game.on_stamp(state, stamp)
  if state.phase ~= "look" or stamp.paper ~= state.ticket then return end
  local one = QUEUE[state.place]
  state.boarded = stamp.art == "board"
  local right = state.boarded == (one.wrong == nil)
  state.answers[state.place] = right
  if right then state.right = state.right + 1 end
  state.phase, state.ticks = "answer", 0
end

function game.on_tick(state)
  state.ticks = state.ticks + 1
  if state.phase == "come" and state.ticks >= COME then
    hand_over(state)
  elseif state.phase == "answer" and state.ticks == 45 then
    qge.slide_paper(state.card, 860, 420, 24)
    qge.slide_paper(state.ticket, 1300, 420, 24)
  elseif state.phase == "answer" and state.ticks == 70 then
    qge.remove_paper(state.card)
    qge.remove_paper(state.ticket)
    state.phase, state.ticks = "go", 0
  elseif state.phase == "go" and state.ticks >= GO then
    begin(state)
  end
end

local function soft(part) return part * part * (3 - 2 * part) end

-- He comes from the right, and leaves to the left when he may board. Every step lifts him by a pixel.
local function face_at(state)
  local x, lift = STANDS, 0
  if state.phase == "come" then x = OUTSIDE + (STANDS - OUTSIDE) * soft(state.ticks / COME) end
  if state.phase == "go" then x = STANDS + ((state.boarded and -500 or OUTSIDE) - STANDS) * soft(state.ticks / GO) end
  if state.phase == "come" or state.phase == "go" then lift = state.ticks // 6 % 2 end
  return math.floor(x / PIXEL) * PIXEL, (22 - lift) * PIXEL
end

local function says(text, x, y)
  local w, h = qge.text_size(text, 28, 520)
  qge.draw_rect(x - 4, y - 4, w + 48, h + 40, 0x0C0E18FF)
  qge.draw_rect(x, y, w + 40, h + 32, 0xF0E6C8FF)
  qge.draw_rect(x - 16, y + 28, 16, 12, 0xF0E6C8FF)
  qge.draw_text(text, x + 20, y + 16, 28, 0x2C2A38FF, "left", 520)
end

function game.on_draw_under(state)
  local one = QUEUE[state.place]
  qge.draw_image("quay", 0, 0, 480 * PIXEL)
  if one then
    local x, y = face_at(state)
    qge.draw_image(one.face, x, y, 96 * PIXEL)
  end
  qge.draw_image("booth", 0, 0, 480 * PIXEL)
  qge.draw_image("lamp", 48, 452, 56 * PIXEL)
  if not one then return end
  if state.phase == "look" and state.ticks < 260 then says(one.says, 980, 110) end
  if state.phase == "answer" then says(state.boarded and one.thanks or one.sorry, 980, 110) end
end

function game.on_draw(state)
  if state.phase ~= "over" then return end
  qge.draw_rect(560, 230, 800, 560, 0x0C0E18F2)
  qge.draw_text("The ferry leaves", 960, 270, 48, 0xF0E6C8FF, "middle")
  for i, one in ipairs(QUEUE) do
    local right = state.answers[i]
    qge.draw_text(one.name, 620, 320 + i * 56, 26, right and 0xA8C8B8FF or 0xE07060FF)
    qge.draw_text(one.wrong or "all in order", 1300, 320 + i * 56, 26, right and 0xA8C8B8FF or 0xE07060FF, "right")
  end
  qge.draw_text(state.right .. " of " .. #QUEUE .. " stamped right", 960, 724, 30, 0xF8D070FF, "middle")
end

return game
