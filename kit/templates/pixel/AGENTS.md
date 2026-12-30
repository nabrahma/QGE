# How to make this game

This folder is a game for QGE, an engine for games at a desk, like Papers, Please, in a room seen from above, like Hades, and in rooms seen from the side, like Hollow Knight. This one is seen from the side, in pixel art. You write Lua 5.5, the program `qge` runs it. No window is needed. This page is enough to begin.

## The program
Its full path is in `.qge/program`. In bash: `"$(cat .qge/program)" check`. In PowerShell: `& (Get-Content .qge/program -Encoding utf8) check`. Keep the quotes, for the path can have spaces. Below it is called `qge`. If that file is missing, ask where QGE is.

## The loop
1. Write a small part of the game. `qge api` lists every function, `qge api spawn` shows one with an example.
2. `qge check` finds most mistakes and says where and how to repair them. After every change.
3. `qge play` plays everything in `tests/` and tests what must be true. `qge help play` shows how to write one, and how to let a bot play with twenty kinds of luck.
4. `qge shot --at 90` makes a picture of tick 90, as the player sees it. Look at it: no test sees that something is ugly or covered. `qge shot --sheet 0:600:50` shows many moments in one picture, `--input tests/start.play` lets a script or a bot play until then, `--crop 600,300,480,270` shows a part of it large.
5. `qge state --at 90` prints what the game remembers, with the names that tests use. `--diff 60` prints only what changed since tick 60, and `--path state.score --changes` every tick in which that one value became another.

The last line of every command is `OK ...` or `FAIL ...`. After FAIL, read the lines above it. `qge help <command>` has the rest.

## The files
When you add or remove some, change this list: whoever comes next reads it.
- `main.lua` has the rules: the functions that QGE calls. It must end with `return game`.
- `world.lua` names the rooms. A new scene needs its name there.
- Every kind of thing has a file in `things/`, with its numbers at the top: `hero.lua`, `crawler.lua`, `bench.lua`, `gift.lua` (something he can do from now on), `goal.lua`. A new one needs its line in `game.kinds`, such as `bat = require "things/bat"`. What several of them share is a file beside `main.lua`. QGE looks for `.lua` files in these two folders and in no other.
- `style.txt` has the colours, how many pixels are a metre, and where the light comes from. `art/*.lua` are the scripts that draw every image of the game into `assets/images/`: `hero.lua`, `foes.lua`, `things.lua` and `places.lua`, the ground and what is far behind.
- `runner.lua` is how the hero runs and jumps, `rooms.lua` leads from one room into the next and knows what was taken, `map.lua` draws the map. They came from `qge help add`, where menus, dialogue and films are, too. They are yours, and how to use each stands at its beginning.
- `scenes/*.scene` are the rooms. They are text, `qge help scene` explains it, and a person paints the land and moves things in the editor.
- `tests/*.play` are scripts of what a player does, `tests/*.lua` are bots that look at the state and decide. `qge play` plays them all. Keep `start.play` true, and add more.
- `.qge/` is made by `qge`: pictures, recordings. Do not write there. `project.qge` belongs to the editor.

