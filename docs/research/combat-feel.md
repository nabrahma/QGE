# Combat feel, seen from above: starting numbers

Marks: **[R]** I read the source. **[r]** I read a tool's summary of the page. **[S]** only seen in a search. **[P]** my proposal, to be tuned by play. 1 tick = 1/60 s. These are game settings, so no test hardware applies.

| Item | Start (ticks) | What others do |
|---|---|---|
| Dash duration | 12 | Hades 13 (0.21 s, ease out) [R][1]. Celeste 9 [R][3]. Dead Cells roll 24 [r][4] |
| Dash distance | 3 body heights [P] | Hades range 300, max 400 game units [R][1] |
| Invulnerable | 14, from tick 0 | Hades 14, outlasts the dash by 2 [R][1] |
| Dash cooldown | 12 after the dash [P] | Celeste 12 [R][3]. Dead Cells 22 [r][4]. Hades file: 3 + one charge that refills in 44 [R][1]; not checked in play |
| Input buffer | 8 [P] | No source for these games. SmashWiki: Brawl uses 10 [S] |
| Combo stays open | 24 | Hades 26 before hit 2, 21 before hit 3 [R][1] |
| Hit 1 wind-up / active / recovery | 4 / 3 / 11 | Hades wind-up 4, attack locked 5, then cancelable to 11 [R][1]. Active is [P] |
| Hit 2 | 10 / 3 / 14 | Hades 10, 3 then 14 [R][1] |
| Hit 3 | 18 / 5 / 25 | Hades 18, 12 then 25 to 33, lunges forward [R][1] |
| Cancel | Dash cancels everything except hit 3's active ticks [P] | Dead Cells roll keeps the combo count [r][4] |
| Hit stop light / heavy | 3 / 7 | Hades slows to 10%: about 3, then 7 on hit 3 [R][2], my reading of its timers. Guilty Gear Xrd 7 / 10 [R][5] |
| Enemy hit stun | 30 light enemies, 0 armoured [P] | Hades sword stun 30 [R][1] |
| Knockback light / heavy | 0.3 / 1.5 body widths over 8 [P] | Hades: only hit 3 pushes hard (velocity 3000) [R][1] |
| Shake | trauma +0.2 light, +0.5 heavy; 1 to 0 in 48 [P] | Shake = trauma² or ³, linear decay, Perlin noise, move and roll [R][6]. Hades hit 2: 6 units, 6 ticks [R][2] |
| Camera | fixed, pitch 50 to 55°; move 10% of the gap each tick; lean toward aim, at most 1.5 body heights [P] | 0.1 per frame is "reasonably fast" [R][6]. Look-ahead and aim offset [r][7] |
| Enemy wind-up | 30; heavy 60 | Hades most often 30, range 6 to 63, a few longer [R][1] |
| Attack tokens | 2 melee, 1 ranged [P] | Doom 2016 has tokens per attack type, more on harder settings; no count given [r][8]. Hades caps some enemy types at 1 to 4 attackers [R][1] |
| Waves | 1 to 3; 60 between waves; one spawn each 11 to 13 | Hades: the same. Alive cap 2.3 + 0.35 per depth, max 8; refills as enemies die [R][1] |

**Telling and hearing.** Hades enemies have a charge animation and sometimes a charge sound before firing [R][1]. Its sword plays a swipe on attack and an impact sound chosen by the target's material [R][2]. A study of Steam comments found hit stop, matching sound and camera control matter most for impact; it is indirect evidence [R][5]. **[P]:** swipe on the first active tick, impact sound on the hit tick, heavy adds a low layer, plus a 4-tick white flash.

**What goes wrong.** Random shake per frame looks harsh and does not replay; seeded noise does [R][6]. Smoothing by a fixed weight ignores pause and slow motion [R][6].

**For QGE.** Put buffer, cancels, hit stop and tokens in the simulation, counted in ticks, so replays stay exact. Freeze attacker and target, keep reading input. Keep shake and camera smoothing in drawing only, seeded by tick. Make every number in the table data, not code.

**Not found.** Anything on Hades II numbers. Hades camera angle or input buffer. Dead Cells invulnerable ticks. Hyper Light Drifter frame data (a wiki puts its chain-dash rhythm between 250 and 300 ms [S][9]). Supergiant talks on combat. Vlambeer's talk itself (20 ms hit pause and 6-pixel camera kick are second hand [S][10]).

**Sources.** [1][2] Unofficial copy of Hades 1 game files, version unknown: [PlayerWeapons, PlayerProjectiles, EncounterData, EnemyData, RoomEvents](https://github.com/xuqifzz/hades-mod-tutorial); [2] is its `WeaponData.lua`. · [3] [Celeste Player.cs](https://github.com/NoelFB/Celeste/blob/master/Source/Player/Player.cs) · [4] [Dead Cells wiki](https://deadcells.wiki.gg/wiki/Mechanics) · [5] [Impact feel, arXiv 2208.06155](https://arxiv.org/pdf/2208.06155) · [6] [Eiserloh, Juicing Your Cameras, GDC 2016 slides](http://www.mathforgameprogrammers.com/gdc2016/GDC2016_Eiserloh_Squirrel_JuicingYourCameras.pdf) · [7] [Keren, Scroll Back](https://www.gamedeveloper.com/design/scroll-back-the-theory-and-practice-of-cameras-in-side-scrollers) · [8] [The AI of DOOM](https://www.gamedeveloper.com/design/cyber-demons-the-ai-of-doom-2016-) · [9] [HLD wiki](https://hyperlightdrifter.fandom.com/wiki/Abilities_and_Upgrades) · [10] [Nijman interview](https://gamedeveloper.com/design/vlambeer-co-founder-shares-advice-on-building-better-action-games)
