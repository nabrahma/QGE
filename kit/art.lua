-- What the scripts in art/ find in `art`, besides art.sin, art.cos, art.angle, art.chance and art.noise, which the program gives them.
-- Angles are degrees. t is how far an animation is, from 0 to 1.

-- Goes up to 1, down to -1 and back to 0 while t goes from 0 to 1, so a loop made of it has no seam. art.wave(t * 2) does it twice.
function art.wave(t) return art.sin((t % 1) * 360) end

function art.clamp(x, low, high) return x < low and low or x > high and high or x end
function art.mix(a, b, part) return a + (b - a) * part end
-- 0 until t is `from`, 1 after `to`.
function art.part(t, from, to) return art.clamp((t - from) / (to - from), 0, 1) end

-- How something begins and ends. A blow is `into`, what comes to rest is `out`, a breath is `both`. `back` goes a little too far first.
art.ease = {
  into = function(t) return t * t * t end,
  out = function(t) return 1 - (1 - t) * (1 - t) * (1 - t) end,
  both = function(t) return t * t * (3 - 2 * t) end,
  back = function(t) return 1 + 2.7 * (t - 1) ^ 3 + 1.7 * (t - 1) ^ 2 end,
  hold = function(t) return t < 1 and 0 or 1 end,
}

local function between(a, b, part)
  if type(a) ~= "table" then return a + (b - a) * part end
  local new = {}
  for name, value in pairs(a) do
    if b[name] == nil then error("the poses of art.keys need the same names: one has no " .. tostring(name), 4) end
    new[name] = between(value, b[name], part)
  end
  return new
end
-- art.keys(t, { { 0, pose }, { 0.2, pose, "into" }, { 1, pose } }): numbers, or tables of numbers with the same names, such as the
-- angles of all limbs. The word says how it gets to that key, "both" when there is none.
function art.keys(t, keys)
  if t <= keys[1][1] then return keys[1][2] end
  for i = 2, #keys do
    local a, b = keys[i - 1], keys[i]
    if t < b[1] then
      local ease = art.ease[b[3] or "both"] or error("there is no ease " .. tostring(b[3]) .. ". There are into, out, both, back and hold", 2)
      return between(a[2], b[2], ease((t - a[1]) / (b[1] - a[1])))
    end
  end
  return keys[#keys][2]
end

-- Many small things that fly apart, for sparks, dust and splinters. Where each is follows from t alone.
--   art.sparks(t, { count = 12, seed = 1, x = 0, y = 0, turn = -90, spread = 60, far = { 10, 24 }, fall = 12, start = { 0, 0.2 }, last = { 0.4, 0.8 } },
--     function(s) p:dot(s.x, s.y, "fire3") end)
-- turn: which way, 0 right, -90 up; spread: how far they may miss it to each side; far: pixels; fall: how much gravity pulls them down;
-- start, last: when each begins and how long it lasts, as parts of t. s has x, y, before_x and before_y a moment ago, age from 0 to 1 and n.
function art.sparks(t, o, each)
  local seed = o.seed or 1
  local function any(range, n, usual)
    range = range or usual
    if type(range) == "number" then return range end
    return art.mix(range[1], range[2], art.chance(n, seed))
  end
  for n = 1, o.count or 8 do
    local start, last = any(o.start, n * 7 + 1, 0), any(o.last, n * 7 + 2, 1)
    local age = (t - start) / last
    if age >= 0 and age < 1 then
      local turn = (o.turn or -90) + (art.chance(n * 7 + 3, seed) * 2 - 1) * (o.spread or 180)
      local far, fall = any(o.far, n * 7 + 4, 16), any(o.fall, n * 7 + 5, 0)
      local function at(a)
        local way = far * art.ease.out(a)
        return (o.x or 0) + art.cos(turn) * way, (o.y or 0) + art.sin(turn) * way + fall * a * a
      end
      local s = { n = n, age = age }
      s.x, s.y = at(age)
      s.before_x, s.before_y = at(math.max(age - 0.08, 0))
      each(s)
    end
  end
end
