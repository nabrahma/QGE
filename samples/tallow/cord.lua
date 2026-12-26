-- The cord of the last bell. It comes down when the ringer is no more. Whoever pulls it has won.
local Cord = { name = "Cord", shape = "none", sprite = "chain", sprite_height = 12, tint = "#ffe0a8", glow = 0.5, shadow = false, ready = false, high = 0, down = 0, swing = 0 }

function Cord.on_spawn(me)
  me.high = me.y
  me.y = me.high + 9
end

function Cord.on_tick(me, state, input)
  if not me.ready then return end
  me.down = math.min(120, me.down + 1)
  me.y = me.high + 9 - 9 * me.down / 120
  if state.won then                                        -- the great bell swings, slower and slower
    me.swing = me.swing + 1
    local bell = qge.find("Bell")
    bell.roll = 16 * qge.sin(me.swing * 3) * math.max(0.2, 1 - me.swing / 900)
    me.y = me.high + 0.5 * qge.sin(me.swing * 3)
    if me.swing % 120 == 60 then qge.play("bell", { pitch = 0.6, volume = math.max(0.15, 1 - me.swing / 900) }) end
    return
  end
  local hero = qge.find("Tallow")
  if me.down < 120 or not hero or hero.hp <= 0 or not hero.on_ground or math.abs(hero.x - me.x) > 1.4 then return end
  state.near, state.near_left = "ring", 2
  if input:pressed("use") or input:pressed("special") then
    state.won, state.says_left = true, 0
    qge.play("bell", { pitch = 0.6 })
    qge.flash(0xFFE8C050, 90)
    qge.shake(0.2, 90)
    local room = qge.room()                                 -- morning
    room.saturation, room.bright_tint, room.background = 1.25, 0xFFE0A0FF, 0x6A4A3CFF
    qge.achieve "bell"
  end
end

return Cord
