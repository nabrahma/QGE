-- Ember Hall: a keeper of lamps in a burnt hall. The rules of the game; what a hit feels like stands in feel.lua.
local feel = require "feel"
local moment = require "moment"
local waves = require "waves"
local hud = require "hud"
local look = require "look"
local sound = require "sound"

local game = {}

game.kinds = {
  keeper = require "keeper",
  husk = require "husk",
  shard = require "shard",
  ripple = require "ripple",
}
game.scene = "porch"

function game.new_state()
  return {
    room = "porch", ticks = 0, wounds = 0, falls = 0,
    last_blow = -100,                                      -- when a foe last began to strike, see turns.lua
    now = moment.new(), come = waves.new(),
    quiet = 0,                                             -- ticks since the last one of the room fell
    walked = false, struck = false, dashed = false,        -- which keys need no telling any more
  }
end

-- The same room from its beginning.
local function again(state)
  local falls = state.falls
  for name, value in pairs(game.new_state()) do state[name] = value end
  state.falls = falls
  qge.load_scene(state.room)
end

function game.on_tick(state, input)
  local still = moment.tick(state, input)
  local keeper = qge.find("Keeper")
  state.walked = state.walked or input.move_x ~= 0 or input.move_z ~= 0
  state.struck = state.struck or input:pressed("attack")
  state.dashed = state.dashed or input:pressed("dash")
  if still then return look.tremble(state.now.stop) end
  state.ticks = state.ticks + 1
  if keeper.hp <= 0 then
    if keeper.time >= feel.keeper.again then
      state.falls = state.falls + 1
      again(state)
    end
  elseif state.quiet > 0 then
    state.quiet = state.quiet + 1
    if state.quiet > 90 and input:pressed("use") then again(state) end
  elseif waves.tick(state) then
    state.quiet = 1
    sound "quiet"
  end
end

function game.on_draw(state) hud.draw(state) end

return game
