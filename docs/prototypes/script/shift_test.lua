-- Plays the sample shift in game/ against a fake engine. usage: lua shift_test.lua <game folder>
local dir = assert(arg[1], "usage: lua shift_test.lua <game folder>")
package.path = dir .. "/?.lua"
local desk, next_id, drawn, sounds = {}, 0, {}, 0
qge = {
  add_paper = function(doc, x, y, a) assert(math.type(x) == "integer" and math.type(y) == "integer"); next_id = next_id + 1; desk[next_id] = { doc = doc, fields = {} }; return next_id end,
  slide_paper = function(id, x, y, t) assert(desk[id]) end, remove_paper = function(id) assert(desk[id]); desk[id] = nil end,
  set_text = function(id, f, t) assert(#t <= 155); desk[id].fields[f] = t end, play = function() sounds = sounds + 1 end,
  draw_text = function(t, x, y, s) assert(s >= 24); drawn[#drawn + 1] = t end, draw_rect = function() end,
}
local game, data = dofile(dir .. "/main.lua"), require "shift_data"
for name, doc in pairs(game.docs) do for _, it in ipairs(doc.items) do assert(it.x >= 0 and it.y >= 0 and it.y + (it.h or it.size) <= doc.h, name .. " item outside its paper") end end
local function play(pick)
  desk, drawn = {}, {}; local s = game.new_state(); game.on_start(s); local input = { x = 0, y = 0, pressed = false }
  for i = 1, #data.calls do
    assert(s.phase == "call" and s.call == i and desk[s.slip].fields.request == data.calls[i].text)
    local a = pick(i); local before = s.call
    game.on_stamp(s, { art = "connect", paper = s.slip, doc = "slip", x = 0, y = 0 }); assert(s.phase == "call", "ink on the slip must not decide")
    game.on_stamp(s, a == 0 and { art = "refuse", paper = s.slip, doc = "slip" } or { art = "connect", paper = 1, doc = "directory", region = "person", value = a })
    assert(s.phase == "wait"); game.on_stamp(s, { art = "refuse", paper = s.slip, doc = "slip" }); assert(s.answers[before] == a, "a stamp during the wait must not count")
    for _ = 1, 89 do game.on_tick(s, input) end assert(s.phase == "wait"); game.on_tick(s, input)
  end
  assert(s.phase == "report"); game.on_draw(s); local wrong = 0; for _, t in ipairs(drawn) do if t:find "should be" then wrong = wrong + 1 end end return wrong
end
assert(play(function(i) return data.calls[i].want end) == 0); assert(play(function() return 7 end) == #data.calls); assert(play(function(i) return i == 3 and 3 or data.calls[i].want end) == 1)
print("SAMPLE SHIFT PASSED")
