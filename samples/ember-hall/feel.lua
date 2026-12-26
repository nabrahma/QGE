-- Every number that decides how Ember Hall feels, in one place, so that somebody can play and tune.
-- Save this file while the game runs, and it has the new numbers. 60 ticks are a second, lengths are metres, angles degrees.
local feel = {}

-- Where the game begins and with which boons, to try one of them at once: { room = "chapel", boons = { "swift", "wild" } }.
feel.start = { room = "porch", boons = {} }

feel.keeper = {
  life = 5,                                                -- how many wounds until he falls
  speed = 6.2,                                             -- metres per second. He runs and turns at once
  dash = 12, dash_way = 4.4, dash_rest = 12,               -- ticks, metres, ticks until the next one. Nothing hurts him in a dash
  dash_over = 1.5,                                         -- so much farther at most, when it would end in a pit or on a bench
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

-- The embers that he throws: three, and one comes back whenever so many hits of the staff met somebody.
feel.ember = {
  most = 3, back = 3,
  windup = 4, recover = 9, speed = 17,                     -- ticks, ticks, metres per second
  help = 14, help_reach = 12,                              -- a throw turns towards a foe, too, but less
  damage = 2, push = 0.6, stop = 4, shake = 0.07, stun = 30,
}

feel.husk = {
  made_of = "hit_bone",                                    -- what one hears when it is hit
  life = 4,                                                -- one whole row of hits
  tall = 1.7, light = 1, pieces = 8,                       -- how deep it rises from, how far a hit pushes it, what is left of it
  speed = 4.2, stroll = 2,                                 -- metres per second: when it is its turn, and while it waits for it
  ring = 3.8,                                              -- those who wait walk around him at this distance
  near = 1.75,                                             -- from here it strikes
  arrive = 40,                                             -- ticks in which it rises from the ash
  announce = 30, aim = 12,                                 -- ticks with the arm up. In the first ones it still turns after him
  sure = 16,                                               -- in the last ones a light hit cannot stop it any more
  active = 3, reach = 2.3, wide = 95, lunge = 0.7,         -- the blow: exactly the light on the ground
  rest = 42,                                               -- ticks after the blow. Now is the time to hit it
  apart = 75, around = 90,                                 -- two who strike come so many degrees apart, but look for a side only so long
  think = 20,                                              -- ticks until it asks for its turn again
  patience = 150,                                          -- ticks that it keeps its turn without coming near
  fall_stop = 6,                                           -- time stands still when it falls
}

feel.spitter = {
  made_of = "hit_bone",
  life = 3, tall = 1.8, light = 1.2, pieces = 9, arrive = 45, fall_stop = 6,
  speed = 3, stroll = 1.6,
  too_near = 4.5, sight = 9.5,                             -- it walks away from him when he is nearer, and shoots from here
  announce = 30, aim = 20, rest = 50, think = 45,          -- ticks. After a shot it rests, then it thinks
  shots = 3, fan = 20, shot_speed = 8,                     -- embers, degrees between two, metres per second
  shown = 4.5,                                             -- how long the lines are that say where they will fly
}

feel.warden = {
  made_of = "hit_stone",
  life = 14, tall = 2.9, light = 0, pieces = 18, arrive = 70, fall_stop = 12,
  speed = 2, near = 2.3, flash = 2,                        -- it is so large that a long flash would blind
  announce = 60, active = 3, reach = 3.5,                  -- a whole second with the shield up, then everything around it
  rest = 80, think = 25,                                   -- now one can hit it
}

feel.elder = {
  made_of = "hit_stone",
  life = 44, tall = 4.2, light = 0, pieces = 34, arrive = 100, fall_stop = 14, flash = 2,
  speed = 2.2, angry = 3,                                  -- metres per second, whole and broken
  near = 3, announce = 60, quick = 46, active = 3, reach = 4.3, rest = 75,           -- the shield, whole and broken
  far = 5, announce_run = 48, aim = 30, run = 17, run_way = 11, dazed = 95,          -- the run, and how long a wall costs it
  think = 25,
  call = 75, calls = 3, calm = 900,                        -- ticks that it calls, how many come, ticks until it calls again
}
feel.ring = { speed = 8, to = 13, wide = 0.7 }             -- metres per second, metres

-- The big lamp: ticks from the last fall until a spark flies, how long it flies, how long the room needs to become warm, how far
-- the light reaches, when the words of the end come, how many candles burn again, and after how many ticks each pillar follows.
feel.lamp = { wait = 50, fly = 46, warm = 110, range = 17, told = 200, heals = 1, each = 14 }

-- What boons do. Each of these is a hit, like those of the row.
feel.fire = { burns = 90, pause = 30, damage = 1, push = 0, stop = 0, shake = 0, stun = 10 }                 -- burning steps: ticks
feel.wild = { damage = 1, push = 0.8, stop = 3, shake = 0.1, stun = 24 }           -- the burst of an ember
feel.breath = { damage = 0, push = 2.4, stop = 0, shake = 0, stun = 55, heavy = true }

feel.gifts = { after = 150, near = 1.7 }                   -- ticks after the last fall until they come, metres to take one
feel.door = { sinks = 45 }
feel.fade = { out = 18, come = 26, told = 130 }            -- ticks: dark when he leaves, light again, and how long a room's name stays

-- How many may strike at once, and how many ticks lie between the beginnings of two blows.
feel.turns = { near = 2, far = 1, gap = 20 }

feel.waves = { first = 70, between = 60, each = 12 }       -- ticks until the first, between two, between two arrivals

feel.camera = {
  distance = 17,
  lean = 0.14, lean_most = 1.5,                            -- it looks this much towards the aim, and never farther
  kick = 8, kick_fades = 0.75,                             -- a hit pushes the picture along: how strongly, what is left each tick
  whole = 23,                                              -- how far it goes back at the end, to show the warm hall,
  whole_x = 0.75, whole_z = 1.5,                           -- how much it looks at the lamp then and not at him, and how far before it
  close = 13, close_ticks = 70,                            -- how near it comes when the last one falls, and for how long
  last_stop = 14,                                          -- ticks that time stands still then
  last_slow = 44,                                          -- ticks of slow time after that
  slow = 0.4,                                              -- how fast time runs then: it comes back to full speed at the end
}

return feel
