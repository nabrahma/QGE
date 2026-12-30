# How to make this game

This folder is a game for QGE, an engine for three kinds of games: at a desk, like Papers, Please, in a room seen from above, like Hades, and in rooms seen from the side, like Hollow Knight. This one is in a room. You write Lua 5.5, the program `qge` runs it. No window is needed. This page is enough to begin.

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
- Every kind of thing has a file in `things/`, with its numbers at the top: `hero.lua`, `imp.lua`, `mark.lua` (the light before a blow), `door.lua`, `torch.lua`. A new one needs its line in `game.kinds`, such as `bat = require "things/bat"`. What several of them share is a file beside `main.lua`. QGE looks for `.lua` files in these two folders and in no other. What is only to be seen needs no kind: `qge.spawn("", x, y, { ... })`.
- `scenes/*.scene` are the rooms: where everything stands, the light, the camera. They are text, `qge help scene` explains it, and a person changes them in the editor.
- `tests/*.play` are scripts of what a player does, `tests/*.lua` are bots that look at the state and decide. `qge play` plays them all. Keep `start.play` true, and add more.
- `.qge/` is made by `qge`: pictures, recordings. Do not write there. `project.qge` belongs to the editor.

## How a room works
- Places are metres, as in Blender: x to the right, y away from the camera, z up. A bigger y is further up in the picture. 60 ticks are a second, so a speed of 3 metres per second is `3 / 60` in each tick.
- In every tick `on_tick` of `main.lua` runs first, then that of each thing, the oldest first, then `on_touch`. `qge api Game` and `qge api Kind` show all functions that QGE calls.
- What stands in the table of a kind is what each of its things begins with. A scene or `qge.spawn` can say something else for one of them: the big imp in `crypt.scene` is an imp with other numbers. Try that before you write a new kind.
- Whoever strikes asks `qge.hit` whom it reaches, and calls `other:hurt(1, me, state)`. What a hit does stands in `hurt` of the one who is hit: `freeze`, `shake`, `flash_ticks`, `sparks`, a push. This is what makes it feel good, so change it with care.
- No enemy strikes without a warning: it spawns a `mark`, and the mark strikes when its light is full.
- Every thing can have a sign that lies on the ground: `mark = "disc"`, or a ring, an arc, a line, a soft spot. `mark_radius` is in metres, as in `qge.hit`, so one sees exactly what a blow reaches. `fade_ticks = 8` lets a thing fade away with all that hangs on it. `if me.hp <= 0 then me.fade_ticks = 20 end` may run in every tick: while it fades, a number can only end it sooner. 0 makes it whole again.
- Look at it from the first day on: `qge shot` shows the room with its light and shadows, `qge state --path room` says where everybody is, in metres. What stands between the camera and the hero hides the hero: make walls at the near side low.
- A thing looks like one of the built-in shapes, `model = "capsule"`, or like a file of yours: `assets/models/tree.glb` is `model = "tree"`, `assets/images/ghost.png` is `sprite = "ghost"`. `qge check` makes them ready. A bright pink box in a picture is one that is missing.
- Pictures can be made by scripts: `qge help art` is about pixel art that Lua draws, `qge help look` about seeing one image or model alone, `qge help blender` about models from Blender without a window, and `qge help style` about colours and sizes that all of them keep to.
- Menus with keys, mouse and gamepad, what people say and what one answers, short films: `qge add menu`, `talk` or `film` puts a file for it into the game, which you may change. Do not write one from nothing.

## Traps
- Everything that the game must remember is in `state`, or in a thing of the room such as `me.hp`: numbers, texts and tables of them. A `local` that changes at the top of a file is forgotten when the game is loaded, and `qge check` says so.
- `state` takes fractions, but nothing endless: `1 / 0` is an error.
- `qge.random(n)` is the only chance. There is no clock: count ticks in `state`. No `print`: use `qge.log`.
- `on_draw` may read `state` and never change it.
- Colours are `0xRRGGBBAA`: red, green, blue, and how solid it is. `0xFFCC00FF` is yellow, `0xFFCC00` cannot be seen.
- `clips.txt` says how long each animation of a model lasts, for the rules. QGE writes it, sorted, and never takes a line away. Keep it in Git and do not correct it by hand: without it every animation counts as half a second.
- Every thing has a body on the ground, a circle of half a metre, unless it says `shape = "none"`. `scale` makes the body larger, too, and whatever hangs on the thing.
- Flat things at the same height flicker, for none of them lies on top: put a path 5 mm above the floor. Not much more, for a mark lies 1 cm above the height of its thing, and what is higher covers it.
- A thing that was removed is gone, and to ask it for anything but `gone` is an error. If you keep one in a field, ask `me.target.gone` first.
- A sound of your own is a file `assets/sounds/<name>.wav` or `.ogg`. `qge check` makes it ready for the game. `qge.play("<name>")` plays it, and `qge.music("<name>")` plays it round and round.
- The names of keys in a hint come from `qge.key("use")`, never from you: a player may have a gamepad, or have changed them.
- Images are drawn smooth, which makes pixel art soft. For pixel art write `images = square` into `project.qge`. It holds for all images of the game.

## Done means
- `qge check` and `qge play` say OK, with a test for each rule and one that plays from the start to the end.
- You looked at pictures of the start, the middle and the end. Every text can be read and nothing covers what the player needs. In a fight one sees at every moment where the hero is, what is dangerous and where to go.
- Somebody who has never seen the game knows what to do, wins or loses, and can see why.
- You say what you did not test.
