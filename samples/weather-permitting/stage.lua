-- The stage is 480 x 270 pixels of the pictures, with more sky above it. A camera looks at it: x and y are the point in the middle, near is how close it is.
local M = require "motion"
local floor = math.floor

-- keys: { tick, x, y, near }. Between two of them the camera starts and stops softly.
local function follow(keys, t)
  local a, b = keys[1], keys[1]
  for i = 1, #keys do
    if keys[i][1] <= t then a, b = keys[i], keys[i + 1] or keys[i] end
  end
  local p = a == b and 0 or M.soft(M.part(t, a[1], b[1]))
  return { x = M.mix(a[2], b[2], p), y = M.mix(a[3], b[3], p), near = 1 / M.mix(1 / a[4], 1 / b[4], p), shake_x = 0, shake_y = 0 }
end

-- What draws through this camera.
local function through(camera)
  local k = 4 * camera.near
  local left, top = 960 - camera.x * k + camera.shake_x, 540 - camera.y * k + camera.shake_y
  local S = { top = camera.y - 135 / camera.near }

  -- Both edges are rounded, not the size, so what touches on the stage touches in the picture.
  local function box(x, y, w, h)
    local x0, y0 = floor(x * k + left + 0.5), floor(y * k + top + 0.5)
    local x1, y1 = floor((x + w) * k + left + 0.5), floor((y + h) * k + top + 0.5)
    if x1 <= 0 or y1 <= 0 or x0 >= 1920 or y0 >= 1080 or x1 <= x0 or y1 <= y0 then return end
    return x0, y0, x1 - x0, y1 - y0
  end

  function S.image(name, x, y, w, h, options)
    local bx, by, bw, bh = box(x, y, w, h)
    if bx then qge.draw_image(name, bx, by, bw, bh, options) end
  end

  function S.rect(x, y, w, h, color)
    local bx, by, bw, bh = box(x, y, w, h)
    if bx then qge.draw_rect(bx, by, bw, bh, color) end
  end

  return S
end

local function from_canvas(camera, x, y)
  local k = 4 * camera.near
  return (x - 960) / k + camera.x, (y - 540) / k + camera.y
end

return { follow = follow, through = through, from_canvas = from_canvas }
