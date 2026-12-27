# parts (`kit/parts/*.lua`, `add_command` in `src/agent/project.c`)

Ready-made pieces of a game in Lua. `qge add <name>` copies one into a project, with those that it requires. How each is used stands at the beginning of its file, and only there.

| File | What it is | Where the ideas come from |
|---|---|---|
| `menu.lua` | lines to choose from with mouse, keys and gamepad: buttons, numbers, choices, yes or no, a grid, a list that rolls | Xbox Accessibility Guideline 112: one order for the eye and the keys, everything reachable without a mouse, the end of a line of buttons leads to its beginning and that of a grid does not |
| `talk.lua` | words that write themselves, faces, answers, and which talk fits now | the most specific rule that holds wins, after Elan Ruskin's talk about Left 4 Dead; what was said least often comes first, as in Hades |
| `runner.lua` | running, jumping, wall slides, dashes, a second jump, for somebody in a side room. Its numbers are the game | Maddy Thorson's "Celeste & Forgiveness": a jump a moment after the edge or before the ground counts, less weight at the top, walls that need not be touched exactly |
| `rooms.lua` | a world of rooms that lie next to each other, with what was taken, a bench to come back to, and the dark in between | |
| `map.lua` | a map of the rooms he has seen, drawn from their land | |
| `film.lua` | steps for the camera and for people, one after the other or together, and a way to skip them | |

## Rules

- **Everything that lasts is in `state`**: where a menu stands, which line of a talk, which step of a film. So a save in the middle of a film goes on in the middle of it.
- **They outlive a new version of the game.** A save may name a room, a talk, a line, a step of a film or a choice that is another one now or gone. Then the talk is over or shows the answers of today, the step begins again, the choice is the nearest there is, and `rooms` is where QGE put him, in the first room. Without that the player who saved there would never get out again.
- **They know when a key was pressed by themselves.** On a desk there is no `input:pressed(name)`, so each remembers what was down in the last tick. What is down when a menu opens does not count, or the click that opened it would choose its first line.
- **They know the jump, and do not write it in quotes.** In a game with a jump the space bar and A are that, so a menu and a talk take it as they take the dash. A game in which "jump" stands in quotes gets a key for it, so there it is `input:down [[jump]]`.
- **On a desk the space bar is theirs** as long as their `tick` is called: `qge.close_lens()` keeps the lens closed, also until the key that ended the talk is let go.
- **`runner` keeps the speed of a lift** (`me.carried`) from the jump, or from the step over its edge, until he lands, touches a wall or dashes.
- **The mouse chooses only when it moves.** It lies somewhere while somebody plays with a gamepad.
- **Skipping does everything**: people stand where they would, every `run` is done, and only an answer stops it.
- **A saved game may be older than the game.** A talk, a line, a step of a film or a room that is in `state` and in no table any more is over: the game goes on, in the first room when his is gone. `TALKS.start` with a name that nobody has is still a mistake.
- **Nobody is asked what cannot be answered.** When the `needs` of all answers say no, the line goes on like one without answers.
- **Words are drawn with `written`, never cut.** A cut text has no translation, and its lines would jump.

## Copies

`kit/templates/side`, `kit/templates/pixel` and `samples/tallow` have copies of `runner`, `rooms` and `map`, as every game does. `./check slice` fails when one differs from `kit/parts/`: whoever changes a part copies it again.

## Tests

`tests/projects/parts` is a small game that uses all of them, `./check slice` adds the parts to it and plays it. `agent_adds_parts` is about the command, and a menu on a desk. `tests/parts_test.c` has saves from before the game was changed (`parts_..._outlive...`), the wheel, the jump, the lens, `WORLD.new("room")` the lift, and a talk without an answer.
