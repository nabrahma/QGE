# Review of 016, 2026-12-24

By a `reviewer` who did not build it, at b8a29f6. Well built, with one serious fault, one trap and one gap in the tests.

| # | Fault | Where | Decision |
|---|---|---|---|
| 1 | `on_remove` of a thing that has faded runs without a `begin_callback`. When no kind has an `on_tick` in that tick, `qge.spawn` and `qge.play` in it are refused: "qge.spawn works only in on_start, on_stamp and on_tick", and the game stops | `script_room.c`, end of `p_room_tick` | It is a callback like any other |
| 2 | All these `on_remove` share one limit of steps. 400 things that fade in the same tick, each with a loop of 20,000: "script ran too long" | the same line | Each has its own, as with `me:remove()`. Does the message of a full memory name the right one? |
| 3 | No test sees 1 or 2: in all of them some other callback runs before | `script_room_test.c` | A kind with only `on_remove`, which spawns and plays something. And one for 2 |
| 4 | A trap: `if me.hp <= 0 then me.fade_ticks = 20 end` in `on_tick` starts anew in every tick, so the thing never goes | `set` in `world.c` | While something fades, `fade_ticks` can only make it end sooner, or 0 makes it whole again. A number that is not smaller than what is left changes nothing. Who wants to start anew sets 0 first |

To repeat 1, `qge state <folder> --at 200`:

```lua
local game, crate = {}, {}
function crate.on_remove(me, state) qge.spawn("", me.x, me.z, { mark = "disc", fade_ticks = 5 }) end
game.kinds = { crate = crate }
function game.new_state() return { t = 0 } end
function game.on_tick(state) state.t = state.t + 1 if state.t == 100 then qge.spawn("crate", 0, 0, { fade_ticks = 8 }) end end
return game
```

## Repairs, 2026-12-24

By the builder. Each test below failed before its repair.

| # | What was done | Test |
|---|---|---|
| 1, 2, 3 | `begin_callback` for each thing that has faded. The message of a full memory was wrong in every way to go, also in `me:remove()`: it named the callback before, or "the game". `remove_thing` now says whose `on_remove` runs, and gives the name back afterwards. `pcall` gives it back too | `script_room_fades_with_its_own_callback` |
| 4 | The rule is in `set`. It holds from the first count on. Before that the last number holds, or `qge.spawn("imp", x, z, { fade_ticks = 8 })` could not say more than the kind does, and in the editor, where nothing counts, one could not type 20 over 8. When it ends sooner, the picture goes on from what one sees, without a jump and never clearer. No new state: `fade_from` is worked out again. Loading files again in the middle does not start it anew either | `world_fades_only_sooner` (every whole up to 12, every moment, every new number up to 14), `script_room_fades_only_sooner` with exactly the line above |

**0 and then 20 in the same tick** can be told apart from 20: a property is written into the world at once. It starts anew, and both tests say so.

**A test that had to change, because the decision changed what is right:** the end of `world_fades` set 4 a second time and wanted it to start anew. Now it wants it to go on.

**Left as it is:** things that hang on the one that fades share its limit of steps, as with `me:remove()`.
