# 015: A new project can be an action game

**Owner:** gameplay-programmer. **Module:** `templates/room`. **State:** in review since 2026-12-24. **Needs:** 005, 009 (merged).

## Goal
Somebody chooses "room" for a new project, presses Play and has a small fight that is fun for a minute: a hero that walks, dashes and strikes, a few enemies that come around the walls and say when they will hit, a door that opens when all are gone, and an end. Every file is short enough to be read, and is the example that people and agents copy from.

## In
- `templates/room/`: `main.lua` with the rules, one file for each kind (`hero.lua`, `imp.lua`, what else is needed), two scenes, `tests/start.play` and one bot in `tests/` that plays from the start to the end, `AGENTS.md` for a game with a room, `project.qge`. Only built-in shapes, no assets: it has to work before anything is imported.
- **About 250 lines of Lua altogether**, written to be read: names that say what they mean, numbers at the top of each file with their unit, a comment where a beginner would ask why. No framework, no base classes, no helper library.
- **What makes it feel right**, from `docs/research/combat-feel.md`: attack in three parts, a hit that stops time for a moment, flash, push and sparks, an announcement by light on the ground before every enemy attack, a dash that cannot be hit, a press that is a little early still counts. Pick the few that matter; the sample game 010 has room for the rest.
- `AGENTS.md`: the sibling of the one in `templates/empty`, for rooms: the loop, the files, how a room works, the traps, what done means. At most 50 lines. Keep what both have in common word for word the same.
- `qge new --template room`, the list of `qge new`, the pack, `./check agent`, `./check portable`, and the editor's list of templates (`ED_TEMPLATES` in `src/editor`: one line; its picture on the card may stay as it is for the others).

## Out
Assets, sounds beyond the engine's three, a menu, a second weapon, saving to a file. A framework.

## Gate
- `qge check`, `qge play` with all its tests, `./check fast`, `agent`, `portable`.
- The bot wins, and loses when it does nothing. A minute of it is recorded and played again with the same end.
- Pictures of the start, a fight, a hit, the open door and the end, looked at: at every moment one sees where the hero is, what is dangerous and where to go. Improve what looks weak.
- Read all files once more as somebody who has never seen Lua. What needs explaining twice is rewritten.

## Traps
- What did not work, was not clear or had to be guessed in QGE belongs in the report: this is the first game that is made with it by somebody who did not build it. Do not go around an engine fault, write it down.
- The camera is seen from the hero: walls at its near side hide the floor.

---

## Report

**2026-12-24. The template is a small fight in two rooms, and it works from `qge new` and from the editor.** Module page: [`../modules/templates.md`](../modules/templates.md).

### What there is

- **Hall:** five imps come one after the other. **Crypt:** four more and a big one, which is the same kind with other numbers in the scene file. When all are gone the door sinks, light falls out of the passage, and a strip on the floor leads there. Behind the second door the game says how long it took.
- **What makes a hit feel right:** a blow in three parts (5, 4, 9 ticks), time stands still for 4 ticks and for 8 when somebody falls, a white flash, a push, sparks, a trail of the sword, a small shake. Every enemy blow is a mark on the ground that fills up for 38 ticks (44 for the big one) and lands when it is full. At most two marks at once. A dash cannot be hurt and breaks off a blow. A press 8 ticks too early counts.
- **Lua:** 313 lines in seven files, 270 of them code, and a bot of 25. **That is more than the 250 of the order.** The hero alone has 108. What I could still take out are things that one sees or feels: the trail, the ghost of a fallen imp, the keys that disappear.
- The guide has 48 lines. `qge new`, `qge help new`, the pack, `./check agent`, `./check portable` and the editor know the template.

### Decisions

- **No `project.qge` in the template.** `qge new` and the editor write it, with the name of the project, over whatever a template brings.
- **The mark strikes, not the imp.** A thing that counts, shows and strikes is a trap or a spell, too. The imp only keeps the mark; when it is hurt it lets go, and the mark sees that and leaves.
- **Walls have no kind,** as the engine means it: then no blow finds them.
- **`tests/idle.play` and `tests/dash.play` are in the template,** because a test for each rule is what the guide asks for.

### Changed outside of `templates/`

- `src/editor/ed_start.c`, `ed.h`: the line in `ED_TEMPLATES`, their number, and the width of a card, which was right for two cards only.
- `src/agent/help.c`: the list in `qge help new`. `src/agent/agent_test.c`: the list of templates in one expected message.
- `tools/agent_gate.py`: `play_fight`. `tools/check.py`: `portable` wants the room in the pack and plays it alone.

### Gate

Windows, on this PC, while two others were at work.

| Command | Exit code | Last lines |
|---|---|---|
| `./check.cmd ready` | 0 | `fast ok, rules ok, gcc ok, agent ok, slice ok, portable ok, sanitizers ok, fuzz ok`, `check ready: PASS in 183.3 s` |
| `./check.cmd agent`, in there | 0 | `room: the bot wins in 2294 ticks, whoever does nothing falls, and the recording ends in the same way`, `check agent: PASS in 65.7 s` |
| `qge check`, `qge play` | 0 | `OK 7 .lua files, 2 scenes, 4 tests written, 60 ticks without input`, `OK 4 tests` |