## How a room from the side works
- `side = yes` in [scene]. Places are metres, as in Blender: x to the right, z up. y is only how far away a picture is: 8 is a pillar far behind that moves slowly when the camera moves, -2 is a branch in front of everybody. Whoever plays stands at y = 0. Pictures at the same y may flicker: give each layer its own. Functions that take x and y in other games take x and z here.
- The ground is the land: the rows below [land], one letter for each square metre. `#` is solid, `.` is air, `=` a platform one can jump through from below, `/` and `\` are slopes, `ab` and `cd` gentle ones over two cells. QGE rounds and roughens it in the picture, and lays an image along its edge if `land_edge` names one. `qge.set_land` changes it: a wall that breaks.
- `at` in [land] is the place of its lower left corner in the world, not only in the room. Rooms whose lands touch are neighbours: whoever runs out of one comes into the other at the same place. Leave the same opening in both, and make it 3 metres high or more.
- The world does gravity, walls, slopes, and platforms that move (a solid, fixed thing with a velocity). A kind sets `me.vx` and `me.vz`, and reads `me.on_ground`, `me.on_wall`, `me.stands_on`. `qge api Thing --all` lists the rest.
- How high and far he gets decides what a room may look like: with `jump = 3.3` a step of 3 metres is the highest, and he runs 7.5 metres in a second, so a gap of 5 metres is wide. Whoever builds a room lets a bot jump through it.
- A turn of 90 looks right, -90 left, 180 up, 0 down. `qge.hit(me, { turn = 0, width = 130 })` strikes downwards.
- In every tick `on_tick` of `main.lua` runs first, then that of each thing, the oldest first, then `on_touch`. `qge api Game` and `qge api Kind` show all functions that QGE calls. What stands in the table of a kind is what each of its things begins with. A scene or `qge.spawn` can say something else for one of them.
- What was taken or opened stays so with `WORLD.take(state.world, me)`, and `WORLD.taken` in `on_spawn` asks for it. All else in a room begins anew when one comes back.

## How its pictures are made
- Change a number in `art/hero.lua`, then `qge art`, then `qge look hero_run`. Look at the picture it names, say what is wrong, and do it again, three times at least. `qge look` without a name shows all images beside each other: a new one has to look as if the same hand had made it. `qge help art` has every function.
- 20 pixels are a metre, so the hero of 44 pixels has `sprite_height = 2.2`, and one pixel of an image is 5 of the screen, because `camera_distance = 16.62` shows 10.8 metres from top to bottom. `qge check` says when a sprite has pixels of another size, or an image a colour that is not in `style.txt`. A new material gets a new ramp there.
- `things/hero.lua` says when which picture is shown, `art/hero.lua` what is on it. The blow hurts when its second picture shows: keep it so. An image that somebody painted or changed by hand stays as it is: `qge art` says so and leaves it. `name@6x1.png` has six pictures side by side.
- A figure that turns, or has very many moves, is easier as a model that becomes pixels: a script for Blender in `art/knight.js`, `qge blender <file>`, and `model = "knight"` in a script of `art/`. `qge help blender` shows one.

## Traps
- Everything that the game must remember is in `state`, or in a thing of the room such as `me.hp`: numbers, texts and tables of them. A `local` that changes at the top of a file is forgotten when the game is loaded, and `qge check` says so.
- `state` takes fractions, but nothing endless: `1 / 0` is an error.
- `qge.random(n)` is the only chance. There is no clock: count ticks in `state`. No `print`: use `qge.log`.
- `on_draw` may read `state` and never change it.
- Colours are `0xRRGGBBAA`: red, green, blue, and how solid it is. `0xFFCC00FF` is yellow, `0xFFCC00` cannot be seen.
- `clips.txt` says how long each animation of a model lasts, for the rules. QGE writes it, sorted, and never takes a line away. Keep it in Git and do not correct it by hand: without it every animation counts as half a second.
- Every thing has a body, a circle of half a metre, unless it says `shape = "none"`. Whoever runs is better a box. `scale` makes the body larger, too, and whatever hangs on the thing.
- A thing that was removed is gone, and to ask it for anything but `gone` is an error. If you keep one in a field, ask `me.target.gone` first.
- A sound of your own is a file `assets/sounds/<name>.wav` or `.ogg`. `qge check` makes it ready for the game. `qge.play("<name>")` plays it, and `qge.music("<name>")` plays it round and round.
- The names of keys in a hint come from `qge.key("use")`, never from you: a player may have a gamepad, or have changed them.

## Done means
- `qge check` and `qge play` say OK, with a test for each rule and one that plays from the start to the end.
- You looked at pictures of the start, the middle and the end. Every text can be read and nothing covers what the player needs. In a fight one sees at every moment where the hero is, what is dangerous and where to go.
- Somebody who has never seen the game knows what to do, wins or loses, and can see why.
- You say what you did not test.
