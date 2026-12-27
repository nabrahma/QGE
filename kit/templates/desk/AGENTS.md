# How to make this game

This folder is a game for QGE, an engine for three kinds of games: at a desk, like Papers, Please, in a room seen from above, like Hades, and in rooms seen from the side, like Hollow Knight. This one is a desk game. You write Lua 5.5, the program `qge` runs it. No window is needed. This page is enough to begin.

## The program
Its full path is in `.qge/program`. In bash: `"$(cat .qge/program)" check`. In PowerShell: `& (Get-Content .qge/program -Encoding utf8) check`. Keep the quotes, for the path can have spaces. Below it is called `qge`. If that file is missing, ask where QGE is.

## The loop
1. Write a small part of the game. `qge api` lists every function, `qge api add_paper` shows one with an example.
2. `qge check` finds most mistakes and says where and how to repair them. After every change.
3. `qge play` plays everything in `tests/` and tests what must be true. `qge help play` shows how to write one, and how to let a bot play with twenty kinds of luck.
4. `qge shot --at 90` makes a picture of tick 90, as the player sees it. Look at it: no test sees that something is ugly or covered. `qge shot --sheet 0:600:50` shows many moments in one picture, `--input tests/start.play` lets a script or a bot play until then, `--crop 600,300,480,270` shows a part of it large.
5. `qge state --at 90` prints what the game remembers, with the names that tests use. `--diff 60` prints only what changed since tick 60, and `--path state.score --changes` every tick in which that one value became another.

The last line of every command is `OK ...` or `FAIL ...`. After FAIL, read the lines above it. `qge help <command>` has the rest.

## The files
When you add or remove some, change this list: whoever comes next reads it.
- `main.lua` has the rules: the functions that QGE calls. It must end with `return game`.
- `docs.lua` and `documents/` have the kinds of paper, `shift_data.lua` the people, the calls and what is right. Change them as you like.
- `tests/*.play` are scripts of what a player does, `tests/*.lua` are bots that look at the state and decide. `qge play` plays them all. Keep `start.play` true, and add more.
- `.qge/` is made by `qge`: pictures, recordings. Do not write there. `project.qge` belongs to the editor.

## How a game works
- The screen is 1920 x 1080 and 0 0 is its upper left corner. 60 ticks are a second.
- `game.docs` says what kinds of paper there are. `qge.add_paper` puts one on the desk, by its centre. `qge api Doc` shows how to write them.
- The player moves papers with the left button. `game.stamps` says which stamps there are: the keys 1 to 9 take one, the right button prints it, and `on_stamp` says which paper and which region was hit. A game without `game.stamps` has none. `qge.hold(nil)` puts them away for a while.
- `on_click` hears which paper and which region was clicked, `on_drop` which paper was let go, on which other one and in which area. The areas are in `game.desk`: name one "counter" and make papers small there, and handing something over is one `on_drop`. `qge.paper(id)` says at any time where a paper lies.
- A kind of paper can be a file too, `documents/letter.doc`: easier to read when it has much on it. `qge help document` shows one. `[picture]` or `picture =` puts `assets/images/zoe.png` on it, `qge.set_picture` another one on a single paper. A booklet has several pages, and `qge.set_page` turns them.
- A person at a window, a clock, a face: `qge.draw_image("zoe", 840, 40, 240)`. `face@4x1.png` is a sheet of four pictures with the name `face`, and `{ frame = 2 }` takes the third.
- For a button of your own: draw it in `on_draw`, and ask in `on_tick` whether `input.pressed` was inside of it. `on_draw` draws on top of the papers, `on_draw_under` on the desk below them.

## With a room
- Instead of a desk a game can have a room, with things that walk, strike and find their way around walls. Every kind of them is a file in `things/`. `qge api Game` shows `kinds` and `scene`, `qge api Kind` how one of them lives, `qge help scene` how the room is written.
- Look at it from the first day on: `qge shot` shows the room with its light and shadows, `qge state --path room` says where everybody is, in metres. What stands between the camera and the hero hides the hero: make walls at the near side low.
- A thing looks like one of the built-in shapes, `model = "capsule"`, or like a file of yours: `assets/models/tree.glb` is `model = "tree"`, `assets/images/ghost.png` is `sprite = "ghost"`. `qge check` makes them ready. A bright pink box in a picture is one that is missing.
- Pictures can be made by scripts: `qge help art` is about pixel art that Lua draws, `qge help look` about seeing one image or model alone, `qge help blender` about models from Blender without a window, and `qge help style` about colours and sizes that all of them keep to.
- Menus with keys, mouse and gamepad, what people say and what one answers, short films: `qge add menu`, `talk` or `film` puts a file for it into the game, which you may change. Do not write one from nothing.

## Traps
- Everything that the game must remember is in `state`, or in a thing of the room such as `me.hp`: numbers, texts and tables of them. A `local` that changes at the top of a file is forgotten when the game is loaded, and `qge check` says so.
- `state` takes fractions, but nothing endless: `1 / 0` is an error. On the desk, places and sizes are whole numbers: divide with `//` there.
- `qge.random(n)` is the only chance. There is no clock: count ticks in `state`. No `print`: use `qge.log`.
- `on_draw` may read `state` and never change it.
- Colours are `0xRRGGBBAA`: red, green, blue, and how solid it is. `0xFFCC00FF` is yellow, `0xFFCC00` cannot be seen.
- `clips.txt` says how long each animation of a model lasts, for the rules. QGE writes it, sorted, and never takes a line away. Keep it in Git and do not correct it by hand: without it every animation counts as half a second.
- A sound of your own is a file `assets/sounds/<name>.wav` or `.ogg`. `qge check` makes it ready for the game. `qge.play("<name>")` plays it, and `qge.music("<name>")` plays it round and round.
- There is no typing. At most 64 papers are on the desk: remove those that are gone.

## Done means
- `qge check` and `qge play` say OK, with a test for each rule and one that plays from the start to the end.
- You looked at pictures of the start, the middle and the end. Every text can be read and nothing covers what the player needs.
- Somebody who has never seen the game knows what to do, wins or loses, and can see why.
- You say what you did not test.
