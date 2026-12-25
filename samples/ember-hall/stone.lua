-- What the halls are built of. Nothing here has rules: a kind says what each of these looks like and whether it is in the way, so
-- that a scene needs four lines for a wall, and a new look is one change here. The models are made by make/hall.py.
local function wall(more)
  local kind = { model = "box", tint = "#303a4c", shape = "box", solid = true, fixed = true }
  for name, value in pairs(more or {}) do kind[name] = value end
  return kind
end

-- One of several models, always the same one for the same thing.
local function one_of(...)
  local models = { ... }
  return function(me) me.model = models[me.id % #models + 1] end
end

local function piece(me, model, x, z, turn, scale)
  qge.spawn("", x, z, { y = me.y, model = model, turn = turn, scale = scale, tint = me.tint, fixed = true })
end

-- A wall in a scene is one box, however long. Here it becomes pieces of about two metres, and a buttress at each end.
local function build(me)
  local along_x = me.sx >= me.sz
  local long, deep = along_x and me.sx or me.sz, along_x and me.sz or me.sx
  local low, turn = me.sy < 1, along_x and 0 or 90
  local n = math.max(1, math.floor(long / 2 + 0.5))
  for i = 1, n do
    local at = (i - 0.5) / n * long - long / 2
    local model = low and "sill" or ({ "wall_a", "wall_b", "wall_a", "wall_broken", "wall_b" })[(i * 3 + me.id) % 5 + 1]
    piece(me, model, me.x + (along_x and at or 0), me.z + (along_x and 0 or at), turn, { long / n / 2, low and me.sy or me.sy / 3, deep })
  end
  for side = -1, 1, 2 do
    local at = side * (long / 2 - 0.5)
    if not low and long > 6 then
      piece(me, "corner", me.x + (along_x and at or 0), me.z + (along_x and 0 or at), turn, { 1, me.sy / 3, 1 })
    end
  end
  me.model = ""                                            -- the box itself is only in the way from now on
end

local function pillar(me)
  if me.sy < 1.8 then
    me.model = "pillar_broken"
  else
    qge.spawn("", me.x, me.z, { y = me.sy, model = "torch", turn = me.id * 40 % 360, tint = "#8a94a6", fixed = true })
  end
  me.turn = me.id * 77 % 360
end

-- The edge of a pit. Its model lies along x.
local function edge(me)
  if me.sz > me.sx then me.turn, me.sx, me.sz = 90, me.sz, me.sx end
end

-- `fixed` also says that a thing is no figure: figures get a line of light around them, and stones must not.
return {
  wall = wall { on_spawn = build },
  pillar = wall { model = "pillar", tint = "#4a5464", shape = "circle", radius = 0.45, on_spawn = pillar },
  bench = wall { model = "bench", tint = "#3b4658", low = true },                    -- one sees and shoots over it
  pit = wall { tint = "#040509", low = true, shadow = false },                       -- a hole. A dash goes over it
  edge = { model = "kerb", tint = "#59657a", shape = "none", fixed = true, shadow = false, on_spawn = edge },
  plate = { model = "plate_a", tint = "#424c5b", shape = "none", fixed = true, shadow = false, on_spawn = one_of("plate_a", "plate_b", "plate_a", "plate_c", "plate_a") },
  foot = { model = "foot", tint = "#3c4553", shape = "none", fixed = true },
  rubble = { model = "rubble_a", tint = "#465060", shape = "none", fixed = true, on_spawn = one_of("rubble_a", "rubble_b", "rubble_c") },
  banner = { model = "banner_a", tint = "#2c3c5c", shape = "none", fixed = true, on_spawn = one_of("banner_a", "banner_b") },
}
