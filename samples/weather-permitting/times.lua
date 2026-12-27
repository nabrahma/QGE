-- When everything happens, in ticks of a sixtieth of a second.
-- The first list runs until the machine waits for you. The second begins when you pull the lever: `pull` is its tick 0.
return {
  call = 16, hop = 32, inside = 70, shuffle = 80,
  rise = 98, risen = 136, hand = 128, handed = 160,
  open = 158, opened = 190, roll = 194, rolled = 240, ready = 250,

  hit = 14, lift = 28, lifted = 46, leave = 54, left = 96, joy = 104,
  shut = 126, closed = 146, back = 146, gone = 172,
  jump = 172, over = 204, grow = 228, grown = 276,
  drops = { 296, 306, 313, 318 }, storm = 322, green = 326,
  count = 448, wind = 474, blow = 496, slam = 525, slammed = 532, title = 562, done = 614,

  sad = 100, sink = 172, sunk = 226, count_on = 268, done_dry = 330,
}
