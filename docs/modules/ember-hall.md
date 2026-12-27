# M22 Ember Hall: the sample action game

`samples/ember-hall/`, made with `kit/api/qge.lua` alone: five rooms, a keeper, three kinds of foe and the oldest warden, nine boons. Orders, steps and reports: [`../work/010-ember-hall.md`](../work/010-ember-hall.md) for the game, [`../work/011-ember-hall-look.md`](../work/011-ember-hall-look.md) for how it looks and sounds. `qge run samples/ember-hall` plays it.

## The files

| File | What |
|---|---|
| `feel.lua` | every number that somebody will want to tune, and nothing else. `feel.start` says in which room and with which boons a game begins |
| `main.lua` | the rules of the game: when a room begins, ends, begins again, and what goes along to the next one |
| `things/keeper.lua`, `strike.lua`, `leap.lua` | what he does (`doing`: walk, dash, hit, throw, fallen) and one clock, `time`; the row of three and whom it meets; how far a dash goes when it would end in a pit. `may()` is the only place that knows what cancels what |
| `foe.lua` | what all foes have in common: rise, sign on the ground, be hurt, fall apart |
| `things/husk.lua`, `things/spitter.lua`, `things/warden.lua`, `things/elder.lua` | one question each to the player, as `doing` and a clock |
| `peace.lua` | the last foe fell: nothing can hurt him any more |
| `turns.lua` | who may strike: counted from the things, so a turn cannot get lost |
| `waves.lua` | the five rooms in one table: name, who comes, when, where, and which room is next |
| `things/ember.lua`, `things/fire.lua`, `things/ring.lua` | what flies, burns and runs over the ground |
| `things/lamp.lua`, `things/flame.lua`, `things/door.lua`, `things/gift.lua`, `boons.lua` | after a fight: the lamp catches fire, the pillars follow, three gifts, the door sinks |
| `moment.lua` | hit stop, slow time, the camera's lean, kick and closeness. Goes on while the room stands still |
| `figures.lua` | the bodies: which clip is shown when, and what glows on them before a blow |
| `look.lua` | the swing of the lamp (painted) and its sweep from above, the shadow of a dash, the pieces of who falls |
| `sound.lua` | name of a sound to the file that plays for it, in layers and in kinds |
| `make/make.py` | makes everything in `assets/`, byte for byte: `figures.py` the four figures with their clips, `hall.py` the building, `sounds.py` sounds and music, `paint.py` the painted effects. `shapes.py`, `glb.py` and `exact.py` are what they need |
| `hud.lua`, `pause.lua` | what is written over the picture |
| `things/stone.lua`, `things/ripple.lua`, `things/shard.lua` | the building, and things that are only to be seen |

`tools/gates/ember_hall.py` is its gate, called by `./check slice`: `make.py --check` (the models are those of the scripts, and the lamp, a claw and a shield are where the rules hit), all tests, each boon alone, the last fight, the way from room to room, dashes over pits and benches, five seeds from the first room to the end, and ten minutes that replay the same in another process.

## The ideas

- **Rules and looks are apart.** The clock of a state decides, and `figures.show` puts the clip at this very tick. A thing on the ground has the rules, its child `body` has the model. When the models came, the bot needed the same 9,991 ticks as before.
- **Clips are as long as `feel.lua` says,** because `figures.py` reads it.
- **Two loops, one clock.** `calm` and `fight` have the same key, speed and length, so one fades into the other.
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
- After a change of ticks in `feel.lua`, or of a script in `make/`: `python3 make/make.py`, then `qge check`. The gate says so, too, but only for models: sounds would take it 20 seconds.
- A clip has a picture every second tick, and between two of them everything turns the short way. More than half a turn in two ticks goes around behind his back. That is why hits 1 and 2 use `look.around` and not `look.out`.
- What hangs on a joint follows it in the picture only. For the rules it is where its parent stands: sparks `at` a claw come out of the ground.
- Which kind of a sound plays may not come from `qge.random`: that belongs to the rules.
- Walls build themselves of pieces when the room begins. In the Scene screen they are the boxes that the rules know.
- `fixed = true` also keeps the light of the edge away, which is for figures only.
- The clip `hurt` of the warden is made and not used: nothing stops a warden.
- The tone of the picture turns orange with much glow into pink. Fire is yellower than one thinks and has a `glow` below 2.
- `tests/early.play`, `row.play` and `cancel.play` count in the ticks of `feel.hits`. Whoever changes these numbers changes the ticks there, too.
- Whoever flies passes over everything `low`: pits, benches, the lamp. Something new that is low belongs into the list in `leap.lua`, or a dash ends in it.
- What appears in a room may appear where he stands. It must not be solid at once, or he is thrown out sideways.
- Never `qge.sin(count * n)`: use `look.wave`. A game runs for hours.
- `tests/boons.lua`, `elder.lua`, `way.lua` and `pit.lua` need another beginning. In the game as it is they end at once; `tools/gates/ember_hall.py` plays them with `--set room=hearth` and the like, in a copy with more lives or smaller waves.
- Tuning is measured with two players, one who steps out of the light and one who only hits. The table is in the report; whoever tunes makes it again.
