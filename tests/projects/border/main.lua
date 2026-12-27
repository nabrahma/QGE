-- A border post, the second desk of QGE's tests: a person in the window, a passport of two pages with a photo, a permit, stamps of its own,
-- and a counter on which papers lie small. A visitor comes, his papers are compared and stamped, and he gets them back.
local visitors = require "visitors"

local COUNTER_Y, WINDOW_X = 422, 960
local game = {
  docs = require "docs",
  stamps = {
    admitted = { text = "ADMITTED", color = 0x2C6E3FEB, frame = "double", key = 1 },
    refused = { picture = "refused", w = 230, h = 79, color = 0xB02620EB, key = 2 },
  },
  desk = { picture = "booth", areas = { { name = "counter", x = 480, y = 0, w = 960, h = 492, small = 0.3 } } },
}

function game.new_state()
  return { phase = "comes", visitor = 1, wait = 60, passport = 0, permit = 0, verdict = "", right = 0, notices = 0 }
end

function game.on_start(state)
  local rules = qge.add_paper("rules", 230, 790)
  qge.lock(rules, true)
  qge.hold(nil)
end

local function give_papers(state)
  local v = visitors[state.visitor]
  state.passport = qge.add_paper("passport", 860, 300)
  state.permit = qge.add_paper("permit", 1080, 300)
  qge.set_picture(state.passport, "photo", v.photo)
  qge.set_text(state.passport, "name", v.name)
  qge.set_text(state.passport, "born", v.born)
  qge.set_text(state.passport, "number", v.number)
  qge.set_text(state.permit, "name", v.permit)
  qge.set_text(state.permit, "until", v.till)
  qge.set_text(state.permit, "reason", v.reason)
  qge.slide_paper(state.passport, 860, COUNTER_Y, 20)
  qge.slide_paper(state.permit, 1080, COUNTER_Y, 20)
  qge.play "ring"
end

function game.on_click(state, click)                    -- turns the page
  if click.doc == "passport" then qge.set_page(click.paper, click.page % 2 + 1) end
  if click.doc == "notice" then qge.remove_paper(click.paper) end
end

function game.on_stamp(state, stamp)
  if state.phase == "desk" and stamp.region == "visa" then
    state.verdict = stamp.art
    qge.hold(nil)                                       -- what is stamped is stamped
  end
end

local function judge(state)
  local why = visitors[state.visitor].why
  if (state.verdict == "admitted") == (why == "") then
    state.right = state.right + 1
    return
  end
  state.notices = state.notices + 1
  local notice = qge.add_paper("notice", 1560, 1240)
  qge.set_text(notice, "why", why == "" and "All papers were in order." or why)
  qge.slide_paper(notice, 1560, 860, 40)
end

function game.on_drop(state, drop)                      -- both on the counter, one of them stamped: he takes them and goes
  if state.phase ~= "desk" or state.verdict == "" then return end
  local passport, permit = qge.paper(state.passport), qge.paper(state.permit)
  if passport and permit and passport.area == "counter" and permit.area == "counter" then
    judge(state)
    qge.slide_paper(state.passport, 900, 260, 20)
    qge.slide_paper(state.permit, 1020, 260, 20)
    state.phase, state.wait = "goes", 60
  end
end

function game.on_tick(state, input)
  if state.phase == "desk" or state.phase == "over" then return end
  state.wait = state.wait - 1
  if state.phase == "goes" and state.wait == 40 then
    qge.remove_paper(state.passport)
    qge.remove_paper(state.permit)
  end
  if state.wait > 0 then return end
  if state.phase == "comes" then
    give_papers(state)
    qge.hold "admitted"
    state.phase = "desk"
  elseif state.visitor == #visitors then
    state.phase = "over"
  else
    state.visitor, state.verdict = state.visitor + 1, ""
    state.phase, state.wait = "comes", 60
  end
end

function game.on_draw_under(state)
  local v = visitors[state.visitor]
  local seen = state.phase == "over" and 0 or state.phase == "desk" and 60 or state.phase == "comes" and 60 - state.wait or state.wait
  local side = state.phase == "comes" and seen - 60 or 60 - seen
  if seen > 0 then qge.draw_image(v.face, WINDOW_X - 120 + side, 40, 240, 300, { color = 0xFFFFFF00 + seen * 255 // 60 }) end
  if state.phase == "desk" then qge.draw_text(v.says, 1300, 120, 30, 0xE4D9C3FF) end
  qge.draw_text(("Visitor %d of %d"):format(state.visitor, #visitors), 60, 60, 30, 0xB9C2BDFF)
end

function game.on_draw(state)
  if state.phase ~= "over" then return end
  qge.draw_rect(560, 560, 800, 300, 0x20262AF0)
  qge.draw_text("THE GATE IS CLOSED", 960, 610, 48, 0xE4D9C3FF, "middle")
  qge.draw_text(("%d of %d visitors were judged right."):format(state.right, #visitors), 960, 720, 32, 0xE4D9C3FF, "middle")
end

return game
