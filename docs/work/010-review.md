# Review of 010, Ember Hall (2026-12-25)

`reviewer` and `qa-tester` on 8d09829. Their copies and bots lie in `build/tmp/review010` and `build/tmp/qa010` of the worktree `agent-ab53afec9a4f7649e`; everything that proves a fault belongs into `samples/ember-hall/tests/` in the end.

**Decided:** when the last foe of a room falls, the danger is over in the same tick. Shots and rings become sparks, every sign on the ground goes, and nothing hurts the keeper until the next room begins. This settles 1, 2 and 3.

| | Fault | Where | Shown by |
|---|---|---|---|
| 1 | Who falls just after the last foe is revived half dead: 1 candle, `doing` stays "fallen", no dash, hit or throw until the next room | `lamp.lua:40`, `keeper.lua:34` | `qge play R/zombie --bot R/z.lua` |
| 2 | A room is won, then a shot in flight kills him and the room is lost | shots, the ring of the oldest warden | QA 2: cleared in tick 237, falls in 281 |
| 3 | The red warning of a husk stays on the ground through the end picture: seeds 3, 4 and 6 | `elder.lua:150` removes the husks without `foe.drop_signs` | `qge play R/arc --bot .../win.lua --seed 3` |
| 4 | After about 25 minutes the game stops: `qge.sin: degrees must be from -1000000 to 1000000` | `hud.lua:33`, `hud.lua:92`, every `sin(counter * n)` | QA 1. The engine takes every angle from 018 on (point 10); until then the counters go round |
| 5 | E pressed during the pause takes a boon afterwards | `gift.lua:28` does not ask `state.deaf` | `qge play R/pausegift --bot R/pg.lua` |
| 6 | A dash that ends in a pit throws him 1.5 m sideways in one tick | Cistern | QA 3: x -5.23, z 2.96, next tick z 1.44. He stops at the edge or gets across, one of the two, and the way there is seen |
| 7 | With all nine boons the door never opens | `main.lua:55` | a normal game does not get there; one line all the same |
| 8 | The band of the end hides the chosen boons, the third is cut and the fourth nearly gone | `hud.lua` | `qge shot --at 9850 --size 1920x810`. The list also is too small for a television: 24 units at least, or symbols |
| 9 | With a gamepad the hints name keys: "E: take it", "Space dash" | `hud.lua` | repaired on `duet`: first with `input.gamepad`, then with `qge.key`, which also knows keys that were changed |

**What the gate did not prove.** Each of these planted faults passed all 16 tests: a chosen boon gives nothing; the door opens without a choice; the porch leads straight to the hearth; a fall loses all boons and leads back to the porch; the lamp heals nobody; embers fly through walls. Two of them passed all of `tools/ember_hall.py`. So `win.lua` has to say at the end which rooms it saw, in their order, and how many boons it holds; a fall with boons in a later room needs a test, and so do the healing lamp and the ember at a wall.

**The gate can fail by chance:** `win.lua:112` says "end" from tick 36,000 on, which is also the engine's limit, and a bot is not asked in the tick after a press. End at 35,900.

**Held:** seeds 1 to 21 reach the end; saves, loads and scripts loaded anew at least every 60 ticks, also in the last fight; 30,000 ticks of random dashing in empty rooms, but for 6; no foe stuck in two minutes of running away; all buttons at once; falls in every room; "once more" is a new game.

**Not tested:** a gamepad's stick, a real window, rewinding in the editor.
