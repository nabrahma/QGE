-- The map of a world of rooms (see rooms.lua): it draws itself from the land of the scenes, so it is always right. `qge add map` put this
-- file here, and it is yours: how it looks stands in STYLE.
--
--   local map = require "map"
--   local MAP = map(WORLD)                                                      -- the WORLD of rooms.lua
--   on_draw     MAP.draw(state.world, qge.find "Hero", { marks = MARKS })       -- over the whole picture, or { x = 1500, y = 40, wide = 380, high = 240, metre = 5 }
--                 MARKS = { bench = 0xFFD080FF, door = 0x80C0FFFF }             -- the kinds that show on it once their room was seen, and their colours. What was taken shows no more
--   also        known = { nave = true }                                         -- only these rooms are drawn: a map that is bought, or written at a bench. Else all that were seen
--               scroll_x, scroll_z                                              -- metres away from the hero, to look around
local STYLE = {
  back = 0x080B12E8, room = 0x5F7690FF, here = 0xA9C4DEFF, hero = 0xFFFFFFFF, line = 2,
  metre = 10,                                               -- units of the canvas for each metre
  mark = 14,                                                -- how large a mark is
}

return function(world)
  local all = {}

  function all.draw(t, hero, options)
    local o = options or {}
    local left, top, right, bottom = qge.view()
    local x, y, wide, high, metre = o.x or left, o.y or top, o.wide or right - left, o.high or bottom - top, o.metre or STYLE.metre
    local known = o.known or t.seen
    local home = world.scene(t.room)
    local mid_x = (hero and hero.x or home.x + home.wide / 2) + (o.scroll_x or 0)
    local mid_z = (hero and hero.z or home.z + home.high / 2) + (o.scroll_z or 0)
    qge.draw_rect(x, y, wide, high, STYLE.back)

    -- From metres to the canvas. A box that reaches out of the map is cut at its edge.
    local function to_x(v) return math.floor(x + wide / 2 + (v - mid_x) * metre) end
    local function to_y(v) return math.floor(y + high / 2 - (v - mid_z) * metre) end
    local function box(x0, y0, x1, y1, color)
      x0, x1, y0, y1 = math.max(x0, x), math.min(x1, x + wide), math.max(y0, y), math.min(y1, y + high)
      if x1 > x0 and y1 > y0 then qge.draw_rect(x0, y0, x1 - x0 + 1, y1 - y0 + 1, color) end      -- + 1: no line between two boxes
    end

    for _, name in ipairs(world.names) do
      if known[name] then
        local color = name == t.room and STYLE.here or STYLE.room
        for _, b in ipairs(world.scene(name).open) do box(to_x(b.x), to_y(b.z + b.high), to_x(b.x + b.wide), to_y(b.z), color) end
      end
    end
    for _, name in ipairs(world.names) do
      if known[name] and o.marks then
        for _, thing in ipairs(world.scene(name).things) do
          local color = o.marks[thing.kind]
          if color and not t.taken[name .. ":" .. thing.id] then
            local mx, my, half = to_x(thing.x), to_y(thing.z + 0.5), STYLE.mark // 2
            box(mx - half - STYLE.line, my - half - STYLE.line, mx + half + STYLE.line, my + half + STYLE.line, 0x000000FF)
            box(mx - half, my - half, mx + half, my + half, color)
          end
        end
      end
    end
    if hero then
      local mx, my, half = to_x(hero.x), to_y(hero.z + hero.height / 2), math.max(4, metre * 2 // 3)
      box(mx - half - 3, my - half - 3, mx + half + 3, my + half + 3, 0x000000FF)
      box(mx - half, my - half, mx + half, my + half, STYLE.hero)
    end
  end

  return all
end
