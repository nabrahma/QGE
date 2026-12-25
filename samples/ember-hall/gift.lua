-- A small flame on a stone: one of three boons. Whoever stands next to it and presses E has it, and the other two go out.
local boons = require "boons"
local feel = require "feel"
local sound = require "sound"

local Gift = {
  model = "cylinder", scale = { 0.6, 0.55, 0.6 }, tint = "#59657a", shape = "circle", radius = 0.5, fixed = true,
  solid = false,                                           -- until he is not where it stands, or it would throw him aside
  lamp = "#ffa04c", lamp_range = 4, lamp_power = 4, lamp_height = 1.1, lamp_flicker = 0.3,
  boon = "", time = 0,
}

function Gift.on_spawn(me, state)
  me.tongue = qge.spawn("flame", me.x, me.z, { y = 0.5 })
  qge.spawn("ripple", me.x, me.z, { to = 1.5 })
  sound("gift_comes", me)
end

-- The one that he would take now, or nil.
function Gift.nearest()
  local keeper = qge.find("Keeper")
  return qge.nearest("gift", keeper, feel.gifts.near)
end

function Gift.on_tick(me, state)
  me.time = me.time + 1
  local keeper, mine = qge.find("Keeper"), Gift.nearest() == me
  me.solid = me.solid or keeper:distance(me) > me.radius * me.sx + keeper.radius + 0.05
  me.tongue.high = mine and 1.4 or 0.9
  if mine and me.time > 20 and state.open == 0 and keeper.takes then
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
