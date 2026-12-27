-- The numbers of everybody who fights. Ticks are sixtieths of a second, distances metres.
return {
  hero = {
    run = { speed = 7.5, jump = 3.3, double = 3 },
    reach = 1.9, wide = 120, blow = 9, rest = 8,           -- a blow: how far, how many degrees, how long, and until the next one
    push = 4, bounce = 2.6,                                -- he is pushed back by what he hits, and thrown up by what he hits below him
    thorns = 100, stands = 24,                             -- back from the thorns: they cost nothing again for so long, and so long he only stands there
    grace = 80, stop = 7,                                  -- after a wound: nothing hurts him so long; time stands still so long
  },
  beetle = { hp = 3, speed = 1.7, run = 5, sees = 6, stagger = 16 },
  moth = { hp = 2, speed = 4.2, sees = 9, stagger = 20 },
  spitter = { hp = 3, sees = 11, swell = 34, rest = 80, spit = 11 },
  ringer = {
    hp = 34, wait = 46, duck = 30, leap = 44, lands = 34, waves = 9,         -- waves: metres a second
    ring = 46, drops = 7, aim = 36, runs = 13, dizzy = 80,
  },
}
