-- Weather Permitting: the valley has been dry for 212 days, and the next one in the queue is a small cloud. A scene of fifteen seconds.
local M, stage, T = require "motion", require "stage", require "times"
local part, soft, out, into, mix, back, ring, fade, wave, chance = M.part, M.soft, M.out, M.into, M.mix, M.back, M.ring, M.fade, M.wave, M.chance
local floor, abs, max, min = math.floor, math.abs, math.max, math.min

local game = { desk = { color = 0x0A0810FF, mat = false }, docs = {} }

local HINGE, PAGE = 316, 146                                -- where the passport lies: its middle, its upper edge
local MACHINE = 303                                         -- where the machine stands when it stamps
local WELL = 277
local COLUMN, STAGES = 8, 14                                -- of the picture of the valley

-- t: ticks until the machine is ready. a: ticks since the lever, or nil. knob: 0 stay out, 1 fall
function game.new_state()
  return { t = 0, clock = 0, knob = 0.5, goal = 0.5, pulled = false, a = 0, falls = false, over = false }
end

local CAMERA = {
  before = { { 0, 139, 29, 1.75 }, { 70, 147, 31, 1.75 }, { 122, 240, 135, 1 }, { 142, 240, 135, 1 }, { 190, 288, 162, 1.25 } },
  falls = {
    { 0, 288, 162, 1.25 }, { 16, 334, 190, 1.75 }, { 44, 334, 190, 1.75 }, { 66, 352, 204, 2.5 }, { 90, 352, 203, 2.5 }, { 122, 160, 180, 1.5 },
    { 168, 160, 180, 1.5 }, { 222, 343, 18, 1.75 }, { 408, 341, 20, 1.75 }, { 450, 240, 135, 1 },
  },
  stays = {
    { 0, 288, 162, 1.25 }, { 16, 334, 190, 1.75 }, { 44, 334, 190, 1.75 }, { 66, 352, 204, 2.5 }, { 90, 352, 203, 2.5 }, { 122, 160, 180, 1.5 },
    { 206, 160, 180, 1.5 }, { 256, 240, 135, 1 },
  },
}

local function look(state)
  local camera = state.pulled and stage.follow(state.falls and CAMERA.falls or CAMERA.stays, state.a) or stage.follow(CAMERA.before, state.t)
  local x, y = 0, 0
  local function knock(since, much, quiet)
    x = x + ring(since, 5.3, quiet) * much * 0.5
    y = y + fade(since, quiet) * wave(since / 4.7 + 0.25) * much
  end
  if state.pulled then
    knock(state.a - T.hit, 22, 6)
    if state.falls then
      knock(state.a - T.storm, 12, 12)
      knock(state.a - T.slammed, 14, 5)
      knock(state.a - T.title, 16, 5)
    end
  else
    knock(state.t - T.rolled + 6, 5, 5)
  end
  camera.shake_x, camera.shake_y = x, y
  return camera
end

-- ---- rules and sounds ----

local function sound(name, volume, pitch)
  qge.play(name, { volume = volume or 1, pitch = pitch or 1 })
end

