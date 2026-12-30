-- What `qge api <name>` shows below "Example:". A test runs every one of them, so they are true.
local examples = {}

-- The desk.
function examples.Doc()
  return {
    letter = {
      w = 620, h = 420, color = "#e8e4d4",
      items = {                                           -- what comes later lies over what comes earlier
        { box = "#7a2e2e", x = 0, y = 0, w = 620, h = 16 },
        { text = "LETTER TO THE EDITOR", x = 40, y = 40, size = 30, width = 540, align = "middle" },
        { field = "from", x = 40, y = 110, size = 26, width = 540, font = "typed", underline = true },
        { text = "print it", x = 60, y = 330, size = 26 },
        { region = "answer", value = 1, x = 40, y = 310, w = 200, h = 70 },
      },
    },
  }
end

function examples.DocPage()
  return {                                                -- a booklet: pages = { cover, inside }
    color = "#7a2e2e",
    items = { { text = "PASSPORT", x = 150, y = 180, size = 34, color = "#e8d9a8", align = "middle" } },
  }
end

function examples.DocPicture()
  return { picture = "", name = "photo", x = 20, y = 20, w = 100, h = 120, corner = 4 }      -- empty until qge.set_picture
end

function examples.StampKind()
  return {                                                -- game.stamps
    approved = { text = "APPROVED", color = 0x226E42EB, frame = "double" },   -- key 1
    denied = { text = "DENIED", color = 0xB02620EB },                         -- key 2
  }
end

function examples.Achievement()
  return {                                                -- game.achievements
    { id = "FIRST_FIRE", name = "First fire", says = "Light the great lamp" },
    { id = "WAY_DOWN", name = "The way down", says = "Find the stairs behind the altar", hidden = true },
  }
end

function examples.Desk()
  return {                                                -- game.desk
    color = 0x3A2A1EFF, mat = 0x4A3524FF,
    areas = { { name = "counter", x = 0, y = 0, w = 1920, h = 300, small = 0.5 } },          -- half as large up there
  }
end

function examples.DeskArea()
  return { name = "tray", x = 1500, y = 700, w = 380, h = 340 }                              -- only a name for drop.area
end

function examples.add_paper(state)
  state.letter = qge.add_paper("letter", 960, -300)       -- above the desk, where nobody sees it
end

function examples.slide_paper(state)
  qge.slide_paper(state.letter, 960, 540, 30)             -- half a second
end

function examples.set_text(state)
  qge.set_text(state.letter, "from", "Ada Finch, Mill Lane")
end

function examples.set_page(state)
  if state.wait == 20 then qge.set_page(state.passport, 2) end    -- open it
end

function examples.set_picture(state)
  if state.wait == 20 then qge.set_picture(state.passport, "photo", "zoe") end   -- assets/images/zoe.png
end

function examples.remove_paper(state)
  if state.letter then
    qge.remove_paper(state.letter)
    state.letter = nil                                    -- its id is never used again
  end
end

function examples.hold(state)
  if state.wait == 1 then qge.hold(nil) end               -- no stamping before the letter has arrived
  if state.wait == 4 then qge.hold "approved" end
end

function examples.close_lens(state)
  if state.wait < 4 then qge.close_lens() end             -- as long as the letter is on its way the space bar does nothing
end

function examples.clear_stamps(state)
  if state.wait == 60 then qge.clear_stamps(state.letter) end   -- clean again
end

function examples.paper(state)
  local letter = state.letter and qge.paper(state.letter)
  if letter and not letter.held and letter.y < 0 then qge.log "the letter is not here yet" end
end

function examples.papers()
  for _, id in ipairs(qge.papers "letter") do qge.log("letter " .. id .. " lies there") end
end

function examples.raise(state)
  if state.wait == 30 then qge.raise(state.letter) end
end

function examples.lock(state)
  qge.lock(state.letter)                                  -- nobody takes it away
  if state.wait >= 32 then qge.lock(state.letter, false) end
