-- Ember Hall: a keeper of lamps walks through a burnt hall. The rules of the game; what a hit feels like stands in feel.lua.
local awards = require "awards"
local boons = require "boons"
local ember = require "things/ember"
local feel = require "feel"
local foe = require "foe"
local hud = require "hud"
local look = require "look"
local moment = require "moment"
local pause = require "pause"
local stone = require "things/stone"
local turns = require "turns"
local waves = require "waves"

local game = {}

game.kinds = {
  keeper = require "things/keeper", ember = ember { team = 1 }, fire = require "things/fire",
  husk = require "things/husk", spitter = require "things/spitter", warden = require "things/warden", elder = require "things/elder", ring = require "things/ring",
  spit = ember { team = 2, tint = "#ff5200", lamp = "#ff5a20", trail = "#ff4a10", left = 150 },
  lamp = require "things/lamp", gift = require "things/gift", door = require "things/door",
  sign = foe.SIGN, shard = require "things/shard", ripple = require "things/ripple", flame = require "things/flame",
  wall = stone.wall, pillar = stone.pillar, bench = stone.bench, pit = stone.pit, edge = stone.edge,
  plate = stone.plate, foot = stone.foot, rubble = stone.rubble, banner = stone.banner,
}
game.scene = feel.start.room
game.version = 2                                           -- 1: z grew towards the camera, and y was up
game.achievements = awards.list

-- What begins anew with every room.
local function fresh(state)
  state.now, state.come = moment.new(waves.room(state).far), waves.new()
  state.last_blow = state.ticks - 100                      -- when a foe last began to strike, see turns.lua
  state.fell_x, state.fell_y = 0, 0                        -- where the last foe fell
  state.won = false                                        -- true from that very tick on, see peace.lua
  state.quiet = 0                                          -- ticks since then
  state.open, state.leaving = 0, 0                         -- 1 when he has chosen, and ticks since he stands in the door
  state.age = 0                                            -- ticks since he came in
  state.came_with = state.wounds                           -- wounds, for awards.lua
end

function game.new_state()
  local state = {
    room = feel.start.room, ticks = 0, wounds = 0, falls = 0,
    boons = { table.unpack(feel.start.boons) },            -- what he has chosen. It goes with him from room to room, as do these:
    paused = false, deaf = false,                          -- deaf: presses from before this moment do not count
    walked = false, struck = false, dashed = false, threw = false,                   -- which keys need no telling any more
  }
  state.hp, state.embers = boons.life(state), boons.embers(state)
  fresh(state)
  return state
end

local function enter(state, room)
  state.room = room
  fresh(state)
  qge.load_scene(room)
end

-- The editor begins in the room that is open there, and `qge shot --set room=hearth` in that one.
function game.on_start(state)
  local here = qge.room().place or game.scene
  if here ~= game.scene then
    state.room = here
    fresh(state)
  elseif state.room ~= here then enter(state, state.room) end
end

-- Three boons in front of the door.
local function offer(state)
  local door, three = qge.find("Door"), boons.offer(state)
  if #three == 0 then state.open = 1 end                   -- he has all of them
  for i, id in ipairs(three) do
    qge.spawn("gift", door.x + (i - 2) * 3.1, door.y - 2.6, { boon = id })
  end
end

local function after_the_fight(state, input, keeper)
  state.quiet = state.quiet + 1
  if state.leaving > 0 then
    state.leaving = state.leaving + 1
    if state.leaving > feel.fade.out then
      state.hp, state.embers = keeper.hp, keeper.most
      enter(state, waves.room(state).next)
    end
  elseif waves.room(state).next then
    if state.quiet == feel.gifts.after then offer(state) end
  elseif state.quiet == feel.gifts.after then
    state.now.whole = true
    awards.whole(state)
  elseif state.quiet > feel.lamp.told and input:pressed("use") then
    for name, value in pairs(game.new_state()) do state[name] = value end
    qge.load_scene(state.room)
  end
end

-- Two pieces of the same length and with the same chords, so one can take over from the other in the middle of a bar. The wild one
-- plays from the first foe of a room to the last.
local function music(state)
  local begun = state.come.sent > 0 or state.come.wave > 1
  if begun and not state.won then qge.music("fight", { fade = 50 }) else qge.music("calm", { fade = 150, volume = 0.9 }) end
end

function game.on_tick(state, input)
  music(state)
  if pause.tick(state, input) then return end
  local still = moment.tick(state, input)
  local keeper = qge.find("Keeper")
  state.walked = state.walked or input.move_x ~= 0 or input.move_y ~= 0
  state.struck = state.struck or input:pressed("attack")
  state.dashed = state.dashed or input:pressed("dash")
  state.threw = state.threw or input:pressed("special")
  if still then return look.tremble(state.now.stop, turns.foes()) end
  state.ticks, state.age = state.ticks + 1, state.age + 1
  if keeper.hp <= 0 then
    if keeper.time >= feel.keeper.again then               -- the same room again, with all candles and what he had chosen
      state.falls = state.falls + 1
      state.hp, state.embers = boons.life(state), boons.embers(state)
      enter(state, state.room)
    end
  elseif state.quiet > 0 then
    after_the_fight(state, input, keeper)
  elseif waves.tick(state) then
    state.quiet = 1
    awards.won(state, not waves.room(state).next)
  end
end

function game.on_load(state, version)
  if version >= 2 then return end
  state.fell_y, state.fell_z = -(state.fell_z or 0), nil
  state.now.kick_y, state.now.kick_z = -(state.now.kick_z or 0), nil
end

function game.on_draw(state)
  if state.paused then pause.draw(state) else hud.draw(state) end
end

return game