local BEFORE = {
  [2] = { "wind", 0.8 }, [T.call] = { "horn", 0.8 }, [T.hop + 1] = { "hop", 0.5 }, [T.hop + 20] = { "hop", 0.55, 1.12 }, [T.shuffle + 2] = { "hop", 0.22, 0.8 },
  [T.shuffle + 12] = { "hop", 0.18, 0.7 }, [74] = { "pan", 0.45 }, [T.rise + 2] = { "rise", 0.55 }, [T.rise + 27] = { "hiccup", 0.5 }, [T.hand] = { "slide", 0.8 }, [T.open + 2] = { "page", 0.9 },
  [T.roll] = { "roll", 0.8 }, [T.rolled - 7] = { "stop", 0.9 }, [T.ready - 6] = { "lamp", 0.5 },
}
local ALWAYS = {
  [1] = { "lever", 0.8 }, [T.hit] = { "stamp", 1 }, [T.lift] = { "lift", 0.8 }, [T.leave] = { "roll", 0.6, 1.15 }, [62] = { "drip", 0.4, 0.8 }, [84] = { "drip", 0.35, 1.05 },
  [T.shut] = { "page", 0.6, 1.2 }, [T.back] = { "slide", 0.6, 1.15 },
}
local FALLS = {
  [T.joy] = { "glad", 0.7 }, [T.jump - 6] = { "leap", 0.8 }, [T.grow] = { "swell", 0.9 }, [T.storm] = { "thunder", 0.9 }, [T.storm + 1] = { "rain", 0.62 },
  [T.drops[1]] = { "plink", 0.9 }, [T.drops[2]] = { "plink", 0.8, 1.19 }, [T.drops[3]] = { "plink", 0.8, 1.335 }, [T.drops[4]] = { "plink", 0.9, 1.5 },
  [338] = { "cheer", 0.5 }, [T.count] = { "count", 0.7 }, [T.count + 7] = { "count", 0.75, 1.06 }, [T.count + 14] = { "count", 0.9, 1.12 },
  [T.wind] = { "twister", 0.7 }, [T.blow + 2] = { "page", 0.8, 1.4 }, [T.slam] = { "shutter", 0.9 }, [T.title] = { "stamp", 1, 0.8 },
}
local STAYS = { [T.sad] = { "sad", 0.7 }, [T.count_on] = { "count", 0.8 } }

local function at(list, tick)
  local one = list[tick]
  if one then sound(one[1], one[2], one[3]) end
end

local function pull(state)
  state.pulled, state.a, state.falls = true, 0, state.knob > 0.5
end

function game.on_start() end

function game.on_tick(state, input)
  state.clock = state.clock + 1
  if state.pulled then
    state.a = state.a + 1
    at(ALWAYS, state.a)
    at(state.falls and FALLS or STAYS, state.a)
    if state.falls and state.a == T.storm then qge.music("valley", { fade = 4, volume = 0.66 }) end
    if state.falls and state.a == T.grown - 6 or not state.falls and state.a == T.hit then qge.music(nil, { fade = 30 }) end
    state.over = state.a >= (state.falls and T.done or T.done_dry)
    if state.over and input.pressed then
      local fresh = game.new_state()
      for name, value in pairs(fresh) do state[name] = value end
    end
    return
  end
  if state.t == 0 then qge.music("waiting", { fade = 10, volume = 0.55 }) end
  if state.t < T.ready then
    state.t = state.t + 1
    at(BEFORE, state.t)
  end
  if state.t < T.ready then return end

  if state.knob ~= state.goal then                         -- it goes over eight teeth
    local before = floor(state.knob * 16)
    local step = 1 / 26
    state.knob = state.knob < state.goal and min(state.goal, state.knob + step) or max(state.goal, state.knob - step)
    if floor(state.knob * 16) ~= before then sound("tooth", 0.5, 0.85 + state.knob * 0.4) end
    if state.knob == state.goal then sound("lamp", 0.7, state.goal == 1 and 1.26 or 0.7) end
  end
  if not input.pressed then return end
  local x, y = stage.from_canvas(look(state), input.x, input.y)
  if x > MACHINE + 11 and x < MACHINE + 77 and y > 140 and y < 170 then state.goal = x > MACHINE + 44 and 1 or 0
  elseif x > MACHINE + 104 and y > 96 and y < 200 and state.knob == state.goal and state.goal ~= 0.5 then pull(state) end
end

-- ---- pictures. They only look at the state ----

local function white(alpha) return 0xFFFFFF00 + floor(max(0, min(1, alpha)) * 255) end

local function hops(p, count, high)                         -- how high above the ground on the way
  if p <= 0 or p >= 1 then return 0 end
  return abs(wave(p * count / 2)) * high
end

