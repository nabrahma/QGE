# M22 Ember Hall: the sample action game

`samples/ember-hall/`, made with `api/qge.lua` alone: five rooms, a keeper, three kinds of foe and the oldest warden, nine boons. Order, steps and report: [`../work/010-ember-hall.md`](../work/010-ember-hall.md). `qge run samples/ember-hall` plays it.

## The files

| File | What |
|---|---|
| `feel.lua` | every number that somebody will want to tune, and nothing else. `feel.start` says in which room and with which boons a game begins |
| `main.lua` | the rules of the game: when a room begins, ends, begins again, and what goes along to the next one |
| `keeper.lua`, `strike.lua`, `leap.lua` | what he does (`doing`: walk, dash, hit, throw, fallen) and one clock, `time`; the row of three and whom it meets; how far a dash goes when it would end in a pit. `may()` is the only place that knows what cancels what |
| `foe.lua` | what all foes have in common: rise, sign on the ground, be hurt, fall apart |
| `husk.lua`, `spitter.lua`, `warden.lua`, `elder.lua` | one question each to the player, as `doing` and a clock |
| `peace.lua` | the last foe fell: nothing can hurt him any more |
| `turns.lua` | who may strike: counted from the things, so a turn cannot get lost |
| `waves.lua` | the five rooms in one table: name, who comes, when, where, and which room is next |
| `ember.lua`, `fire.lua`, `ring.lua` | what flies, burns and runs over the ground |
| `lamp.lua`, `flame.lua`, `door.lua`, `gift.lua`, `boons.lua` | after a fight: the lamp catches fire, the pillars follow, three gifts, the door sinks |
| `moment.lua` | hit stop, slow time, the camera's lean, kick and closeness. Goes on while the room stands still |
| `look.lua`, `figures.lua` | poses, built from simple shapes until there are models; the sweep of the lamp, the pieces of who falls |
| `sound.lua` | name of a sound to the file that plays for it, in layers |
| `hud.lua`, `pause.lua` | what is written over the picture |
| `stone.lua`, `ripple.lua`, `shard.lua` | the building, and things that are only to be seen |

`tools/ember_hall.py` is its gate, called by `./check slice`: all tests, each boon alone, the last fight, the way from room to room, dashes over pits and benches, five seeds from the first room to the end, and ten minutes that replay the same in another process.

## The ideas

- **Rules and looks are apart.** The clock of a state decides, `look.pose_...` and `figures.pose_...` only show. With models from 011 the bodies change and nothing else.
- **What lies on the ground is what is hit:** the same place, reach and width go into the mark and into `qge.hit`.
- **A husk that is `sure` cannot be stopped by a light hit.** In the last 16 ticks of its announcement its blow comes all the same. Without this, whoever hits without looking wins unhurt.
- **Two who strike come from different sides,** 75 degrees apart if there is room, and never begin at the same moment. So there is always a step that leads out of both.
- **A won fight stays won.** `state.won` is true in the very tick in which the last foe falls. `state.quiet` counts from the next one on, so whoever asks whether there is danger asks `won`.
- **One ear.** Only the keeper asks for keys, and gifts ask him (`keeper.takes`). Presses are kept while a room stands still, and after a pause they all arrive at once.
- **Boons are numbers.** Who uses a number asks `boons.sum(state, "reach")`. A boon that only changes numbers is one line in `boons.lua`.
- **Dark is danger, warm is done.** The lamp is the only warm light of a fight. When the last one falls, the light of the whole room changes in two seconds, and nobody needs to be told.
- **Slow time is every second tick frozen** (`moment.tick`), until order 018 gives `qge.slow`.
- **The pause freezes one tick in every tick** (`pause.tick`). So nothing in the game has to know about it. Presses made meanwhile are dropped (`state.deaf`), by the keeper.

## Traps

- `begin()` must not forget the remembered press: a hit ends in the same tick in which the next one was asked for.
- The camera's spring stands still during a hit stop. So the kick may only fade in ticks that are not frozen, or a heavy hit has none.
- A bot sees the same state again in frozen ticks. A test that counts beginnings has to remember who and when.
- Children follow `turn`, not `pitch`. Whatever sits on a leaning part is placed by hand in `look.lua` and `figures.lua`.
- The tone of the picture turns orange with much glow into pink. Fire is yellower than one thinks and has a `glow` below 2.
- `tests/early.play`, `row.play` and `cancel.play` count in the ticks of `feel.hits`. Whoever changes these numbers changes the ticks there, too.
- Whoever flies passes over everything `low`: pits, benches, the lamp. Something new that is low belongs into the list in `leap.lua`, or a dash ends in it.
- What appears in a room may appear where he stands. It must not be solid at once, or he is thrown out sideways.
- Never `qge.sin(count * n)`: use `look.wave`. A game runs for hours.
- `tests/boons.lua`, `elder.lua`, `way.lua` and `pit.lua` need another beginning. In the game as it is they end at once; `tools/ember_hall.py` plays them in a copy with another `feel.start` or smaller waves.
- Tuning is measured with two players, one who steps out of the light and one who only hits. The table is in the report; whoever tunes makes it again.
