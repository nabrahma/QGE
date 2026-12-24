-- Which file plays for what. The game knows only the names on the left. The files of the engine stand in until Ember Hall has
-- its own: then `hit_heavy` is assets/sounds/hit_heavy.wav, and its line here goes away or becomes shorter.
-- Each line: the file, how loud, how high, how much is left to chance. Two files are two layers of one sound.
local SOUNDS = {
  swing_light = { { "paper", 0.45, 1.7, 0.25 } },
  swing_heavy = { { "paper", 0.8, 0.9, 0.15 } },
  hit_light = { { "stamp", 0.75, 1.5, 0.2 } },
  hit_heavy = { { "stamp", 1, 1, 0.1 }, { "stamp", 1, 0.5, 0.05 } },             -- the low one is what one feels
  dash = { { "paper", 0.5, 0.65, 0.1 } },
  throw = { { "paper", 0.6, 1.3, 0.1 } },
  ember_lands = { { "stamp", 0.4, 1.9, 0.2 } },
  ember_back = { { "ring", 0.2, 1.8, 0 } },                -- he can throw one more
  foe_rises = { { "paper", 0.35, 0.5, 0.2 } },
  husk_announces = { { "ring", 0.22, 0.5, 0.1 } },
  foe_is_sure = { { "ring", 0.3, 1, 0.05 } },             -- too late to stop it
  husk_strikes = { { "paper", 0.7, 0.75, 0.15 } },
  spitter_announces = { { "ring", 0.25, 0.8, 0.05 } },
  spitter_shoots = { { "paper", 0.8, 1.1, 0.1 } },
  warden_announces = { { "ring", 0.45, 0.5, 0 }, { "stamp", 0.6, 0.5, 0 } },
  warden_strikes = { { "stamp", 1, 0.5, 0 }, { "stamp", 1, 0.7, 0 }, { "paper", 0.9, 0.5, 0 } },
  elder_calls = { { "ring", 0.6, 0.5, 0 }, { "stamp", 1, 0.5, 0 }, { "paper", 0.8, 0.5, 0 } },
  elder_runs = { { "stamp", 0.8, 0.6, 0 }, { "paper", 1, 0.6, 0 } },
  foe_falls = { { "stamp", 0.8, 0.6, 0.1 }, { "paper", 0.6, 0.55, 0.1 } },
  hurt = { { "stamp", 1, 0.7, 0 }, { "stamp", 1, 0.5, 0 } },
  fall = { { "stamp", 1, 0.5, 0 }, { "ring", 0.4, 0.5, 0 } },
  spark_flies = { { "paper", 0.5, 0.5, 0 } },
  pillar_catches = { { "paper", 0.5, 0.7, 0.2 } },
  gift_comes = { { "ring", 0.25, 1.4, 0.1 } },
  gift_taken = { { "ring", 0.6, 1.2, 0 }, { "paper", 0.7, 0.7, 0 } },
  door = { { "stamp", 0.9, 0.5, 0 }, { "paper", 0.8, 0.5, 0 } },
  lamp_catches = { { "ring", 0.6, 0.75, 0 }, { "paper", 1, 0.5, 0 }, { "stamp", 0.7, 0.5, 0 } },
}

-- Plays it where `at` is, or everywhere without it.
return function(name, at)
  for _, layer in ipairs(SOUNDS[name]) do
    qge.play(layer[1], { volume = layer[2], pitch = layer[3], vary = layer[4], x = at and at.x, z = at and at.z })
  end
end