end

function examples.random(state)
  local names = { "Ada", "Tom", "Ilse" }
  state.name = names[qge.random(#names)]
end

function examples.play(state)
  if state.wait == 0 then qge.play("ring", { volume = 0.5, vary = 0.2 }) end   -- a little different each time
end

function examples.music(state)
  if state.wait == 5 then qge.music("ring", { fade = 60, volume = 0.4 }) end   -- over and over, until the next qge.music
  if state.wait == 60 then qge.music(nil, { fade = 90 }) end
end

function examples.achieve(state)
  if state.score >= 1 then qge.achieve("FIRST_FIRE") end      -- every time that it is true: it counts once
end

function examples.log(state)
  qge.log("score " .. state.score .. ", wait " .. state.wait)
end

function examples.draw_text(state)
  qge.draw_text("Score " .. state.score, 60, 50, 40, 0xE2D8C2FF)
  qge.draw_text("You fell", 960, 470, 60, 0xFFFFFFFF, "middle")
  qge.draw_text("A long story breaks where it must, so that no line is wider than 700.", 60, 120, 32, nil, "left", 700)
end

function examples.text_size(state)
  local story = "The door is locked. Somebody whispers behind it."
  local w, h = qge.text_size(story, 32, 400)
  qge.draw_rect(100 - 20, 300 - 20, w + 40, h + 40, 0x15120EF0)     -- a box around it, however long it is
  qge.draw_text(story, 100, 300, 32, 0xE2D8C2FF, "left", 400)
end

-- The whole picture turns dark, on every screen.
function examples.view()
  local left, top, right, bottom = qge.view()
  qge.draw_rect(left, top, right - left, bottom - top, 0x10101080)
end

function examples.draw_rect(state)
  qge.draw_rect(600, 400, 720, 280, 0x15120EF0)           -- dark, a little see-through; text after it is on top
end

function examples.draw_image(state)
  qge.draw_image("window", 760, 40, 400)                                         -- as high as its shape wants
  qge.draw_image("face", 860, 90, 200, 240, { frame = state.wait // 20 % 2 })    -- face@2x1.png holds two pictures: it blinks
end

function examples.Input(state, input)
  local over = input.x >= 600 and input.x < 900 and input.y >= 400 and input.y < 480
  if over and input.pressed then state.score = state.score + 1 end
end

function examples.Stamp(state, stamp)
  if stamp.doc == "letter" and stamp.region == "answer" and stamp.art == "approved" then
    state.score = state.score + stamp.value
  end
end

function examples.Click(state, click)
  if not click.paper then
    if click.y < 300 then state.name = "somebody at the window" end                          -- the empty desk
  elseif click.region == "answer" then
    state.name = "clicked answer " .. click.value
  end
end

function examples.Drop(state, drop)
  if drop.area == "counter" and drop.doc == "letter" then state.given = drop.paper end       -- given back
end

-- A room, and the things in it. `me` is the thing whose on_tick this is.
function examples.Kind()
  -- things/imp.lua; in main.lua: game.kinds = { imp = require "things/imp" }
  local Imp = { model = "cone", tint = "#b03a2e", radius = 0.3, solid = true, team = 2, speed = 2 }

  function Imp.on_spawn(me, state)
    me.hp = me.hp or 25                                   -- what the scene or qge.spawn gave stays
  end

  function Imp.hurt(me, amount, state)                    -- a function of its own: other:hurt(12, state)
    me.hp = me.hp - amount
    me.flash_ticks = 6
    if me.hp <= 0 then state.score = state.score + 1 me:remove() end
  end

  function Imp.on_tick(me, state, input)
    local hero = qge.nearest("hero", me)
    if not hero then return end
    local dx, dy = me:way_to(hero)
    if dx then me:move(dx * me.speed / 60, dy * me.speed / 60) end
  end

  function Imp.on_touch(me, other, state)
    if other.kind == "hero" then other.hp = other.hp - 5 end
  end
  return Imp
end

function examples.Game(hero, imp)
  -- main.lua; there it is hero = require "things/hero", imp = require "things/imp"
  local game = { kinds = { hero = hero, imp = imp }, scene = "arena" }        -- opens scenes/arena.scene

  function game.new_state() return { score = 0, wait = 0 } end
  function game.on_start(state) qge.spawn("imp", 4, 0) end
  function game.on_draw(state) qge.draw_text("Score " .. state.score, 60, 50, 40) end
  return game
end

function examples.Thing(me)
  me.x, me.z = me.x + 0.01, 0.5                           -- metres; this goes through walls, me:move does not
  me.vx, me.drag = 6, 5                                   -- a push that dies out
  me.tint, me.glow = 0xFF8040FF, 2
  me.mark, me.mark_radius = "ring", 1.5                   -- a sign on the ground that goes where it goes
  me.hunger = 100                                         -- a name that is no property is a field of your own, and is saved
end

function examples.Room()
  local room = qge.room()
  room.sun_r, room.sun_g, room.sun_b = 0.1, 0.1, 0.3      -- night
  room.camera_distance = 14
end

function examples.spawn(me)
  local dx, dy = qge.direction(me.turn)
  qge.spawn("imp", me.x + dx, me.y + dy, { hp = 10, vx = dx * 18, vy = dy * 18 })
  qge.spawn("", me.x, me.y, { turn = me.turn, mark = "arc", mark_radius = 2, fade_ticks = 8 })          -- only to look at, and gone in 8 ticks
end

function examples.load_scene(me, state)
  if state.score >= 10 then qge.load_scene "cellar" end   -- scenes/cellar.scene
end

function examples.things()
  for _, imp in ipairs(qge.things "imp") do imp.flash_ticks = 10 end
end

function examples.nearest(me)
  local imp = qge.nearest("imp", me, 5)
  if imp then me:look_at(imp) end
end

function examples.hit(me, state)
  for _, other in ipairs(qge.hit(me, { distance = 2.2, width = 130 })) do
    if other.hurt then other:hurt(12, state) end
  end
end

function examples.ray(me, state)
  local dx, dy = qge.direction(me.turn)
  local thing, distance = qge.ray(me.x, me.y, me.x + dx * 10, me.y + dy * 10, { except = me })
  if thing and distance < 3 and thing.hurt then thing:hurt(1, state) end
end

function examples.find()
  local door = qge.find "door"
  if door then door:remove() end
end

function examples.room()
  qge.room().sun_height = 20
end

function examples.follow(me)
  qge.follow(me)
end

function examples.shake(me)
  qge.shake(0.1, 10)
  qge.shake(0.2, 16, me.turn)
end

function examples.freeze()
  qge.freeze(4)
end

function examples.slow()
  if #qge.things("imp") == 0 then qge.slow(0.25, 40) end
end

function examples.flash()
  qge.flash(0xFF000060, 12)
end

function examples.sparks(me)
  qge.sparks { at = me, turn = me.turn, width = 90, count = 20, color = 0xFF6040FF }
end

-- A bar over the head of every imp. Called from on_draw.
function examples.to_screen()
  for _, imp in ipairs(qge.things("imp")) do
    local x, y, seen = qge.to_screen(imp, 1.2)
    if seen then
      qge.draw_rect(x - 30, y, 60, 6, 0x201818C0)
      qge.draw_rect(x - 30, y, 60 * imp.hp // 25, 6, 0xD04030FF)
    end
  end
end

-- The key of an action in a hint. Called from on_draw.
function examples.key()
  qge.draw_text(qge.key("use") .. ": open the door", 960, 1000, 36, 0xFFFFFFFF, "middle")
end

function examples.sin(me, state)
  me.z = 0.5 + qge.sin(state.wait * 6) * 0.2              -- up and down once a second
end

function examples.cos(me, state)
  me.x, me.y = qge.cos(state.wait) * 3, qge.sin(state.wait) * 3
end

function examples.turn_to(me)
  me.turn = qge.turn_to(0 - me.x, 0 - me.y)               -- looks at the middle of the room
end

function examples.direction(me)
  local dx, dy = qge.direction(me.turn)
  me:move(dx * 4 / 60, dy * 4 / 60)                       -- straight on, 4 metres per second
end

function examples.sqrt(me)
  me.speed_now = qge.sqrt(me.vx * me.vx + me.vy * me.vy)
end

function examples.input_pressed(me, state, input)
  if input:pressed("dash") then me.dash = 9 end
end

function examples.input_down(me, state, input)
  me.guard = input:down("special")
end

function examples.input_steer(me, state, input)
  local x, y, gamepad = input:steer()
  if y > 0.5 and not state.pushed then state.line = state.line + 1 end      -- one line further down, once for each push
  state.pushed = math.abs(y) > 0.5
end

function examples.input_wheel(me, state, input)
  state.first = math.max(0, (state.first or 0) - input:wheel())               -- of a long list: up shows what came before
end

function examples.input_released(me, state, input)
  if input:released("special") then me.guard = false end
end

function examples.me_move(me, state, input)
  me:move(input.move_x * 4 / 60, input.move_y * 4 / 60)   -- 4 metres per second
end

function examples.me_way_to(me)
  local imp = qge.nearest("imp", me)
  if not imp then return end
  local dx, dy = me:way_to(imp)
  if dx then me:move(dx * 2 / 60, dy * 2 / 60) end        -- no way: dx is nil
end

function examples.me_look_at(me, state, input)
  me:look_at(input.aim_x, input.aim_y)
end

function examples.me_distance(me)
  local imp = qge.nearest("imp", me)
  me.afraid = imp ~= nil and me:distance(imp) < 2
end

function examples.me_sees(me)
  local imp = qge.nearest("imp", me)
  if imp and imp:sees(me) then imp:look_at(me) end
end

function examples.me_play(me)
  me:play(me.vx == 0 and me.vy == 0 and "idle" or "run")  -- names of clips in its model
end

function examples.me_clip_done(me)
  if me.clip == "attack" and me:clip_done() then me:play "idle" end
end

function examples.me_clip_at(me)
  if me.clip == "run" and me:clip_at(0.2) then qge.play "ring" end      -- a foot comes down
end

function examples.me_clip_stop(me, state, input)
  if input:pressed("attack") then me:play("throw", { from = "spine" }) end        -- the legs run on
  if input:pressed("dash") then me:clip_stop("spine") end
end

function examples.me_clip_mix(me)
  if me.clip == "run" then me:clip_mix("limp", 1 - math.min(1, (me.hp or 100) / 100)) end
end

function examples.me_aim_joint(me)
  local imp = qge.nearest("imp", me)
  if imp then me:aim_joint("head", imp) else me:aim_joint("head") end
end

function examples.me_remove(me)
  me.left = (me.left or 90) - 1
  if me.left == 0 then me:remove() end
end

function examples.me_hang_on(me)
  local sword = qge.find "sword"
  if sword then sword:hang_on(me, "hand") end
end

-- Rooms that are seen from the side.
function examples.land(me)
  if qge.land(me.x, me.z - 0.5) == "low" then qge.log "he stands on a platform" end
end

function examples.set_land(me)
  if me.hp and me.hp < 50 then qge.set_land(me.x - 1, me.z - 1, nil, 3, 1) end      -- the floor breaks under him
end

function examples.scene()
  local cellar = qge.scene "cellar"                           -- before anybody was there
  for _, thing in ipairs(cellar.things) do
    if thing.kind == "door" then qge.log("a door leads to " .. (thing.to or "nowhere")) end
  end
end

function examples.me_drop(me, state, input)
  if input.move_y and input.move_y < -0.5 and input:pressed("jump") then me:drop() end
end

return examples
