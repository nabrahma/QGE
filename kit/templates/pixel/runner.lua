-- How somebody runs and jumps in a room that is seen from the side (`side = yes` in its scene). `qge add runner` put this file here, and it is
-- yours. The numbers of STYLE decide how the game feels: change them while it runs.
--
--   local runner = require "runner"
--   local RUN = runner { speed = 8, jump = 3.4 }                               -- what is left out is as in STYLE
--   Hero.on_tick    local did = RUN.tick(me, input, { dash = state.can_dash, wall = true, double = false })     -- what he can do by now
--                   if did.jumped then qge.play "jump" end                      -- also: landed (how fast, in metres a second), dashed, doubled, kicked
--                   (off a wall), dropped, turned. Each is only there in the tick in which it happens
--   to look at      me.doing_now = "stand", "run", "rise", "fall", "slide" (down a wall) or "dash"; me.facing = 1 or -1
--   others          RUN.push(me, vx, vz, ticks)     thrown back: for so many ticks he cannot steer
--                   RUN.bounce(me, height)          up again, as from a foe he struck below him. He may dash and jump twice anew
--                   RUN.stop(me)                    at a bench, in a talk: call it in place of RUN.tick
-- The kind needs solid = true and a body: shape = "box", size = { 0.6, 0.6, 1.4 }. It gets a few fields: see FIELDS.
--
-- What makes it kind to the player, and nobody notices: he can still jump a moment after the edge (coyote), a press that came too early
-- counts (early), a short press is a small jump (cut), at the top he hangs for a moment (top), a wall needs not be touched exactly.
-- Maddy Thorson has written them down in "Celeste & Forgiveness"; sliding around the corner of a ceiling is done by QGE itself.
local STYLE = {
  speed = 7.5, start = 5, halt = 4,                       -- metres a second, and how many ticks to full speed and back to none
  air = 7,                                                -- the same in the air, for both
  jump = 3.3, double = 2.8,                               -- metres: how high
  cut = 0.45,                                             -- what is left of the way up when the key is let go
  top = 3, hang = 0.55,                                   -- slower than so many metres a second he weighs only so much, as long as the key is held
  coyote = 6, early = 7,                                  -- ticks
  slide = 3.2, hold = 6,                                  -- metres a second down a wall; ticks he still counts as being at the wall when he has left it
  kick = 7.5, kick_ticks = 9, kick_jump = 2.9,            -- away from a wall: how fast, how long he cannot steer back, how high
  dash = 11, dash_speed = 17, dash_rest = 18,             -- ticks, metres a second, ticks until the next one
}

local FIELDS = {
  facing = 1, doing_now = "stand", run_x = 0, was_down = false, was_vz = 0, since_ground = 99, since_jump = 99, since_wall = 99, wall_side = 0,
  carried = 0, flung = false, no_steer = 0, dashing = 0, dash_wait = 0, dashes = 1, doubles = 1, rising = false, dash_early = 99,
}

