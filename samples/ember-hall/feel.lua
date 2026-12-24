-- Every number that decides how Ember Hall feels, in one place, so that somebody can play and tune.
-- Save this file while the game runs, and it has the new numbers. 60 ticks are a second, lengths are metres, angles degrees.
local feel = {}

feel.keeper = {
  life = 5,                                                -- how many wounds until he falls
  speed = 6.2,                                             -- metres per second. He runs and turns at once
  dash = 12, dash_way = 4.4, dash_rest = 12,               -- ticks, metres, ticks until the next one. Nothing hurts him in a dash
  dash_safe = 3,                                           -- and nothing hurts him in the last tick of it and two more
  early = 8,                                               -- ticks that a press is remembered when it comes too early
  open = 24,                                               -- ticks after a hit in which the next press goes on with the row
  help = 35, help_reach = 3.4,                             -- a hit turns by this much at most, towards a foe who is this near
  grace = 45,                                              -- ticks after a wound in which nothing hurts him
  hurt_stop = 8, hurt_shake = 0.22, hurt_slow = 16,        -- a wound: time stands still, the picture shakes, then all is slow
  hurt_push = 0.7,                                         -- metres that a wound pushes him
  again = 100,                                             -- ticks from his fall to the next try
}

-- The row of three. Ticks: the staff goes back (windup), can hurt (active), comes to rest (recover). `loose` ticks after the
-- active ones he can walk out of it. The way of a hit (step) and of whoever is hit (push) is in metres.
feel.hits = {
  { windup = 5, active = 3, recover = 10, loose = 6, damage = 1, reach = 2.3, wide = 150, step = 0.45, push = 0.35,
    stop = 3, shake = 0.05, stun = 24 },
  { windup = 8, active = 3, recover = 12, loose = 7, damage = 1, reach = 2.4, wide = 160, step = 0.45, push = 0.45,
    stop = 4, shake = 0.06, stun = 24 },
  { windup = 16, active = 5, recover = 24, loose = 17, damage = 2, reach = 2.9, wide = 110, step = 1.3, push = 1.9,
    stop = 7, shake = 0.2, stun = 40, heavy = true },
}

feel.husk = {
  life = 4,                                                -- one whole row of hits
  speed = 4.2, stroll = 2,                                 -- metres per second: when it is its turn, and while it waits for it
  ring = 3.8,                                              -- those who wait walk around him at this distance
  near = 1.75,                                             -- from here it strikes
  arrive = 40,                                             -- ticks in which it rises from the ash
  announce = 30, aim = 12,                                 -- ticks with the arm up. In the first ones it still turns after him
  sure = 16,                                               -- in the last ones a light hit cannot stop it any more
  active = 3, reach = 2.3, wide = 95, lunge = 0.7,         -- the blow: exactly the light on the ground
  rest = 42,                                               -- ticks after the blow. Now is the time to hit it
  think = 20,                                              -- ticks until it asks for its turn again
  patience = 150,                                          -- ticks that it keeps its turn without coming near
  fall_stop = 6, last_stop = 14,                           -- time stands still when one falls, and when the last one falls
}

-- How many may strike at once, and how many ticks lie between the beginnings of two blows.
feel.turns = { near = 2, far = 1, gap = 20 }

feel.waves = { first = 70, between = 60, each = 12 }       -- ticks until the first, between two, between two arrivals

feel.camera = {
  distance = 17,
  lean = 0.14, lean_most = 1.5,                            -- it looks this much towards the aim, and never farther
  kick = 8, kick_fades = 0.75,                             -- a hit pushes the picture along: how strongly, what is left each tick
  close = 13, close_ticks = 70,                          -- how near it comes when the last one falls, and for how long
  last_slow = 44,                                          -- ticks of slow time after that
}

return feel