local QUEUE = {                                             -- name, place, size, height of its feet, ticks to a picture
  { "twister_far", 98, 38, 44, 84, 3 }, { "snow_far", 58, 40, 44, 78, 7 }, { "fog_far", 2, 56, 30, 76, 9 }, { "thunder_far", -52, 52, 64, 86, 8 },
}

local function valley(S, state, a)
  for i = 0, 34 do
    local x = 200 + i * COLUMN
    local starts = T.green + abs(x + 4 - WELL) * 0.24 + chance(i, 3) * 6
    local p = part(a, starts, starts + 74)
    S.image("valley", x, 0, COLUMN, 98, { frame = floor(p * (STAGES - 1) + 0.5) * 35 + i })
  end
end

local PEOPLE = { { 1, 226 }, { 4, 243 }, { 2, 296 }, { 3, 312 }, { 5, 392 }, { 6, 406 } }

local function people(S, state, a)
  for i, one in ipairs(PEOPLE) do
    local frame, up = (state.clock // 40 + i) % 2, 0
    if a > T.over + 16 + i * 4 then frame = 2 end
    if a > T.grown + i * 3 then frame = 3 end
    if a > T.storm + 8 + i * 4 then
      frame = 4 + (state.clock // 5 + i * 3) % 4
      up = abs(wave((state.clock + i * 9) / 20 / 2)) * 5
    end
    S.image("people", one[2], 62 + i % 2 * 5 - up, 20, 26, { frame = (one[1] - 1) * 8 + frame })
  end
end

local function rain(S, state, a)
  if a < T.storm then return end
  local much = part(a, T.storm, T.storm + 40)
  for i = 1, floor(40 + 200 * much) do
    local depth = chance(i, 7)
    local fast = 3.4 + depth * 2.6
    local way = 170
    local y = (chance(i, 1) * way + state.clock * fast) % way - 70
    local x = 206 + chance(i, 2) * 290 - y * 0.12
    local ground = 72 + depth * 24
    if x > 206 then
      if y < ground - 4 then
        S.rect(x, y, 1, 4 + depth * 5, depth > 0.6 and 0xC8EAF8B0 or 0x8FB8D870)
      elseif y < ground + 8 then
        S.rect(x - 1, ground, 1, 1, 0xE6FBFFC0)
        S.rect(x + 1, ground - 1, 1, 1, 0xE6FBFFC0)
      end
    end
  end
end

-- The way of the small cloud over the wall, and what it becomes there.
local function flight(S, state, a)
  if a < T.over - 8 or a < 0 then return end
  local up = out(part(a, T.over - 8, T.over + 18))
  local way = part(a, T.over - 2, T.grown - 10)
  local across = mix(way, soft(way), 0.6)
  local x = mix(190, 338, across)
  local y = mix(74, -16, up) + wave(state.clock / 14 / 6.283) * 2 + across * 22
  local p = part(a, T.grow, T.grown)
  p = min(1, soft(p) + wave(p * 1.5) * 0.025)
  if p < 1 then
    S.image("nimbus_swell", x - 128, y - 136, 256, 148, { frame = floor(p * 23 + 0.5) })
  else
    S.image("nimbus_grown", x - 128, y - 136, 256, 148, { frame = state.clock // 9 % 6 })
  end
  local glad = a > T.storm + 4 and 4 or (a > T.grown - 8 and a < T.storm) and 5 or a % 70 < 4 and 2 or 0
  local size = mix(0.42, 1, p)
  local ex, ey = x - 24 * size, y - mix(15, 46, p)
  S.image("eyes", ex, ey, 48 * size, 22 * size, { frame = glad })
  if p > 0.5 then S.image("mouth", x - 8, y - 24, 16, 10, { frame = glad == 4 and 3 or glad == 5 and 1 or 0 }) end
end

local function world(S, state, t, a)
  if not state.falls then a = -1 end                       -- nothing comes over the wall
  S.image("sky_dry", 0, -64, 480, 162)
  local wet = soft(part(a, T.grow + 8, T.grown + 16))
  if wet > 0 then S.image("sky_rain", 0, -64, 480, 162, { color = white(wet) }) end
  if a >= T.storm and a < T.storm + 9 and a % 5 < 3 then S.image("bolt", 392, -40, 60, 110) end
  S.image("outside", 0, -64, 480, 162)
  valley(S, state, a)
  -- the queue
  for i, one in ipairs(QUEUE) do
    local p = part(t, T.shuffle + i * 7, T.shuffle + i * 7 + 20)
    local x = one[2] + soft(p) * 34
    local y = one[5] - one[4] + wave((state.clock / 23 + i * 1.9) / 6.283) * 1.6 - hops(p, 1, 5)
    if i == 1 and a > T.wind - 44 then                       -- it is its turn next
      local q = part(a, T.wind - 44, T.wind - 14)
      x, y = x + q * 38, y - hops(q, 2, 9)
    end
    if i > 1 or a < T.wind - 14 then S.image(one[1], x, y, one[3], one[4], { frame = (state.clock // one[6] + i * 3) % 8 }) end
  end
  if t < T.inside + 6 then
    local p = part(t, T.hop, T.inside)
    S.image("nimbus_far", mix(132, 170, p), 52 + wave(state.clock / 19 / 6.283) * 1.4 - hops(p, 2, 13), 36, 28, { frame = state.clock // 8 % 8 })
  end
  flight(S, state, a)
  people(S, state, a)
  for _, tick in ipairs(T.drops) do                         -- the first drops, one by one
    local p = part(a, tick - 15, tick)
    if p > 0 and p < 1 then S.rect(WELL - 0.5, mix(6, 70, p * p), 1.5, 5, 0xE6FBFFFF) end
    local q = part(a, tick, tick + 12)
    if q > 0 and q < 1 then
      for s = -1, 1, 2 do
        S.rect(WELL + s * (1 + q * 7), 69 - wave(q / 2) * 6, 1.4, 1.4, 0xE6FBFFFF)
        S.rect(WELL + s * (1 + q * 4), 69 - wave(q / 2) * 10, 1.2, 1.2, 0xA6E0F4FF)
      end
    end
  end
  rain(S, state, a)
  S.image("wall", 160, -64, 56, 162)
  if t > T.call and t < T.call + 50 then
    local p = back(part(t, T.call, T.call + 9), 2.2)
    local w, h = 40 * p, 20 * p
    S.image("next", 160 - w, 40 - h * 0.7 + wave(t / 5 / 6.283) * 0.6, w, h)
  end
  local flash = max(0, 1 - part(a, T.storm, T.storm + 16)) * (a >= T.storm and 1 or 0)
  if flash > 0 then S.rect(0, -64, 480, 162, 0xF4FBFF00 + floor(flash * 215)) end
end

local function applicant(S, state, t, a)
  local x, y = 88, 0
  local up = back(part(t, T.rise, T.risen), 1.5)
  y = mix(300, 226, up) + wave(state.clock / 24 / 6.283) * 2
  if state.pulled and state.falls then
    x = mix(x, 118, soft(part(a, -1, 4)))
  end
  local watches = soft(part(t, T.opened - 20, T.rolled))
  x = mix(88, 116, watches)
  local eyes, mouth = 0, 0
  if state.clock % 97 < 4 then eyes = 2 end
  if t >= T.rise + 27 and t < T.rise + 37 then eyes, mouth = 5, 2; y = y - wave(part(t, T.rise + 27, T.rise + 37) / 2) * 6 end   -- a hiccup
  if t > T.rolled - 8 then mouth = 1 end
  if state.pulled then
    if a < T.hit then eyes = a > 4 and 5 or eyes
    elseif a < T.joy then eyes, mouth = 3, 2 end
    if a >= T.hit then
      y = y - ring(a - T.hit, 17, 11) * 9
      x = mix(x, 88, soft(part(a, T.leave, T.joy)))
    end
    if state.falls then
      if a >= T.joy then
        eyes, mouth = 4, 3
        y = y - hops(part(a, T.joy, T.joy + 48), 3, 11)
      end
      local squat = soft(part(a, T.jump - 14, T.jump - 3)) * 13
      y = y + squat - into(part(a, T.jump - 3, T.jump + 15)) * 190
      if a > T.jump + 16 then return end
    elseif a >= T.sad then
      eyes, mouth = 1, 1
      y = y + soft(part(a, T.sad, T.sad + 40)) * 9 + soft(part(a, T.sink, T.sunk)) * 100
      for i = 0, 3 do                                       -- it rains a little, on itself
        local p = (a / 34 + i * 0.27) % 1
        if a > T.sad + 20 and a < T.sunk then S.rect(x + (i % 2 == 0 and -13 or 14) + i, y - 34 + p * p * 40, 2, 3, 0x5CB0E2FF) end
      end
    end
  end
  S.image("nimbus", x - 56, y - 70, 112, 78, { frame = state.clock // 8 % 8 })
  local dart = t > T.rolled and not state.pulled and wave(state.clock / 9 / 6.283) * 1.2 or 0
  S.image("eyes", x - 22 + watches * 4 * (state.pulled and a > T.leave and 0 or 1) + dart, y - 44, 48, 22, { frame = eyes })
  S.image("mouth", x - 6, y - 22, 16, 10, { frame = mouth })
end

local function twister(S, state, a)
  if not state.falls or a < T.wind then return end
  local up = back(part(a, T.wind, T.wind + 26), 1.4)
  local x = 88 + wave(a / 5 / 6.283) * 5
  S.image("twister", x - 50, mix(262, 156, up), 100, 94, { frame = a // 2 % 8 })
  for i = 0, 10 do                                          -- what it carries
    local turn = a / 7 + i * 0.7
    local depth = wave(turn / 6.283 + 0.25)
    S.rect(x + wave(turn / 6.283) * (22 + i * 3), mix(330, 240, up) - i * 7, 3, 2, depth > 0 and 0xE2D1A9FF or 0x6D5850FF)
  end
end

local function booth(S, state, t, a)
  S.image("booth", 0, 104, 176, 172)
  if t >= T.rise then applicant(S, state, t, a) end
  if state.pulled then twister(S, state, a) end
  S.image("glass", 10, 114, 156, 138)
  if state.pulled and state.falls and a >= T.slam then
    local p = part(a, T.slam, T.slammed)
    S.image("shutter", 10, 114 - 138 * (1 - into(p)) - abs(ring(a - T.slammed, 9, 5)) * 5, 156, 138)
  end
  S.image("frame", 0, 104, 176, 172)
end

local function passport(S, state, t, a)
  if t < T.hand or a >= T.gone and state.pulled then return end
  local p = back(part(t, T.hand, T.handed), 0.7)
  local x, turn = mix(-250, 0, p), mix(-26, 0, p)
  local page = floor(soft(part(t, T.open, T.opened)) * 19 + 0.5)
  if state.pulled then
    if a > T.shut then page = floor((1 - soft(part(a, T.shut, T.closed))) * 19 + 0.5) end
    local q = into(part(a, T.back, T.gone))
    x, turn = x - q * 250, turn - q * 20
  end
  local y = PAGE - 20
  if state.pulled and a >= T.hit then y = y + ring(a - T.hit, 8, 4) * 1.5 end
  if page >= 18 then S.image("passport_shade", HINGE - 96 + 2, y + 1, 192, 140) end
  S.image("passport", HINGE - 96 + x, y, 192, 140, { frame = page, turn = turn ~= 0 and turn or nil })
  if state.pulled and a >= T.hit and page >= 11 then
    local ink = state.falls and "print_fall" or "print_stay"
    S.image(ink, 321, 188, 80, 40)
    local wet = 1 - part(a, T.lift, T.leave + 40)
    if wet > 0 then S.image(ink, 320.5, 187.5, 80, 40, { color = 0xFFFFFF00 + floor(wet * 90) }) end
    local color = state.falls and 0x1F5FAEFF or 0xB03A30FF
    for i, d in ipairs({ { 332, 224, 15 }, { 356, 227, 9 }, { 384, 226, 19 } }) do
      local q = part(a, 36 + i * 9, 92 + i * 9)
      local long = (1 - (1 - q) ^ 2) * d[3]
      if q > 0 then
        S.rect(d[1], d[2], 1, long, color)
        S.rect(d[1] - 0.5, d[2] + long - 1, 2, 2.5, color)
      end
    end
  end
end

local function machine(S, state, t, a)
  if t < T.roll or state.pulled and a > T.left then return end
  local x, speed
  if state.pulled then
    local p = part(a, T.leave, T.left)
    x = mix(MACHINE, 500, into(p) * 0.6 + p * p * 0.4)
    speed = p
  else
    local p = part(t, T.roll, T.rolled)
    x = mix(500, MACHINE, back(p, 0.9))
    speed = 1 - p
  end
  local y = 108
  if speed > 0 and speed < 1 then y = y + wave(x / 6 / 2) * 0.7 end     -- over the teeth of the rail
  local since = state.pulled and a - T.hit or -1
  y = y - (since >= 0 and fade(since, 5) * wave((since * 0.8) / 6.283 + 0.25) * 3 or 0)
  -- the plate
  local down = 0
  if state.pulled then
    if a <= T.hit then down = into(part(a, T.hit - 4, T.hit)) - wave(part(a, 0, T.hit - 4) / 2) * 0.07
    elseif a <= T.lift then down = 1
    else down = 1 - back(part(a, T.lift, T.lifted), 1.6) end
  end
  S.image("plate_shade", x + 12, mix(150, 192, down), 96, 40, { color = white(0.4 + down * 0.5) })
  S.image("plate", x + 14, mix(y + 2, 153, down), 88, 76)
  -- the lever stands behind the hull
  local turn = 0
  if state.pulled then
    if a <= T.hit then turn = into(part(a, 0, T.hit)) * 11 - wave(part(a, 0, 8) / 2) * 1.5
    else turn = 11 * (1 - soft(part(a, T.lift - 2, T.lifted + 6))) end
  elseif t >= T.ready and state.goal ~= 0.5 and state.knob == state.goal then turn = max(0, wave(state.clock / 12 / 6.283)) * 1.4
  else turn = max(0, ring(t - T.rolled + 6, 12, 8)) * 3 end
  S.image("lever", x + 96, y - 14, 72, 104, { frame = max(0, min(11, floor(turn + 0.5))) })
  S.image("machine", x, y, 116, 74)
  local rock = speed > 0 and speed < 1 and state.clock // 3 % 8 or since >= 0 and since < 40 and state.clock // 4 % 8 or (t < T.rolled + 26 and not state.pulled) and state.clock // 6 % 8 or 0
  S.image("ink", x + 15, y + 16, 40, 12, { frame = rock })
  S.image("knob", x + mix(17, 57, state.knob), y + 43, 15, 15)
  local weather = state.knob * 10 + wave(state.clock / 7 / 6.283) * 0.6 * state.knob + max(0, ring(since, 10, 9)) * 3
  S.image("needle", x + 80, y + 32, 24, 24, { frame = max(0, min(12, floor(weather + 0.5))) })
  local on = t >= T.ready - 6
  local lamp = 0
  if on then lamp = state.knob > 0.94 and 1 or state.knob < 0.06 and 2 or state.clock // 12 % 2 == 0 and 1 or 0 end
  S.image("lamp", x + 95, y + 13, 13, 13, { frame = lamp })
  if lamp > 0 then S.image("glow", x + 101.5 - 34, y + 19.5 - 34, 68, 68, { color = lamp == 1 and 0x7CCBFF66 or 0xFF6A5866 }) end
  if on and not state.pulled then
    S.image("glow", x + 14, y + 26, 60, 44, { color = 0xFFE9B028 })
  end
  -- dust from under the plate
  if since >= 0 and since < 26 then
    for i = 1, 22 do
      local side = i % 2 == 0 and 1 or -1
      local far = out(since / 26) * (16 + chance(i, 4) * 34)
      local size = (1 - since / 26) * (2 + chance(i, 6) * 3)
      S.rect(361 + side * (40 + far), 222 - chance(i, 5) * 14 - since * 0.2 * chance(i, 8) + into(since / 26) * 6, size, size, i % 5 == 0 and 0x5CB0E2D0 or 0xD8CBBDA0)
    end
  end
end

local function counter(S, state, a)
  S.image("counter", 182, 128, 52, 34)
  local old, new = { 2, 1, 2 }, state.falls and { 0, 0, 0 } or { 2, 1, 3 }
  for i = 1, 3 do
    local x = 187 + (i - 1) * 14
    local start = state.falls and T.count + (i - 1) * 7 or T.count_on
    local p = state.pulled and old[i] ~= new[i] and part(a, start - 5, start + 5) or 0
    if not state.falls and old[i] == new[i] then p = 0 end
    local digit = p >= 0.5 and new[i] or old[i]
    local open = abs(wave(p / 2 + 0.25))
    S.image("digits", x, 133 + 7 * (1 - open), 13, 14 * open, { frame = digit })
  end
end

local function letter(S, state, a)
  if state.pulled and state.falls and a > T.blow then
    local p = part(a, T.blow, T.blow + 40)
    if p >= 1 then return end
    local x = 188 + p * 330
    local y = 190 - wave((p * 2.4) / 6.283) * 150
    S.image("letter", x, y, 58, 66, { turn = p * 400 })
    return
  end
  local shake = state.pulled and state.falls and a > T.wind and wave((a * 1.1) / 6.283) * part(a, T.wind, T.blow) * 7 or 0
  S.image("letter", 184, 190, 58, 66, { turn = shake ~= 0 and shake or nil })
end

local function desk(S, state, t, a)
  S.image("desk", 176, 104, 304, 172)
  counter(S, state, a)
  local bloom = state.pulled and state.falls and part(a, T.count + 4, T.wind + 40) or 0
  S.image("plant", 440, 208, 40, 56, { frame = floor(soft(bloom) * 5 + 0.5) })
  letter(S, state, a)
  passport(S, state, t, a)
  machine(S, state, t, a)
end

local function title(S, state, a)
  local start = T.title
  if not state.falls or a < start - 5 then return end
  local p = part(a, start - 5, start)
  local big = mix(1.7, 1, into(p))
  local w, h = 300 * big, 74 * big
  local x, y = 323 - w / 2, 188 - h / 2
  if p == 1 then S.image("title_dark", x + 2, y + 2, w, h, { color = 0xFFFFFFC0 }) end
  S.image("title", x, y, w, h, { color = white(0.35 + 0.65 * p) })
end

function game.on_draw(state)
  local S = stage.through(look(state))
  local t, a = state.t, state.pulled and state.a or -1
  desk(S, state, t, a)
  booth(S, state, t, a)
  if S.top < 98 then world(S, state, t, a) end                -- it hides the shutter that comes down
  S.image("ledge", 0, 98, 480, 10)
  qge.draw_image("corners", 0, 0, 1920, 1080)
  title(S, state, a)
  if not state.pulled and state.clock > T.ready + 240 and state.clock // 40 % 3 > 0 then
    qge.draw_text(state.goal == 0.5 and "Stay out, or fall? Click on one" or "Now the lever", 960, 1000, 34, 0xF1E6C6FF, "middle")
  elseif state.over and state.a > (state.falls and T.done or T.done_dry) + 90 then
    qge.draw_text("Click to see it again", 960, 1010, 30, 0xF1E6C6C0, "middle")
  end
  if state.t == 0 and not state.pulled then qge.draw_rect(0, 0, 1920, 1080, 0x0A0810FF)
  elseif state.t < 12 and not state.pulled then qge.draw_rect(0, 0, 1920, 1080, 0x0A081000 + floor((1 - state.t / 12) * 255)) end
end

return game
