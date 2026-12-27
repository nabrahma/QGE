-- The room that the tests play: a hero, a crowd of imps that never ends, arrows and two scenes.
local game = {}
game.kinds = { hero = require "hero", imp = require "imp", arrow = require "arrow", torch = require "torch" }
game.scene = "arena"

function game.new_state()
  return { score = 0, best = 0, deaths = 0, wave = 0, crowd = 200, since = 0 }
end

function game.on_start(state)
  game.fill(state)
end

function game.fill(state)
  for _ = #qge.things("imp"), state.crowd - 1 do
    local x, z = qge.random(270) / 10 - 13.5, qge.random(170) / 10 - 8.5
    qge.spawn("imp", x, z, { hp = 20 + qge.random(20), pace = 0.8 + qge.random(10) / 10 })
  end
end

function game.on_tick(state, input)
  state.since = state.since + 1
  local hero = qge.find("Zoe")
  if not hero then qge.music(nil, { fade = 90 })
  elseif hero.hp < 70 then qge.music("fight", { fade = 20, volume = 0.8 })
  else qge.music("calm", { fade = 150, volume = 0.6 }) end
  if state.since % 90 == 0 then
    state.wave = state.wave + 1
    if hero then game.fill(state) end
  end
  if not hero and state.since > 120 then
    state.deaths = state.deaths + 1
    state.since = 0
    qge.load_scene(state.deaths % 2 == 0 and "arena" or "cellar")
  end
end

local function bar(thing, most, color)
  local x, y, seen = qge.to_screen(thing, 1.3)
  if not seen or thing.hp >= most then return end
  qge.draw_rect(x - 24, y, 48, 6, 0x000000A0)
  qge.draw_rect(x - 24, y, 48 * thing.hp // most, 6, color)
end

function game.on_draw(state)
  local hero = qge.find("Zoe")
  for _, imp in ipairs(qge.things("imp")) do bar(imp, 20, 0xD04030FF) end
  qge.draw_text(("Score %d   best %d"):format(state.score, state.best), 40, 30, 36)
  if hero then
    qge.draw_rect(40, 1010, 400, 24, 0x00000080)
    qge.draw_rect(40, 1010, math.max(0, hero.hp) * 4, 24, 0xD04030FF)
  end
end

return game