After `ready` one local in `main.lua` got a better name; `fast` (11.8 s) and `agent` ran again and passed.

In the editor a robot clicked New project, the third card, Create and Play: no problem was listed and the ticks ran. That test was not kept, because the editor's tests belong to order 007.

**Faults that I planted, and who saw them.** A dash that can be hurt: `dash.play`. No remembered press: `start.play`. A door that opens too early: `start.play`. Marks that never strike: `dash.play`, `idle.play`. Enemies that do not walk: `idle.play`, always tried by `./check agent`. **Nobody saw** an imp that goes on striking when it is hurt. `start.play` also found a real fault of mine: a remembered press was forgotten at the end of every blow.

**Recorded:** the bot plays, presses E, and plays again: 4,270 ticks, 71 seconds. The recording ends with the same hash, 4885000e799bef82. The bot in `tests/` needs 2,294 ticks and has 3 of 5 left; who does nothing falls within 10 seconds.

**Looked at:** sheets of both rooms, blows tick by tick, a wound, a fall, the door, the end, the dialog of the editor. Changed because of it: the first trail was a row of pearls, then piano keys; the mark was at full strength at once and nearly white; the hero was blue on blue in the crypt; a wound painted the whole picture red; the open door looked more solid than the closed one.

### Faults in the engine

1. **`qge check` does not play "60 ticks without input".** It plays the last script of `tests/`. `check_tests` calls `walk_hands(w, NULL, NULL)` at the end, and that leaves the lines of the script in the hand. To repeat: `qge new x --template room`, and as the first line of `Hero.on_tick` write `if input:pressed("attack") then error("somebody pressed") end`. `qge check` then says `it stopped in tick 31`, and tick 31 is the `press attack` in `tests/start.play`. So its answer depends on which test is the last by name.
2. **With three cards the arrow up in the dialog "New project" goes forward,** like the arrow down. With two nobody could see it (`ed_new_dialog`).

### What was not clear, or had to be guessed

- **How large the built-in shapes are, and where they stand.** All are 1 metre, the capsule is half as wide, and they stand on their place, not around it. I had to draw them to find out. `qge api model` could say it in one line.
- **Everything that is spawned has a body, a circle of half a metre,** also a sword and a light on the ground. So `qge.hit` found the mark of an imp, the first blow removed it, and the second call was an error. `qge api shape` says so only as "the usual value" of a scene file.
- **`qge.hit` gives a list, and who is hurt first can take others of it away.** `api/qge.lua` should say it next to the function.
- **What stands only in the table of a kind is not there for `qge state` and `expect`:** `room.Hero.hp does not exist in this tick. Did you mean room.Hero.x?`, although `me.hp` is 5. This is the first thing that a test wants to know. I would show what the kind gives.
- **`parent` in a scene wants the number of the other thing,** not its name. Only the error message says so.
- `qge.spawn` with a `parent`: x and z are counted from the parent. `scale` may be 0.01 to 100. A weaker `qge.freeze` does not end a stronger one, as it is said of `shake`. All true, all found by trying.
- `width` is the size of a box, so a kind cannot have a field of its own with that name. The blow of the hero is therefore `wide`.

### Wishes, with the code I wanted to write

1. **Marks on the ground and arcs in the air.** `Mark3D` can do it, with `fill` and `open`; Lua cannot reach it. A mark now needs two things, one swing of the sword twelve.
   ```lua
   qge.mark { x = me.x, z = me.z, radius = me.reach, fill = 1 - me.left / me.whole, color = 0xFF2010C0 }
   qge.mark { at = me, radius = 2.1, width = 0.9, turn = me.turn, open = 200, color = 0xD8E8FF70, ticks = 8 }
   ```
2. **Text in the middle.** `on_draw` cannot ask how wide a text is, so the banner guesses 26 for a letter.
   ```lua
   qge.draw_text("You fell", 960, 470, 60, 0xFFFFFFFF, "middle")
   ```
3. **Something without a kind:** `qge.spawn("", x, z, { model = "box", parent = me })`. Now every game needs a `part.lua` for that.
4. **Fading:** `me.fade_ticks = 8`, as `flash_ticks` counts down by itself. Now it is arithmetic with the last two digits of a colour, the only line in the template that a beginner will not understand.
5. **Sounds for a fight.** The three there are belong to a desk: a sword that sounds like paper, a blow like a stamp, a door like a telephone. That is order 014.

### Not tested

- **Nobody has played it with hands.** All numbers of the feeling come from the research and from pictures. Whether a hit feels good needs a person, ten minutes and the sound on.
- No gamepad, no Linux, no Steam Deck. I have not heard the sounds.
- `docs/features.json`: nothing set. No line there is about a template for rooms; D01 is the sample game of order 010.