return function(style)
  local S, all = {}, {}
  for name, value in pairs(STYLE) do S[name] = value end
  for name, value in pairs(style or {}) do S[name] = value end

  -- The speed that reaches this height. The gravity of the room decides.
  local function speed_for(height) return qge.sqrt(2 * qge.room().gravity * height) end

  local function fields(me)
    if me.carried then return end                          -- also one that a save of an older runner.lua made without it
    if me.facing then
      me.carried, me.flung = 0, false
      return
    end
    for name, value in pairs(FIELDS) do me[name] = value end
  end

  local function leap(me, height)
    me.vz, me.rising, me.since_jump, me.since_ground = speed_for(height), true, 99, 99
  end

  function all.push(me, vx, vz, ticks)
    fields(me)
    me.vx, me.vz, me.no_steer, me.dashing, me.rising, me.falls, me.carried = vx, vz, ticks or 10, 0, false, 1, 0
  end

  function all.bounce(me, height)
    fields(me)
    leap(me, height or S.double)
    me.rising, me.dashes, me.doubles, me.dashing, me.falls = false, 1, 1, 0, 1
  end

  function all.stop(me)
    fields(me)
    me.vx, me.dashing, me.falls, me.doing_now, me.since_jump = 0, 0, 1, "stand", 99
  end

  function all.tick(me, input, can)
    fields(me)
    can = can or {}
    local did, ground, was_vz = {}, me.on_ground, me.was_vz
    me.since_ground = ground and 0 or me.since_ground + 1
    me.since_jump = input:pressed("jump") and 0 or me.since_jump + 1
    me.dash_early = input:pressed("dash") and 0 or me.dash_early + 1
    me.since_wall = me.since_wall + 1
    me.no_steer, me.dash_wait = math.max(0, me.no_steer - 1), math.max(0, me.dash_wait - 1)
    if ground then
      if not me.was_down then did.landed = -was_vz end
      me.dashes, me.doubles, me.rising = 1, 1, false
    end

    -- ---- off a lift that goes sideways he keeps its speed, until he lands, touches a wall or dashes ----
    local under = me.stands_on
    if ground then
      me.carried, me.flung = under and under.vx or 0, false
    elseif me.on_wall ~= 0 or me.dashing > 0 then
      me.carried = 0
    elseif me.was_down and not me.flung then               -- he walked off its edge
      me.vx = me.vx + me.carried
    end
    me.was_down = ground

    -- ---- where he wants to go ----
    local want = input.move_x
    if math.abs(want) < 0.3 then want = 0 end
    if want ~= 0 and me.no_steer == 0 and me.dashing == 0 then
      local side = want > 0 and 1 or -1
      did.turned = side ~= me.facing or nil
      me.facing = side
    end

    -- ---- walls ----
    local wall = can.wall and not ground and me.on_wall or 0
    if wall ~= 0 then me.since_wall, me.wall_side = 0, wall end
    local slides = wall ~= 0 and want * wall > 0 and me.vz < 0 and me.dashing == 0
    if slides then me.dashes, me.doubles, me.facing = 1, 1, wall end

    -- ---- the dash goes level, and nothing pulls him down ----
    if can.dash and me.dash_early <= S.early and me.dash_wait == 0 and me.dashing == 0 and me.dashes > 0 and me.no_steer == 0 then
      if slides then me.facing = -wall end
      me.dashing, me.dash_early, me.dashes, me.dash_wait, did.dashed = S.dash, 99, 0, S.dash + S.dash_rest, true
    end
    if me.dashing > 0 then
      me.dashing = me.dashing - 1
      me.vx, me.vz, me.falls, me.doing_now = me.facing * S.dash_speed, 0, 0, "dash"
      if me.dashing == 0 then me.vx, me.falls = me.facing * S.speed, 1 end
      me.was_vz, me.run_x = 0, me.vx
      if me.since_jump > 0 or not (ground or me.since_ground <= S.coyote) then return did end
      me.dashing, me.falls = 0, 1                          -- a jump ends it and keeps its speed
    end

    -- ---- running ----
    if me.no_steer == 0 then
      local step = S.speed / (ground and (want == 0 and S.halt or S.start) or S.air)
      local to = want * S.speed + (ground and 0 or me.carried)
      me.vx = me.vx < to and math.min(to, me.vx + step) or math.max(to, me.vx - step)
    end

    -- ---- jumping ----
    if me.since_jump <= S.early then
      if ground and input.move_z < -0.5 and (qge.land(me.x, me.z - 0.1) == "low") then
        me:drop()
        me.since_jump, me.since_ground, did.dropped = 99, 99, true
      elseif me.since_ground <= S.coyote then
        if ground then me.vx, me.flung = me.vx + me.carried, true end
        leap(me, S.jump)
        if under and under.vz > 0 then me.vz = me.vz + under.vz end      -- what moves up gives him more
        did.jumped = true
      elseif can.wall and me.since_wall <= S.hold then
        me.carried = 0
        leap(me, S.kick_jump)
        me.facing = -me.wall_side
        me.vx, me.no_steer, me.since_wall, did.kicked = -me.wall_side * S.kick, S.kick_ticks, 99, true
      elseif can.double and me.doubles > 0 then
        leap(me, S.double)
        me.doubles, did.doubled = 0, true
      end
    end
    if me.rising and me.vz > 0 and not input:down("jump") then me.vz, me.rising = me.vz * S.cut, false end
    if me.vz <= 0 then me.rising = false end
    me.falls = not ground and input:down("jump") and math.abs(me.vz) < S.top and S.hang or 1
    if slides and me.vz < -S.slide then me.vz, me.falls = -S.slide, 0 end

    me.was_vz = me.vz
    if slides then me.doing_now = "slide"
    elseif ground and me.vz <= 0 then me.doing_now = math.abs(me.vx) > 0.5 and "run" or "stand"
    else me.doing_now = me.vz > 0 and "rise" or "fall" end
    return did
  end

  return all
end
