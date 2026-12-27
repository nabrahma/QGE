# templates: what a new project begins with

`kit/templates/empty`, `kit/templates/room`, `kit/templates/side`, `kit/templates/pixel`, and `samples/switchboard/`, which is the template `desk`. `qge new --template <name>`, the cards of the editor and the pack inside of `qge.exe` take them from there. How the room came to be: [`../work/015-room-template.md`](../work/015-room-template.md).

## The idea

- **A template is an example that gets copied**, by people and by agents. What stands in it is found again in every game. So it uses no trick, no framework and nothing that `kit/api/qge.lua` does not say.
- **Only built-in shapes and sounds**, but for `pixel`, whose images are drawn by its own scripts in `art/`. It runs before anybody made anything.
- **The guide is `AGENTS.md`.** What two guides have in common is word for word the same; `./check agent` compares them and runs every command they name.
- `project.qge` is written by `qge new` and the editor, with the name of the project. What a template has in a `project.qge` of its own, such as `images = square`, comes after it.

## The room

| File | What |
|---|---|
| `main.lua` | when a room is lost or won, and what is written over the picture |
| `things/hero.lua` | one clock (`time`) for whatever he does (`doing`), and one remembered press (`wish`) |
| `things/imp.lua` | comes, spawns a mark, jumps on it, rests. The big one is the same kind with other numbers in `crypt.scene` |
| `things/mark.lua` | the light on the ground: one thing with a `mark`. It counts, it fills up, it strikes. It goes away when its `owner` has another `light` or none |
| `things/door.lua` | sinks when no imp is left. `leads_to` in the scene is the next room, without it the game is over |
| `tests/` | `start` (walk, a press too early, the closed door), `dash` (not hurt in the tick of the blow), `idle` (falls), `win.lua` (a bot from the start to the end) |

What is only to be seen has no kind: the sword, the fan of light behind it, the ghost of an imp, the light at the door are `qge.spawn("", ...)`, and `fade_ticks` takes them away.

## The side

Three rooms seen from the side: a cave with a bench, a shaft with something to find that lets one climb, a hall with the goal. `world.lua` names them, `things/hero.lua` strikes and is hurt, `runner.lua`, `rooms.lua` and `map.lua` are the parts. `tests/win.lua` plays it to the end. A larger example of the same is `samples/tallow`.

## The pixels

The same three rooms in pixel art. `style.txt` has the colours, `art/hero.lua`, `foes.lua`, `things.lua` and `places.lua` draw all twelve images, `things/hero.lua` says which one is shown. `runner.lua`, `rooms.lua` and `map.lua` are those of the parts. One pixel of an image is 5 of a screen of 1080 lines: `camera_distance = 16.62`, 20 pixels a metre. `./check agent` draws the images again and compares them.

## Traps

- The path lies 5 mm over the floor. At the same height it would flicker, and 2 cm would hide the marks: `draw3d` lifts them only that much.
- `place` in the `[scene]` of both rooms is their own name. `on_start` reads it, so that F5 in the crypt begins there and whoever falls comes back to it.
- `mark` is a property of every thing, so nothing in a game can keep something of its own under this name.
- `tests/dash.play` names the tick of the first blow, 242. Whoever changes the first imp of `hall.scene`, its speed or its `windup` finds the new one with `qge state --at <n> --path room.mark`.
- The numbers that decide how a hit feels are `stop`, `last_stop` and `push` in `things/imp.lua`, and `stop` in `things/hero.lua`. The pictures of a blow: `qge shot --input tests/win.lua --sheet 88:112:2 --crop 100,300,960,540`.
- The order of `ED_TEMPLATES` in `src/editor/ed_start.c` is a number in the editor's tests. New ones go to the end.
