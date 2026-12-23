# 003: what the check found

Every fault was shown with a small program. Fault 1 breaks the promise that a loaded game goes on like the unbroken one, so nothing is merged before it is gone.

**The cause of 1** (technical director): something remembered to save work, `clear_of`, decided what happens. Rule for the module page: *what is only remembered may save work, but never change a result.* And the test that proves it for good: every world can run with nothing remembered (a switch for tests that forgets fields, grids and `clear_of` in every tick), and digests with and without are equal, in the brawl and in 1,000 random rooms with still and moving walls. Save and load at every single tick of random rooms, not only at a few.

1. `move.c:37-49, 124, 299`: `push_out` looks only at walls near where it started. Pushed further into another wall, a thing still counts as clear and stays there: box 4x1x4 at 0, circle 0.5 at 2.8 0 0.1, circle 0.3 at 1.5 0 0; after 60 ticks 0.29 m deep in the pillar. After save and load it gets out, so the two games differ. 1 of 300 random rooms did it without being built for it.
2. `world.c:318`: a thing is put somewhere else, but its children keep where they were: a sword that hangs on the hero hits everybody on the way, and glides across the picture. The whole family stands still, at any depth.
3. `move.c:403`: fast fixed things pass through solid ones: 0.3 m wide at 30 m/s against a standing circle. Look at the way of both, up to the speeds the table allows, or make the table allow less and say so.
4. `world.h:122`: rules cannot tell what an arrow hit first, so it hurts somebody behind the wall it hit. A touch gets `when`, from 0 to 1 within the tick, and touches come in the order of `when`, then a, then b. The header says so, and a test shoots through a thin wall.
5. `scene.c:31`: a tab in a remark or an own field refuses the whole scene. Files written by hand have tabs: they are kept as they are.
6. `save.c:88`: `clip_blend` 5e-10 is accepted, and then the save cannot be loaded. What the functions accept, the save must accept: test it by filling every property with its limits and tiny values.

Held: 300 rooms with ways and 300 with moving walls, hashed bytes, float operations, caches of fields and grids, parents, ids, scene errors, limits.

## Repaired

Every point has a test that fails without its repair; that was tried by taking each repair out again.

1. `push_out` looks up the walls again after every push, so `clear_of` means: in no wall of the whole room. The rule stands in the module page. `WorldWork.forget` is the switch. `world_forgets_1` to `_8` play 1,000 random rooms three times, plain, forgetful, and saved and loaded after every tick; `world_forgets_brawl` compares the brawl.
2. The whole family stands still, at any depth, also when setting `parent` moves it further than a metre. `world_jump_takes_the_family`.
3. Swept, not slowed down: arrows need the speed. Fixed things now move first in a tick. Then everybody in the way of a wall that moved, by velocity, script or parent, walks against it as the wall sees it, and goes that way in the room. So each move meets walls that stand still, and it is exact up to 100 m/s. `world_walls_take_along`. Not covered: a wall that turns fast. The header says so.
4. `Touch.when`, in the order asked for. Whoever stopped touching did so at 0. The normal is now the one where they met, not the one where the arrow ended. Found on the way: an arrow that starts inside somebody and leaves in the same tick was never noticed, so shots from right in front missed. It touches at 0 now. `world_touch_wall_before_whom_it_hides`, `world_touch_when_matches_small_steps`.
5. Tabs stay in remarks and own fields, in files, saves and through `world_set_own`. Names and assets still refuse them. `world_scene_by_hand`.
6. The save takes every `clip_left` above 0. The test found one more: `camera_soft` 1e-45 made the camera's place endless. Below a tenth of a tick the camera is glued now. `world_save_takes_what_the_functions_take`.
