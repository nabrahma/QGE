-- A small flame on a stone: one of three boons. Whoever stands next to it and presses E has it, and the other two go out.
local boons = require "boons"
local feel = require "feel"
local sound = require "sound"

local Gift = {
  model = "cylinder", scale = { 0.6, 0.55, 0.6 }, tint = "#59657a", shape = "circle", radius = 0.5, solid = true, fixed = true,
  lamp = "#ffa04c", lamp_range = 4, lamp_power = 4, lamp_height = 1.1, lamp_flicker = 0.3,
  boon = "", time = 0,
}

function Gift.on_spawn(me, state)
  me.tongue = qge.spawn("", me.x, me.z, { y = 0.5, model = "cone", scale = { 0.42, 0.01, 0.42 }, tint = "#ffc830", glow = 1.3, shadow = false })
  qge.spawn("ripple", me.x, me.z, { to = 1.5 })
  sound("gift_comes", me)
end

-- The one that he would take now, or nil.
function Gift.nearest()
  local keeper = qge.find("Keeper")
  return qge.nearest("gift", keeper, feel.gifts.near)
end

function Gift.on_tick(me, state, input)
  me.time = me.time + 1
  local mine = Gift.nearest() == me
  local tall = (mine and 1.4 or 0.9) * math.min(1, me.time / 12)
  me.tongue.sy = tall * (1 + 0.12 * qge.sin(me.time * 15 + me.x * 40))
  me.tongue.roll = 7 * qge.sin(me.time * 8 + me.x * 60)
  if mine and me.time > 20 and state.open == 0 and input:pressed("use") then
    local keeper = qge.find("Keeper")
    state.boons[#state.boons + 1] = me.boon
    keeper:warm_up(state, boons.get(me.boon))
    state.open = 1                                         -- the door hears it
    sound("gift_taken", me)
    qge.sparks { at = me, y = 1, count = 40, speed = 4, up = 5, seconds = 0.8 }
    for _, gift in ipairs(qge.things("gift")) do
      qge.spawn("shard", gift.x, gift.z, { stays = true, model = "", mark = "spot", mark_radius = 0.9, mark_color = 0x05060A90 })
      gift.tongue:remove()
      gift:remove()
    end
  end
end

return Gift
