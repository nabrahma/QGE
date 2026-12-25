-- Which file plays for what. The game knows only the names on the left; the files are in assets/sounds and are made by
-- make/sounds.py, which also decides how loud they are among each other.
-- Each line: the file, how loud, how high, how much is left to chance. Two files are two layers of one sound. A file that ends in
-- a star has three kinds, bone1 to bone3, or as many as `kinds` says, so that a row of hits is no machine.
local SOUNDS = {
  swing_light = { { "swing_light", 1, 1, 0.25 } },
  swing_heavy = { { "swing_heavy", 1, 1, 0.1 } },
  hit_bone = { { "bone*", 1, 1, 0.15 } },
  hit_stone = { { "stone*", 1, 1, 0.15 } },
  hit_heavy = { { "hit_heavy", 1, 1, 0.08 } },             -- comes on top of what it met: this is what one feels
  step = { { "step*", 1, 1, 0.2, kinds = 4 } },
  hurt = { { "hurt", 1, 1, 0 }, { "flesh*", 0.6, 1, 0.1 } },
  fall = { { "fall", 1, 1, 0 } },
  dash = { { "dash", 1, 1, 0.1 } },
  throw = { { "throw", 1, 1, 0.1 } },
  ember_lands = { { "ember_lands", 1, 1, 0.15 } },
  ember_back = { { "ember_back", 1, 1, 0 } },                    -- he can throw one more
  foe_rises = { { "foe_rises", 1, 1, 0.2 } },
  foe_is_sure = { { "foe_is_sure", 1, 1, 0.05 } },                -- too late to stop it
  foe_falls = { { "foe_falls", 1, 1, 0.12 } },
  husk_announces = { { "husk_announces", 1, 1, 0.1 } },
  husk_strikes = { { "husk_strikes", 1, 1, 0.12 } },
  spitter_announces = { { "spitter_announces", 1, 1, 0.05 } },
  spitter_shoots = { { "spitter_shoots", 1, 1, 0.1 } },
  warden_announces = { { "warden_announces", 1, 1, 0 } },
  warden_strikes = { { "warden_strikes", 1, 1, 0 } },
  elder_calls = { { "elder_calls", 1, 1, 0 } },
  elder_runs = { { "elder_runs", 1, 1, 0 } },
  spark_flies = { { "spark_flies", 1, 1, 0 } },
  lamp_catches = { { "lamp_catches", 1, 1, 0 } },
  pillar_catches = { { "pillar_catches", 1, 1, 0.1 } },
  gift_comes = { { "gift_comes", 1, 1, 0.02 } },
  gift_taken = { { "gift_taken", 1, 1, 0 } },
  door = { { "door", 1, 1, 0 } },
}

-- Plays it where `at` is, or everywhere without it. Which of its kinds it is comes from the place and from how much life is
-- left, for a warden does not move when it is hit. qge.random belongs to the rules, and a sound must not change them.
return function(name, at)
  for _, layer in ipairs(SOUNDS[name]) do
    local kind = at and math.floor(math.abs(at.x * 7 + at.z * 13) + (at.hp or 0)) % (layer.kinds or 3) + 1 or 1
    qge.play(layer[1]:gsub("%*", tostring(kind)), { volume = layer[2], pitch = layer[3], vary = layer[4], x = at and at.x, z = at and at.z })
  end
end
