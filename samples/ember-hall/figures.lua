-- How the foes stand, built from simple shapes until they have models. Every figure has two functions: one that makes its
-- parts, and one that puts them where they belong. The rules never ask for a part.
local look = require "look"

local figures = {}
local part, stick, mix = look.part, look.stick, look.mix
local BONE, PALE, LIMB, HOT = "#93a3b4", "#c3ced8", "#7f8fa0", "#ff5200"

-- Something that glows before a blow. heat from 0 to 1.
local function glow(one, heat, size)
  one.glow, one.lamp_range = heat * 2, heat * 3.4
  one.tint = heat > 0 and HOT or LIMB
  one.sx, one.sy, one.sz = size, size, size
end

-- ---- the husk: thin and bent, one arm hangs, the other one strikes ----
function figures.husk(me)
  me.trunk = part(me, "capsule", { 0.72, 1.35, 0.72 }, BONE)
  me.head = part(me, "sphere", { 0.4, 0.4, 0.4 }, PALE)
  me.arm = part(me, "cylinder", { 0.13, 1, 0.13 }, LIMB)
  me.idle = part(me, "cylinder", { 0.12, 0.8, 0.12 }, LIMB)
  me.claw = part(me, "sphere", { 0.26, 0.26, 0.26 }, LIMB, { lamp = "#ff5a20", lamp_power = 5, lamp_height = 0 })
end

-- lean and side: degrees forwards and sideways. arm: 180 hangs down, 0 points up, 90 forwards. heat: how the claw glows.
function figures.pose_husk(me, lean, side, arm, heat)
  me.trunk.x, me.trunk.pitch, me.trunk.roll = 0, lean, side
  local ahead, up = qge.sin(lean), qge.cos(lean)
  me.head.y, me.head.z, me.head.x = up * 1.12 + 0.05, ahead * 1.25 + 0.1, -qge.sin(side) * 1.1
  local y, z = up * 0.95, ahead * 0.95
  local tx, ty, tz = stick(me.arm, 0.32, y, z, 0, arm, 0.95)
  stick(me.idle, -0.32, y, z, 0, 165 + lean * 0.3, 0.75)
  me.claw.x, me.claw.y, me.claw.z = tx, ty - 0.13, tz
  glow(me.claw, heat, 0.26 + heat * 0.12)
end

-- ---- the spitter: round, with a head that is too large and a mouth that glows ----
function figures.spitter(me)
  me.trunk = part(me, "sphere", { 0.95, 0.8, 0.95 }, BONE)
  me.head = part(me, "sphere", { 0.98, 0.9, 0.98 }, PALE)
  me.mouth = part(me, "sphere", { 0.4, 0.4, 0.4 }, LIMB, { lamp = "#ff5a20", lamp_power = 5, lamp_height = 0 })
end

function figures.pose_spitter(me, lean, side, heat)
  local ahead, up = qge.sin(lean), qge.cos(lean)
  me.trunk.x, me.trunk.y = 0, 0.12
  local swell = 1 + heat * 0.22
  me.head.x, me.head.y, me.head.z = -qge.sin(side) * 0.7, up * 0.7, ahead * 0.8
  me.head.sx, me.head.sy, me.head.sz = 0.98 * swell, 0.9 * swell, 0.98 * swell
  local dx, dz = me.head.x, me.head.z + qge.cos(lean) * 0.42 * swell
  me.mouth.x, me.mouth.y, me.mouth.z = dx, me.head.y + 0.28 * swell - ahead * 0.3, dz
  glow(me.mouth, heat, 0.36 + heat * 0.16)
end

-- ---- the warden: wide, with a shield of stone that it lifts over its head ----
function figures.warden(me)
  me.trunk = part(me, "box", { 1.35, 1.6, 0.95 }, "#76869a", { flash = "#ffffff90" })         -- so large that all of it in white would blind
  me.head = part(me, "sphere", { 0.6, 0.6, 0.6 }, PALE)
  me.shield = part(me, "box", { 1.75, 0.28, 1.35 }, "#59677c", { flash = "#ffffff70" })
  me.ember = part(me, "box", { 1.1, 0.12, 0.8 }, LIMB, { lamp = "#ff5a20", lamp_power = 8, lamp_height = 0 })
  me.leg = part(me, "cylinder", { 0.42, 0.55, 0.42 }, LIMB)
  me.foot = part(me, "cylinder", { 0.42, 0.55, 0.42 }, LIMB)
end

-- lift: 0 holds the shield in front of it, 1 over its head, less than 0 is on the ground. heat: how the stone glows from below.
function figures.pose_warden(me, lean, side, lift, heat)
  local ahead, up = qge.sin(lean), qge.cos(lean)
  heat = heat or 0
  me.trunk.x, me.trunk.y, me.trunk.pitch, me.trunk.roll = 0, 0.45, lean, side
  me.leg.x, me.foot.x = 0.36, -0.36
  me.head.x, me.head.y, me.head.z = -qge.sin(side) * 1.5, 0.45 + up * 1.45, ahead * 1.6 + 0.1
  local high = math.max(0, lift)
  local y, z = mix(1.05, 2.55, high), mix(0.95, 0.1, high)
  if lift < 0 then y, z = mix(1.05, 0.12, -lift / 0.35), mix(0.95, 1.35, -lift / 0.35) end
  local tilt = lift < 0 and mix(78, 8, -lift / 0.35) or mix(78, 0, high)               -- upright in front, level above and below
  me.shield.y, me.shield.z, me.shield.pitch = y, z, tilt
  me.ember.y, me.ember.z, me.ember.pitch = y - 0.09 * qge.cos(tilt), z + 0.09 * qge.sin(tilt), tilt
  me.ember.glow, me.ember.lamp_range = heat * 2, heat * 6
  me.ember.tint = heat > 0 and HOT or "#59677c"
end

return figures
