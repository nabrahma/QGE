-- Tallow: a candle climbs a drowned bell tower to ring its last bell. The rules of the game; how he moves stands in things/hero.lua and runner.lua.
local WORLD = require "world"
local hud = require "hud"

local AGAIN = 90                                           -- ticks from going out to the bench

local game = {}
game.kinds = {
  tallow = require "things/hero", beetle = require "things/beetle", moth = require "things/moth", spitter = require "things/spitter", drop = require "things/drop",
  ringer = require "things/ringer", wave = require "things/wave", bench = require "things/bench", gift = require "things/gift", candles = require "things/candles",
  thorns = require "things/thorns", crack = require "things/crack", lift = require "things/lift", gate = require "things/gate", lever = require "things/lever", cord = require "things/cord",
}
game.scene = WORLD.names[1]
game.version = 2                                           -- 1: z was the depth, and y was up
game.achievements = {
  { id = "bench", name = "A place to sit", says = "Rest on a bench." },
  { id = "cellar", name = "Behind the wall", says = "Find the candle maker's cellar." },
  { id = "bell", name = "It still rings", says = "Ring the last bell." },
}

function game.new_state()
  return {
    world = WORLD.new(), full = 5, hp = 5, falls = 0, ticks = 0,
    draught = false, hooks = false, updraught = false,     -- what he can do by now, see things/gift.lua
    lit = {},                                              -- candles he has lit since he rested last
    map = false, won = false, quiet = 0,                   -- quiet: ticks since the bell rang
    near = "", near_left = 0,                              -- what the key for `use` would do here
    says = "", says_left = 0, place = "", place_left = 0,  -- words at the lower edge; the name of the room he has come into
    fight = false,                                         -- the ringer is awake
    told = { walk = false, jump = false, attack = false, dash = false, rest = false },                                             -- which keys need no telling any more
    safe_x = 0, safe_z = 0, back_left = 0,                 -- where thorns send him back to, and for how long they cost nothing then
  }
end

function game.on_start(state) WORLD.start(state.world) end

local function words(state, hero, input)
  if state.place ~= state.world.room then state.place, state.place_left, state.says_left = state.world.room, 200, 0 end
  for _, name in ipairs { "place_left", "says_left", "near_left" } do state[name] = math.max(0, state[name] - 1) end
  if input.move_x ~= 0 then state.told.walk = true end
  for _, action in ipairs { "jump", "attack" } do
    if input:pressed(action) then state.told[action] = true end
  end
  if state.draught and input:pressed("dash") then state.told.dash = true end
end

function game.on_tick(state, input)
  qge.music(state.fight and "toll" or "drips", { fade = state.fight and 20 or 90, volume = 0.8 })
  local hero = qge.find("Tallow")
  if WORLD.tick(state.world, hero) then return end
  state.back_left = math.max(0, state.back_left - 1)
  state.ticks = state.ticks + 1
  if state.won then
    state.quiet = state.quiet + 1
    if state.quiet > 240 and input:pressed("use") then
      for name, value in pairs(game.new_state()) do state[name] = value end
      qge.load_scene(game.scene)
    end
    return
  end
  if input:pressed("first") or input:pressed("menu") and state.map then state.map = not state.map end
  words(state, hero, input)
  if state.world.room == "cellar" then qge.achieve "cellar" end
  if hero.hp <= 0 and hero.time == AGAIN then
    state.falls, state.hp, state.lit = state.falls + 1, state.full, {}
    WORLD.back(state.world)
  end
end

-- What was called y when that was up is called z now. The places of the things themselves QGE turns.
function game.on_load(state, version)
  if version >= 2 then return end
  local function rename(where, ...)
    for _, name in ipairs { ... } do
      local old = name .. "y"
      if where[old] then where[name .. "z"], where[old] = where[old], nil end
    end
  end
  rename(state, "safe_")
  rename(state.world, "to_", "rest_")
  for _, thing in ipairs(qge.things()) do rename(thing, "from_", "to_", "home_", "was_v") end
end

function game.on_draw(state) hud.draw(state) end

return game
