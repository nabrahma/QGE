# M22 Ember Hall: the sample action game

`samples/ember-hall/`, made with `api/qge.lua` alone. Order, steps and report: [`../work/010-ember-hall.md`](../work/010-ember-hall.md). `qge run samples/ember-hall` plays it.

## The files

| File | What |
|---|---|
| `feel.lua` | every number that somebody will want to tune, and nothing else |
| `main.lua` | the rules of the game: when a room begins, ends, begins again |
| `keeper.lua` | `doing` (walk, dash, hit, fallen) and one clock, `time`. `may()` is the only place that knows what cancels what |
| `husk.lua` | `doing` (arrive, walk, announce, strike, hurt) |
| `turns.lua` | who may strike: counted from the things, so a turn cannot get lost |
| `waves.lua` | who comes, when and where, in a table by the name of the scene |
| `moment.lua` | hit stop, slow time, the camera's lean, kick and closeness. Goes on while the room stands still |
| `look.lua` | poses, built from simple shapes until there are models; the sweep of the lamp, the pieces of who falls |
| `sound.lua` | name of a sound to the file that plays for it, in layers |
| `hud.lua`, `ripple.lua`, `shard.lua` | the picture over the picture, and things that are only to be seen |

## The ideas

- **Rules and looks are apart.** The clock of a state decides, `look.pose_...` only shows. With models from 011 the bodies of `look.lua` change and nothing else.
- **A husk that is `sure` cannot be stopped by a light hit.** In the last 16 ticks of its announcement its blow comes all the same. Without this, whoever hits without looking wins unhurt.
- **What lies on the ground is what is hit:** the same place, reach and width go into the mark and into `qge.hit`.
- **Slow time is every second tick frozen** (`moment.tick`), because the engine has no slow time.

## Traps

- `begin()` must not forget the remembered press: a hit ends in the same tick in which the next one was asked for.
- The camera's spring stands still during a hit stop. So the kick may only fade in ticks that are not frozen, or a heavy hit has none.
- Children follow `turn`, not `pitch`. Whatever sits on a leaning part is placed by hand in `look.lua`.
- `tests/early.play`, `row.play` and `cancel.play` count in the ticks of `feel.hits`. Whoever changes these numbers changes the ticks there, too.
- Tuning is measured with two players, one who steps out of the light and one who only hits. The first should lose almost nothing, the second about half of his life in the first room.
