local data = require "shift_data"

local game = { docs = require "docs", stamps = { connect = { text = "CONNECT", color = 0x226E42EB, frame = "double" }, refuse = { text = "REFUSE", color = 0xB02620EB } } }

function game.new_state()
  return { phase = "call", call = 0, slip = 0, wait = 0, answers = {} }
end

local function next_call(state)
  state.call = state.call + 1
  local call = data.calls[state.call]
  if not call then
    state.phase = "report"
    return
  end
  state.phase = "call"
  state.slip = qge.add_paper("slip", 1440, -200)
  qge.set_text(state.slip, "request", call.text)
  qge.slide_paper(state.slip, 1440, 300, 30)
  qge.play "ring"
end

local function decide(state, answer)
  state.answers[state.call] = answer
  state.phase = "wait"
  state.wait = 90
  qge.slide_paper(state.slip, 2400, 300, 60)
end

function game.on_start(state)
  qge.add_paper("directory", 560, 540)
  next_call(state)
end

function game.on_stamp(state, stamp)
  if state.phase ~= "call" then return end
  if stamp.art == "connect" and stamp.region == "person" then
    decide(state, stamp.value)
  elseif stamp.art == "refuse" and stamp.paper == state.slip then
    decide(state, 0)
  end
end

function game.on_tick(state, input)
  if state.phase ~= "wait" then return end
  state.wait = state.wait - 1
  if state.wait == 0 then
    qge.remove_paper(state.slip)
    next_call(state)
  end
end

local function who(row)
  return row == 0 and "refused" or data.people[row].name .. " " .. data.people[row].number
end

function game.on_draw(state)
  if state.phase ~= "report" then return end
  qge.draw_rect(460, 200, 1000, 640, 0x15120EF0)
  qge.draw_text("END OF SHIFT", 520, 250, 48)
  for i, call in ipairs(data.calls) do
    local right = state.answers[i] == call.want
    local line = "Call " .. i .. ": " .. who(state.answers[i])
    if not right then line = line .. "   should be " .. who(call.want) end
    qge.draw_text(line, 520, 270 + i * 70, 28, right and 0xD8D0C0FF or 0xC8503CFF)
  end
end

return game
