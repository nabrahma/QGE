# Combat feel, seen from above: starting numbers

Our own values to start from, in ticks of 1/60 second. They get tuned by playing, so in the game they are data at the top of a file, not code.
Marks for the reasons: **read** = read at the source, **summary** = a tool's summary of the page, **search** = only seen in a search, **ours** = our judgement.

| What | Start | Why |
|---|---|---|
| Dash: time, way | 12 ticks, 3 body heights | Celeste dashes for 9 (read, 3), the roll of Dead Cells takes 24 (summary, 4). Ours lies between |
| Cannot be hurt | the whole dash | ours |
| Dash again after | 12 | Celeste 12 (read, 3), Dead Cells 22 (summary, 4) |
| Input remembered | 8 | A fighting game uses 10 (search). Ours is shorter, because old input feels like lag |
| Hit 1: wind-up, active, recovery | 5, 3, 10 | ours: quick, answers at once |
| Hit 2 | 8, 3, 12 | ours |
| Hit 3 | 16, 5, 24 | ours: slow and heavy, steps forward |
| The combo stays open | 24 | ours |
| A dash cancels | everything but the active ticks of hit 3 | ours. In Dead Cells a roll keeps the combo (summary, 4) |
| Hit stop, light and heavy | 3 and 7 | Guilty Gear Xrd uses 7 and 10 for a slower kind of fight (read, 5). About 1 is the smallest pause used to good effect (search, 10) |
| Hit stun | 24 for light enemies, 0 for armoured | ours |
| Knockback, light and heavy | 0.3 and 1.5 body widths in 8 ticks | ours |
| Shake | trauma + 0.2 light, + 0.5 heavy, falls from 1 to 0 in 48 ticks; shake = trauma squared, smooth noise, moves and rolls | Eiserloh (read, 6) |
| Camera | slanted 50 to 55 degrees, closes a tenth of the gap per tick, leans towards the aim by at most 1.5 body heights | "0.1 per frame is reasonably fast" (read, 6); leaning (summary, 7) |
| An enemy announces its attack | 30 ticks, heavy ones 60 | ours: longer than a person's reaction, shorter than a yawn |
| Attack at once | 2 near, 1 from afar | Doom (2016) hands out tokens per kind of attack, more of them on hard settings; the number is not given (summary, 8) |
| Waves | 1 to 3 per room, 60 ticks between, one arrival every 12, at most 8 alive | ours |

**Telling and hearing.** Players' comments on action games name hit stop, fitting sound and camera most often when they talk about impact (read, 5; indirect evidence). So: a swipe on the first active tick, the impact on the tick of the hit chosen by what was hit, a low layer under heavy hits, a white flash of 4 ticks, and a pose or light before every enemy attack.

**What goes wrong.** New random numbers every frame make shake harsh and cannot be replayed; noise with a seed can (read, 6). Following the camera by a fixed share per frame ignores pause and slow motion (read, 6).

**For QGE.** Remembered input, cancelling, hit stop and tokens belong to the simulation and count ticks, so replays stay exact. Freeze the attacker and the one who is hit, and keep reading input. Shake and the camera's smoothing are only drawing, with the tick as seed.

**Not found.** Talks by Supergiant about combat, published numbers for Hades, Hades II or Hyper Light Drifter, and Vlambeer's talk itself.
An unofficial copy of a commercial game's files turned up. Nothing here comes from it: see decision 10.

**Sources.** 3 [Celeste, Player.cs, published by its author](https://github.com/NoelFB/Celeste/blob/master/Source/Player/Player.cs) · 4 [Dead Cells wiki](https://deadcells.wiki.gg/wiki/Mechanics) · 5 [What Features Influence Impact Feel?](https://arxiv.org/pdf/2208.06155) · 6 [Eiserloh, Juicing Your Cameras With Math, GDC 2016](http://www.mathforgameprogrammers.com/gdc2016/GDC2016_Eiserloh_Squirrel_JuicingYourCameras.pdf) · 7 [Keren, Scroll Back](https://www.gamedeveloper.com/design/scroll-back-the-theory-and-practice-of-cameras-in-side-scrollers) · 8 [The AI of DOOM](https://www.gamedeveloper.com/design/cyber-demons-the-ai-of-doom-2016-) · 10 [Nijman's advice](https://gamedeveloper.com/design/vlambeer-co-founder-shares-advice-on-building-better-action-games)
