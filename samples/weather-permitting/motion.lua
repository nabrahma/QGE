-- How things move. Everything here is a number that comes from another one: how far along something is, from 0 to 1.
local M = {}
local max = math.max

function M.part(t, from, to)
  if t <= from then return 0 end
  if t >= to then return 1 end
  return (t - from) / (to - from)
end

function M.soft(p) return p * p * p * (p * (p * 6 - 15) + 10) end          -- begins and ends at rest
function M.out(p) local q = 1 - p; return 1 - q * q * q end                           -- arrives gently
function M.into(p) return p * p * p end                                   -- falls
function M.mix(a, b, p) return a + (b - a) * p end

-- Goes a little too far and comes back, as something heavy does that is stopped.
function M.back(p, much)
  much = much or 1.2
  local q = p - 1
  return 1 + (much + 1) * q * q * q + much * q * q
end

-- From 1 down to 0 in about five times `quiet` ticks, quickly at first.
function M.fade(since, quiet)
  if since < 0 then return 0 end
  local p = max(0, 1 - since / (quiet * 5))
  return p * p * p * p
end

-- A wave: 1 is once around.
function M.wave(p) return qge.sin(p * 360) end

-- Swings around 0 and grows quiet. since: ticks after the blow, every: ticks for once to and fro.
function M.ring(since, every, quiet)
  if since < 0 then return 0 end
  return M.fade(since, quiet) * M.wave(since / every)
end

-- One of many numbers between 0 and 1, the same for the same i.
function M.chance(i, other)
  local v = i * 374761393 + (other or 0) * 668265263
  v = (v ~ v >> 13) * 1274126177
  return (v ~ v >> 16) % 65536 / 65536
end

return M
