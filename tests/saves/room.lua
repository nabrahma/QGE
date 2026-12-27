-- The game that made room-1.qgs and room-2.qgs. Neither may ever change: tests of today have to read what was saved then.
local hero = { shape = "box", solid = true, radius = 0.4, clip = "run", hp = 3 }
function hero.on_spawn(me, state) me.bag = { "rope", "lamp" } state.hero = me end
function hero.on_tick(me, state) if state.ticks % 40 == 0 then me.vx = -me.vx me:play("turn") end end
local coin = { sensor = true, radius = 0.3, glow = 2 }
function coin.on_touch(me, other, state) state.coins = state.coins + 1 state.last = me me:remove() end
local game = { scene = "hall", kinds = { hero = hero, coin = coin } }
function game.new_state() return { ticks = 0, coins = 0, seen = { hall = true }, dice = 0 } end
function game.on_start(state) state.hero.vx = 3 qge.shake(0.2, 200) qge.music("rain") end
function game.on_tick(state)
  state.ticks = state.ticks + 1
  state.dice = state.dice + qge.random(6)
end
return game
