---@meta
-- The QGE script API, v0.2. This file is the contract: the engine must match it, and your editor reads it for autocomplete.
-- Time is in ticks, 60 per second.
-- On the desk, positions are whole canvas units on a 1920 x 1080 desk and angles are whole degrees.
-- In a room, positions are metres: x is right, y is away from the camera, z is up, as in Blender. A turn is in degrees: 0 looks
-- towards the camera, 90 to the right, 180 away. A game has a room when main.lua gives it `kinds` or a `scene`, see Game at the end.

---@class qge
qge = {}

---Puts a paper on the desk and returns its id. `doc` is a name from game.docs.
---@param doc string
---@param x integer centre
---@param y integer centre
---@param angle? integer degrees, default 0
---@return integer id
function qge.add_paper(doc, x, y, angle) end

---Moves a paper smoothly to a new place. The player cannot pick it up while it moves.
---@param id integer
---@param x integer
---@param y integer
---@param ticks integer
function qge.slide_paper(id, x, y, ticks) end

---Takes a paper off the desk, with every stamp on it.
---@param id integer
function qge.remove_paper(id) end

---Fills in a named text field on one paper.
---@param id integer
---@param field string
---@param text string at most 155 bytes
function qge.set_text(id, field, text) end

---Gives one paper another image in a [picture] that has a name: the photo in a passport. nil: the one in the document again.
---@param id integer
---@param name string the name of the picture on the document
---@param picture? string an image in assets/images, without the ending. "": nothing is there
function qge.set_picture(id, name, picture) end

---Turns a paper to another of its pages. Stamps stay on the page they were made on.
---@param id integer
---@param page integer from 1
function qge.set_page(id, page) end

---Puts one of game.stamps into the player's hand. nil: none, and until you hold one again the keys take none and the right button does nothing.
---@param stamp? string a name from game.stamps
function qge.hold(stamp) end

---Closes the lens, and it stays closed until the space bar goes down anew. Called in every tick it never opens: for a menu or a talk on
---a desk that takes the space bar for itself, as those of `qge add` do.
function qge.close_lens() end

---Takes every print of a stamp off a paper. All papers together have room for 256 prints. One more leaves no ink, though on_stamp hears of it, so clear a
---paper that lies there for the whole game and can be stamped again and again.
---@param id integer
function qge.clear_stamps(id) end

---One paper as it lies there now, or nil when it is gone. Here on_draw may ask, too.
---@param id integer
---@return Paper?
function qge.paper(id) end

---The ids of all papers of one kind, from the lowest to the highest. Without a name: of all papers. Here on_draw may ask, too.
---@param doc? string a name from game.docs
---@return integer[]
function qge.papers(doc) end

---Lays a paper on top of all others. The one that the player holds stays above it.
---@param id integer
function qge.raise(id) end

---The player cannot pick this paper up any more: a rule book that is screwed on. He can still click and stamp it, and qge.slide_paper still moves it.
---@param id integer
---@param on? boolean false: he can pick it up again
function qge.lock(id, on) end

---A random whole number from 1 to n. Always use this one: it is saved and replayed with the game.
---@param n integer
---@return integer
function qge.random(n) end

---Plays a sound once. The game never hears it, so nothing about it may matter to the rules.
---    qge.play("ring")
---    qge.play("hit", { vary = 0.3, x = me.x, y = me.y })
---@param sound string a file name in assets/sounds, without the ending
---@param options? table volume (0 to 1, 1), pitch (0.5 to 2, 1), vary (0 to 1, 0: how much of both is left to chance each time), x and y, or x and z in a side room (a place in the room: heard from its side of the picture, and softer when it is far away), echo (0 to 1: how much of it goes into the echo of the room, see `echo` of the room; 1 with a place, 0 without)
function qge.play(sound, options) end

---Lets a piece of music play over and over. The one before fades out. Nothing at all lets the music end.
---    qge.music("fight", { fade = 90 })
---    qge.music()
---When two pieces are equally long, the new one goes on at the same moment: so a calm and a wild version stay in step.
---Asking again for the piece that plays already changes only its volume. Which one plays is saved with the game.
---@param sound? string a file name in assets/sounds, without the ending
---@param options? table fade (ticks, 30), volume (0 to 1, 1)
function qge.music(sound, options) end

---The player has earned one of game.achievements. Say it whenever it is true: it counts once, and a new game keeps it.
---A finished game (`qge export`) shows it and lists all of them in its pause screen, and tells Steam when the library of Steam lies next to it. `qge play` prints it.
---@param id string of one of game.achievements
function qge.achieve(id) end

---Prints to the console. Never affects the game.
---@param text string
function qge.log(text) end

---Writes a text over the desk or the room. Only inside on_draw, or in on_draw_under, which draws below the papers. Colours are 0xRRGGBBAA. With "middle" the middle of every line is at x, with "right" its end. How wide a text is says qge.text_size.
---@param text string
---@param x integer
---@param y integer the top of the first line
---@param size integer 24 or more
---@param color? integer nil = white
---@param align? "left"|"middle"|"right" what of the text is at x: the left end if nothing is said
---@param width? integer a line that is longer breaks between two words. nil = only where the text has \n
---@param written? integer percent: how much of it is there already, for words that appear one after the other. No line moves while they do
function qge.draw_text(text, x, y, size, color, align, width, written) end

---How wide and how high qge.draw_text draws this text: for a box behind it, or for what comes below it. Only inside on_draw.
---@param text string
---@param size integer as in qge.draw_text
---@param width? integer as in qge.draw_text
---@return integer width of the longest line
---@return integer height of all lines together
function qge.text_size(text, size, width) end

---How far the picture goes. Only inside on_draw. It is 0, 0, 1920, 1080 on a screen of 16 to 9, and more to both sides on a wider one, or above and below on a higher one.
---For what has to reach the edge, such as a red frame, or stand in a corner. Words belong between 0 and 1920, where everybody sees them.
---@return integer left 0 or less
---@return integer top 0 or less
---@return integer right 1920 or more
---@return integer bottom 1080 or more
function qge.view() end

---Fills a rectangle. Only inside on_draw, or in on_draw_under, which draws below the papers.
---@param x integer
---@param y integer
---@param w integer
---@param h integer
---@param color integer
function qge.draw_rect(x, y, w, h, color) end

---Draws an image. Only inside on_draw, or in on_draw_under, which draws below the papers. One that is not there is a pink box with its name.
---    qge.draw_image("window", 760, 40, 400, 300)
---    qge.draw_image("face", 860, 90, 200, nil, { frame = 3 })
---    qge.draw_image("arrow", 100, 100, { turn = 90, color = 0xFFFFFF80 })
---@param name string an image in assets/images, without the ending. face@4x2.png is a sheet of 4 by 2 pictures, and its name is face
---@param x integer its left edge
---@param y integer its upper edge
---@param w? integer without w or h it keeps its shape, without both one pixel of it is one unit of the canvas
---@param h? integer
---@param options? table frame (which picture of a sheet, from 0), columns and rows (of the sheet, when the name of the file does not say it), flip (true: mirrored), color (0xRRGGBBAA multiplies its own), turn (degrees around its middle)
function qge.draw_image(name, x, y, w, h, options) end

---Puts a new thing into the room and returns it. `fields` holds properties and own fields; what is missing comes from the kind. Its on_spawn runs at once, its first on_tick in the next tick.
---@param kind string a name from game.kinds, or "" for something that is only to be seen, such as a mark: it has no rules, and no body unless its fields name a shape
---@param x number
---@param y number
---@param fields? table such as { hp = 30, turn = 90, size = { 1, 1, 2 } }. With a mistake in it, nothing is spawned
---@return Thing
function qge.spawn(kind, x, y, fields) end

---Leaves this room at the end of the tick and opens scenes/<name>.scene. Every thing of this room is then gone, without on_remove. Keep what has to survive in state.
---@param name string
function qge.load_scene(name) end

---All things of a kind, the oldest first. Without a kind: everything in the room.
---@param kind? string
---@return Thing[]
function qge.things(kind) end

---The nearest thing of a kind, or nil. Measured from a thing, which is never the answer itself, or from a point: qge.nearest(kind, x, y, within).
---@overload fun(kind: string, x: number, y: number, within?: number): Thing?
---@param kind string
---@param me Thing
---@param within? number metres; default: everywhere
---@return Thing?
function qge.nearest(kind, me, within) end

---Everything that a blow of this thing reaches, the oldest first: { distance = 2, width = 120 } is a swing in front of it, without a width it is all around.
---Left out are the thing itself, everybody in its own team, and things without a kind, because walls and floors have nobody to feel it. To hit exactly those, say kind = "".
---Whoever is hurt first may take others of the list away with it: look at `other.gone` before you go on with the next one.
---@param me Thing
---@param options? table distance (metres, 1.5), width (degrees, 360), turn (where it looks), x, y (where it stands), kind, team (only this one, also its own)
---@return Thing[]
function qge.hit(me, options) end

---The first thing on a straight way: thing, distance, x, y where it was met, and nx, ny, which point away from it. Nothing when the way is free. Only solid things count, but no low walls; with a kind, everything of that kind counts.
---@param x number
---@param y number
---@param to_x number
---@param to_y number
---@param options? table radius (metres, 0), kind, except (a thing), walls (true: only walls, low ones too)
---@return Thing? thing true instead of a thing: the land of a side room
---@return number distance
---@return number x
---@return number y
---@return number nx
---@return number ny
function qge.ray(x, y, to_x, to_y, options) end

---The thing with this name in the scene, or nil.
---@param name string
---@return Thing?
function qge.find(name) end

---What the land of a side room is at this place: "solid", "low" (a platform that one can jump onto from below), a slope ("up" goes up to the right, "down" goes down; "up_1", "up_2" and "down_1", "down_2" are gentle ones that need two cells), or nil.
---@param x number
---@param z number
---@return "solid"|"low"|"up"|"down"|"up_1"|"up_2"|"down_1"|"down_2"|nil
function qge.land(x, z) end

---Changes the land: a wall that breaks, a floor that gives way. The cells have one metre, and x and z may be anywhere in the lower left one. It is saved with the room, and a room that one enters again is as in its scene, so keep in state what stays broken.
---@param x number
---@param z number
---@param what string as from qge.land; nil takes the land away
---@param wide? integer cells to the right, 1
---@param high? integer cells up, 1
---@return boolean false: all of it was outside of the land
function qge.set_land(x, z, what, wide, high) end

---What the file scenes/<name>.scene says, without going there: for a map, or a door that asks where it leads. A table with x, z, wide, high (the land), side,
---the own fields of [scene], open (a list of boxes { x, z, wide, high } that fill everything that is not solid) and things (a list of all that have a kind, each with kind, name, id, x, y, z, turn, width, depth, height and its own fields).
---Reading a file takes a moment: ask once and keep the answer in a local of your file, never in state.
---@param name string
---@return table
function qge.scene(name) end

---The settings of the room, to read and to write: qge.room().sun_r = 0. It takes own fields too.
---@return Room
function qge.room() end

---The camera goes with this thing. nil: again with the one that the scene names.
---@param thing? Thing
function qge.follow(thing) end

---Shakes the camera. It dies out; a weaker one does not end a stronger one.
---@param metres number 0.1 is a blow, 0.5 an explosion. It never goes further
---@param ticks integer
---@param turn? number the way of a blow, in degrees like `turn` of a thing: the camera is pushed there at once, then swings back and forth on this line, 7.5 times a second. Without it, it trembles in all directions
function qge.shake(metres, ticks, turn) end

---Stops everything in the room for a moment, so that a hit is felt. on_tick of main.lua goes on, and no press is lost.
---@param ticks integer 3 to 6 for a hit
function qge.freeze(ticks) end

---Slow time: the last one of a room falls. Ticks stay ticks, 40 of them are 40 and every rule goes on as always. Only fewer of them fit into a second, so nothing that counts ticks has to know, and the picture stays smooth.
---In the last quarter it gets faster again. A new one takes the place of the last, qge.slow(1) ends it, and so does another room. Ticks that qge.freeze holds count too.
---For looking, not for playing: a press is answered in the next tick, and at 0.1 that is up to 0.17 seconds away. Sounds keep their speed: `pitch` in qge.play makes them deeper.
---@param factor number 0.1 to 1, 0.25 is a quarter of the usual speed
---@param ticks? integer how long, in ticks. Only qge.slow(1) can leave it out
function qge.slow(factor, ticks) end

---Lights up the whole picture. It dies out.
---@param color integer 0xRRGGBBAA, the last two digits say how strongly
---@param ticks integer
function qge.flash(color, ticks) end

---A burst of sparks, dust or splinters. Only the picture shows it: the game never sees it again.
---@param options table at (a thing) or x, y; z (metres above 0 and not above the thing: z = me.z + 0.4. Without it one metre above `at`); count (12), speed (4), up (3), turn and width (degrees, all around), size (0.08), seconds (0.4), gravity (10), glow (2), color (0xFFB050FF), cover (0 is light, 1 is something solid like dust), image (painted fire or smoke instead of round spots: each plays all pictures of the sheet once), trail (seconds of its way that each leaves behind as a thin band, 0 to 1)
---into (what each one bursts into when it is over): a table of count (5), speed (2), up (1), size, seconds (0.3), gravity, glow, color, cover, image, and lands (true: only where it meets the ground)
function qge.sparks(options) end

---Where a place in the room is in the picture. Only inside on_draw: x and y for qge.draw_rect and qge.draw_text, and whether it can be seen.
---For a bar over somebody say qge.to_screen(me, 2): me.x is from the last tick, but its picture is already on the way to the next one, and the bar would tremble. 2 is how many metres above it.
---Behind the camera x and y are far outside, so what is drawn there is not in the way.
---@overload fun(thing: Thing, height?: number): integer, integer, boolean
---@param x number
---@param y number
---@param z number metres above the ground
---@return integer x
---@return integer y
---@return boolean seen false: outside the window, or behind the camera
function qge.to_screen(x, y, z) end

---What is printed on the key for an action. Only inside on_draw, for a hint such as qge.key("use") .. ": open". On a gamepad it is the name of the button. When a player gives the action another key, it is that one.
---Never write the names of keys yourself: they are other ones for whoever has changed them.
---@param action "walk"|"attack"|"special"|"dash"|"use"|"first"|"second"|"menu"|"jump" "walk" gives all four keys, or the stick
---@return string name "E", "Space", "Left mouse", "W A S D"
function qge.key(action) end

---Exact for quarter turns, and the same on every computer. A counter may go on for years: every finite number is good.
---@param degrees number
---@return number
function qge.sin(degrees) end

---@param degrees number
---@return number
function qge.cos(degrees) end

---The turn that looks in this direction, from -180 to 180.
---@param dx number
---@param dy number
---@return number
function qge.turn_to(dx, dy) end

---The direction of a turn, one metre long: 0 is 0, -1 and looks towards the camera. dx is qge.sin(turn), and dy is -qge.cos(turn).
---@param turn number
---@return number dx
---@return number dy
function qge.direction(turn) end

---@param n number 0 or more
---@return number
function qge.sqrt(n) end

---@class Input
---@field x integer cursor
---@field y integer cursor
---@field pressed boolean the left button went down on this tick. A desk game wants this field: if input.pressed then. In a room ask the function input:pressed("attack")
---@field move_x number where the player wants to go: W A S D, the arrows or the left stick. Only in a room. Together with move_y one long at most, and turned with the camera
---@field move_y number see move_x: more than 0 is away from the camera. A side room has move_z instead
---@field move_z number the same in a side room: 1 is up, -1 down
---@field aim_x number the point on the ground under the cursor. On a gamepad 5 metres from the one the camera follows, where the right stick points, else where he goes or looks. Only in a room
---@field aim_y number see aim_x. A side room has aim_z instead
---@field aim_z number the height of the cursor in a side room, on the wall on which everything happens
---@field gamepad boolean from the last press or stick of a gamepad until the next of a key or the mouse. For the names of keys there is qge.key, which knows it by itself. Only in a room
local input = {}

---True on the tick in which an action began. A press is never lost: not between two ticks, and not while the room is frozen.
---Only in a room: on a desk it is never true, and the log says so once. Ask input:down there, and keep in `state` what it said in the last tick.
---@param name "attack"|"special"|"dash"|"use"|"first"|"second"|"menu"|"jump" left and right mouse button, space, E, 1, 2, escape; X, Y, A, B, the shoulder buttons and start on a gamepad. In a game that asks for "jump" anywhere, that one is space and A, dash is shift and the right trigger, and first is tab
---@return boolean
function input:pressed(name) end

---True as long as the action is held. In a desk game, too.
---@param name string see input:pressed
---@return boolean
function input:down(name) end

---True on the tick in which an action ended. Only in a room, as input:pressed.
---@param name string see input:pressed
---@return boolean
function input:released(name) end

---Where the stick or the keys push, as on the screen and never turned with a camera: for menus. In a desk game, too.
---@return number x -1 to 1, right
---@return number y -1 to 1, down
---@return boolean gamepad the player holds one now
function input:steer() end

---How far the wheel of the mouse was turned in this tick, for lists that roll. In a desk game, too, where it also turns the paper in the hand and sets the lens.
---@return integer notches more than 0 is up, 0 nothing
function input:wheel() end

---@class Stamp
---@field art string which stamp: a name from game.stamps
---@field paper integer id of the paper that was stamped
---@field doc string its document name
---@field page integer the page that was stamped, from 1
---@field region string? the region under the stamp's centre, if any
---@field value integer? that region's value
---@field x integer position on the document
---@field y integer position on the document

---The left button went down and up again without moving. On the empty desk there are only x and y.
---@class Click
---@field paper integer? id of the paper that was clicked
---@field doc string? its document name
---@field page integer? the page that lay on top, from 1
---@field region string? the region under the cursor, if any
---@field value integer? that region's value
---@field x integer position on the document, or on the empty desk
---@field y integer position on the document, or on the empty desk

---The player let go of a paper that he has moved or turned.
---@class Drop
---@field paper integer its id
---@field doc string its document name
---@field x integer where its middle is on the desk now
---@field y integer
---@field over integer? the next paper below its middle: it was laid on that one
---@field area string? the area of game.desk that its middle is in

---What qge.paper tells.
---@class Paper
---@field doc string its document name
---@field x integer where its middle is on the desk
---@field y integer
---@field angle integer degrees, 0 to 359
---@field page integer the page that lies on top, from 1. See qge.set_page
---@field held boolean the player has it in his hand
---@field locked boolean see qge.lock
---@field area string? the area of game.desk that its middle is in; in the hand, the one of the hand
---@field over integer? the next paper below its middle
---@field above integer? the next paper that covers its middle

-- A room with `side = yes` in its scene is seen from the side: x is right, z is up, things fall, and y is only how far away a picture
-- is. Every function here that takes or gives x and y takes or gives x and z in such a room, and dx, dy are dx, dz. A turn of 90 looks
-- to the right there, -90 to the left, 180 up and 0 down. Distances count from the middle of a shape, and `at` is the middle of its feet.
-- Whoever runs there sets me.vx, and jumps with me.vz = 16. The world does the rest: gravity, slopes, walls, platforms that move.
-- What it met is in on_ground, on_wall and the others below.

-- A thing in the room is what on_tick(me, state, input) of its kind gets as `me`. It is the same value every time, so two of them
-- can be compared with ==, and it can be kept in state and in own fields. It has:
--   every property below: reading and writing go straight to the room. A wrong value is an error that says what is allowed;
--   own fields: any other name, saved with the game. nil until the kind's table or somebody else gives it a value;
--   the functions below, and what its kind's table holds, so a function hurt(me, n) of a kind is called as other:hurt(n).
-- An own field whose name is close to a property, such as `raduis`, is said once in the log and by `qge check`, and the game goes
-- on. A first value in the kind's table shows that the name is meant: mode = "walk". Colours are 0xRRGGBBAA or "#ff8800".
-- Three numbers that belong together have one name for each: x, y, z; vx, vy, vz (velocity); sx, sy, sz (scale); width,
-- depth, height (size). Only a kind's table and the fields of qge.spawn also take them together: size = { 1, 1, 2 }.

---@class Thing
---@field gone boolean it was removed, or its room was left. Everything else is then an error
---@field on_ground boolean in a side room: it stood on something at the end of the last tick. This and the five below can only be read
---@field on_wall integer -1: a wall is right at its left side, 1: at its right side, 0: neither
---@field on_ceiling boolean its head has just met something
---@field on_slope boolean it stands on a slope
---@field crushed boolean something that moves has pushed it into a wall, and there is no room for it
---@field stands_on Thing? the thing under its feet. nil: the land, or nothing
local me = {}

---Walks by this much, sliding along walls. True when nothing was in the way.
---@param dx number metres; for a speed of 4 metres per second, 4 / 60
---@param dy number
---@return boolean
function me:move(dx, dy) end

---The way to another thing: the direction to walk now, one metre long, and how far it is. Nothing when there is no way.
---It goes around whatever is solid and fixed, but not around other creatures, or a crate that can be pushed: those are in the way.
---@param other Thing
---@return number? dx
---@return number dy
---@return number distance
function me:way_to(other) end

---Turns towards a thing, or towards a point: me:look_at(input.aim_x, input.aim_y).
---@overload fun(self: Thing, x: number, y: number)
---@param other Thing
function me:look_at(other) end

---For so many ticks no platform of a side room holds it, so it falls through the one it stands on.
---@param ticks? integer 10 when nothing is said
function me:drop(ticks) end

---Metres to a thing, or to a point, from middle to middle.
---@overload fun(self: Thing, x: number, y: number): number
---@param other Thing
---@return number
function me:distance(other) end

---True when no wall is between the two. Low walls hide nobody.
---@param other Thing
---@return boolean
function me:sees(other) end

---Plays an animation of its model. The same one again goes on where it is, so this can be called in every tick. A new one blends out of whatever moved before. How long it lasts stands in clips.txt, which `qge run` writes from the models; one that is not in there counts as half a second.
---With `from`, the name of a joint, only that joint and all that hang on it play this clip, over what the rest does: the arms throw while the legs run. With `add` it is put on top of the movement that is there, as a flinch is: by as much as the clip is away from how it ends. Both end by themselves unless they loop, so call them once, when it begins.
---@param clip string
---@param options? table loop (true; false with from or add), speed (1), blend (seconds, 0.15; 0.1 with from or add), length (seconds, the clip's own), time (seconds, where it is now), again (true: from the start), from (a joint), add (true: on top)
function me:play(clip, options) end

---True when an animation that does not loop is over, and when there is none. With `from`: the one that was laid over this joint.
---@param from? string
---@return boolean
function me:clip_done(from) end

---True in the one tick in which the animation passes this moment, in every round of one that loops: a foot comes down, an arrow leaves the bow. Ask in every on_tick, after me:play. With `from`: the one that was laid over this joint.
---@param seconds number
---@param from? string
---@return boolean
function me:clip_at(seconds, from) end

---Lets the animation that was laid over this joint fade out. Without `from`: all that were laid over it or added.
---@param from? string
function me:clip_stop(from) end

---Mixes a second animation into the one that plays, for example a limp into a run. Both go in step, however long each is. It ends when another clip is played.
---@param clip string
---@param share number 0 is only the one that plays, 1 only this one
function me:clip_mix(clip, share) end

---Turns a joint further than the animation does: a head that looks at somebody. It goes there softly. Only the picture changes, and only one joint at a time. With a thing in the place of turn, me:aim_joint("head", other), it looks at that, up to 80 degrees to each side, and not at what is behind it. Without turn it lets go.
---@overload fun(self: Thing, joint: string, other: Thing)
---@param joint string
---@param turn? number degrees from where the figure looks, -180 to 180
---@param pitch? number degrees down, -90 to 90
function me:aim_joint(joint, turn, pitch) end

---Takes it out of the room, with everything that hangs on it. on_remove runs first, once for each of them.
function me:remove() end

---Hangs it on another thing, or on a joint of that thing's model, such as a sword in a hand. nil lets go, and it stays where it is.
---@param other Thing?
---@param joint? string
function me:hang_on(other, joint) end

-- made by the program from src/world/props.c: ./build/engine_tests --filter=script_room_api_properties --write=1
---@class Thing
---@field id integer The number of this thing. It never changes, and no other thing in this scene has it.
---@field name string What you call it. Other things and the camera can find it by this name.
---@field kind string Which Lua kind gives it its rules, such as player or imp. Empty: it is only there.
---@field parent Thing? The thing it hangs on: in a scene file its number, in Lua the thing itself. It then moves, turns, scales and disappears with it.
---@field x number The first number of at. Its place in metres: right, away from the camera, up. Measured from the parent if there is one.
---@field y number The second number of at.
---@field z number The third number of at.
---@field turn number Degrees around the upright axis. 0 looks towards the camera, 90 to the right.
---@field pitch number Leans the picture forwards, in degrees, and what hangs on it with it. The body on the ground stays as it is.
---@field roll number Leans the picture to the left, below 0 to the right, in degrees, and what hangs on it with it. The body on the ground stays as it is.
---@field sx number The first number of scale. How many times wider, deeper and higher it is. Its body grows with it.
---@field sy number The second number of scale.
---@field sz number The third number of scale.
---@field hidden boolean Not drawn, and its lamp is off. It is still there for the rules.
---@field model string A model from assets/models, or a built-in shape: box, sphere, cylinder, cone, capsule, plane, wedge. Such a shape is a metre wide, high and deep, only a capsule is half as wide, and it stands on its place.
---@field sprite string An image from assets/images that stands in the room and faces the camera. For pixel art write images = square into project.qge.
---@field sprite_way "stands"|"lies" Stands on the ground and faces the camera, or lies flat on it, like a carpet or a crack.
---@field sprite_height number The height of the sprite in metres. The width follows from the image.
---@field flip boolean Mirrors the sprite, left to right.
---@field columns integer Pictures next to each other in the sprite's image.
---@field rows integer Pictures below each other in the sprite's image.
---@field frame integer The first picture that is shown, counted from 0, left to right and then down.
---@field frames integer How many pictures from there on the animation has. 1 stands still.
---@field frame_rate number Pictures per second.
---@field directions integer How many sides were drawn. The animation of each side follows the one before, from the front on, turning as `turn` does.
---@field tint integer Multiplies its colours. The last two digits make it see-through.
---@field flash integer The colour it shows while flash_ticks run, as after a hit. The last two digits say how strongly.
---@field flash_ticks integer Ticks the flash still lasts. It counts down by itself.
---@field glow number Light of its own, whatever the lamps do. Above 1 it blooms.
---@field baked number How much of the light that was baked into the model in Blender shines. 0 switches it off, as when somebody blows out the candles.
---@field shine boolean The sprite only adds light to what is behind it, as fire, lightning and the swing of a blade do. Black parts of it are not seen.
---@field shadow boolean Throws a shadow in the sun, and in the light of lamps that have shadows.
---@field fade_ticks integer Set to 8, it becomes see-through with all that hangs on it, and is removed 8 ticks later. Until then nothing hits or touches it, but its on_tick goes on. Back to 0: it is whole again. While it fades, any other number can only end it sooner, so a rule may say it in every tick.
---@field trail integer The colour of the band it leaves in the air behind it, as a swung blade or a shot does. The last two digits: how much of it.
---@field trail_seconds number How long that band stays. 0: it leaves none. 32 things can leave one at once.
---@field trail_width number How wide the band is in metres. It faces the camera and gets narrow towards its end.
---@field trail_blade number For a blade: the band is what the line from the thing's place so many metres up sweeps over, turned with it. 0: a band of trail_width.
---@field trail_glow number How bright it is. Above 1 it blooms. 0 is not seen.
---@field clip string The animation of the model that plays. A new one starts at 0 and blends in.
---@field clip_time number Seconds since the animation began. Set it to 0 to start again.
---@field clip_speed number How fast it plays. 0 holds it.
---@field clip_loop boolean Starts again at the end. Otherwise the last picture stays.
---@field clip_length number Seconds the animation lasts, for the rules: clip_time then repeats or stops there. 0: a sprite's own length, or it counts on.
---@field clip_blend number Seconds it takes to go over from one animation to the next.
---@field joint string The joint of the parent's model that holds it, like a sword in a hand. Only the picture follows it.
---@field shape "none"|"circle"|"box" Its shape on the ground. With none, nothing can touch it. Every thing has a circle of half a metre until it says something else.
---@field radius number Of the circle, in metres.
---@field width number The first number of size. Of the box in metres: width, depth, height. The height counts for a floor, and otherwise it is only for looking at.
---@field depth number The second number of size.
---@field height number The third number of size.
---@field solid boolean Other solid things cannot walk through it.
---@field sensor boolean Notices solid things that touch it and lets them through: a trap, a door sill, an arrow.
---@field fixed boolean Nothing pushes it. Solid and fixed together make a wall.
---@field low boolean A wall one can see and shoot over, like a pit or a table.
---@field flies boolean Passes over low walls.
---@field ghost boolean Passes through everything but walls, as in a dash. It still notices whom it touches.
---@field weight number When two push each other, the heavier one moves less.
---@field team integer Sensors ignore their own team. 0 belongs to nobody.
---@field vx number The first number of velocity. Metres per second. Walls take away what points into them.
---@field vy number The second number of velocity.
---@field vz number The third number of velocity.
---@field drag number How quickly the velocity dies out: with 5, half of it is gone after 0.14 seconds. 0: never.
---@field bounce number How much of the velocity comes back from a wall. 0 slides along it.
---@field lamp integer The colour of its light. 32 lamps shine in a picture at most: those whose light ends nearest to where the camera looks.
---@field lamp_range number How far its light reaches in metres. 0: no lamp.
---@field lamp_power number How bright it is.
---@field lamp_height number Metres above the thing's own place.
---@field lamp_flicker number 0 is a calm light, 1 a torch in the wind. Only the picture changes.
---@field lamp_shadow number How dark the shadows are that things throw in its light. 0: none. 8 lamps that shine all around can have shadows at once, or 48 spotlights; the others shine without.
---@field lamp_gap number Metres around the light where nothing throws a shadow, so that a flame may stand in its bowl. What the thing itself looks like never throws one.
---@field lamp_baked boolean Light that was baked in Blender has this lamp in it already. Then it shines on whoever has no baked light, and on the rest only shadows show.
---@field lamp_angle number Makes it a spotlight that opens so many degrees wide. 0: it shines all around.
---@field lamp_tilt number Where a spotlight shines: 90 is straight down, 0 is level, the way the thing looks, -90 is up.
---@field lamp_soft number How much of a spotlight is a soft edge. 0 is a hard edge like that of a slide.
---@field lamp_picture string An image that a spotlight throws: the light of a window, leaves, bars, a sign. Black parts stay dark. 8 different ones at once.
---@field mark ""|"disc"|"ring"|"arc"|"line"|"spot" A sign that lies flat where the thing is and turns with it: a warning, the swing of a sword. A line goes forward from the thing, a spot is soft.
---@field mark_radius number How far it reaches in metres; of a line, how long it is. The scale of the thing does not change it.
---@field mark_width number Metres that the bright edge of a disc, a ring or an arc is wide; of a line, how wide all of it is.
---@field mark_open number Degrees that an arc is wide, half of them on each side of where the thing looks.
---@field mark_fill number How much of it is full, from the middle outwards. Let it grow from 0 to 1, and one sees when the blow comes.
---@field mark_color integer The colour of its mark. The last two digits say how strong it is.
---@field mark_glow number Light of its own, on top of its colour. Above 1 it blooms.
---@field ground "none"|"flat"|"ramp"|"stairs" Whoever walks over its box stands on it, as high as the box is: a platform, or a way up from its front, the side towards the camera while `turn` is 0, to its back. It needs no `solid`.
---@field falls number In a room seen from the side: how much of its gravity pulls this thing, if it is solid and not fixed. 0.5 is half as much, as at the top of a jump.
---@field climbs number In a room seen from the side: how high an edge may be that it goes up by itself, in metres.
---@field camera_zone boolean In a room seen from the side: while whom the camera follows is in its box, the picture shows nothing outside of it. For a small side room, or a fight.

---@class Room
---@field sun_r number The first number of sun. Red, green and blue of the sun's light. 0 0 0 is night.
---@field sun_g number The second number of sun.
---@field sun_b number The third number of sun.
---@field sun_turn number Where the sun stands, in degrees like `turn`: 0 is behind the camera, 90 to the right.
---@field sun_height number Degrees above the ground. Low means long shadows.
---@field sun_shadow number How dark its shadows are.
---@field sky_r number The first number of sky. Red, green and blue of the light from above, which also reaches the shadows.
---@field sky_g number The second number of sky.
---@field sky_b number The third number of sky.
---@field ground_r number The first number of ground. Red, green and blue of the light that comes back from the ground.
---@field ground_g number The second number of ground.
---@field ground_b number The third number of ground.
---@field light_edge number The step from light to dark on a figure: 0 is soft, 1 is hard like a drawing.
---@field rim number The bright edge that lifts figures off the ground.
---@field contact number How dark it gets where things touch: in corners, under furniture, on the ground beside a wall. 0: off.
---@field ink number Dark lines around figures, as if drawn with a pen. 0: none.
---@field ink_room number The same lines around everything that is not a figure. 0: none.
---@field background integer What one sees where nothing is.
---@field fog integer The colour of the fog. The last two digits say how thick it can get: with FF it hides everything at fog_end, with 80 half of it.
---@field fog_start number Metres from the camera where the fog begins.
---@field fog_end number Metres from the camera where the fog is as thick as it gets. 0: no fog.
---@field exposure number Brightness of the whole picture.
---@field bloom number How far bright light spreads.
---@field vignette number Darkens the corners. 0: off.
---@field camera_follow string The name or the kind of the thing it follows. Empty, or nobody there: it looks at camera_at.
---@field camera_at_x number The first number of camera_at. The point it looks at. When it follows a thing: how far beside the thing it looks, such as 0 0 1 for its chest.
---@field camera_at_y number The second number of camera_at.
---@field camera_at_z number The third number of camera_at.
---@field camera_distance number Metres from that point.
---@field camera_pitch number Degrees it looks down. 90 is straight from above.
---@field camera_turn number Degrees it goes around the point. 45 gives a room seen over its corner.
---@field camera_angle number How much it sees, in degrees from the bottom to the top of the picture.
---@field camera_flat boolean No perspective: things far away are as large as near ones, for 2D games.
---@field camera_soft number Seconds it stays behind whom it follows. 0: it is glued to them.
---@field camera_low_x number The first number of camera_low. The point it looks at never goes below these three numbers, so that it stays in the room.
---@field camera_low_y number The second number of camera_low.
---@field camera_low_z number The third number of camera_low.
---@field camera_high_x number The first number of camera_high. The point it looks at never goes above these three numbers.
---@field camera_high_y number The second number of camera_high.
---@field camera_high_z number The third number of camera_high.
---@field saturation number How strong all colours are. 0 is black and white, 1 as they are, 2 twice as strong.
---@field contrast number How far bright and dark are apart. Below 1 it is misty, above 1 hard.
---@field dark_tint integer A glass of this colour in front of the dark parts of the picture, such as #7080FFFF for a night. The last two digits say how much of it.
---@field bright_tint integer The same in front of the bright parts, such as #FFE0B0FF for candles.
---@field echo number How much the room answers a sound that comes from a place in it. 0: not at all, as outside. 0.3 is a hall. Music and sounds without a place have none.
---@field echo_seconds number How long one hears that: 0.4 a small room, 1.5 a hall, 4 a church.
---@field side boolean The room is seen from the side: x is right, z is up, things fall, and y is only how far away a picture is. For games that run and jump.
---@field gravity number How fast solid things that are not fixed get faster downwards, in metres per second, each second.
---@field fall_most number Nobody falls faster than so many metres per second.
---@field camera_inside boolean The picture never shows what lies outside of the land, or of a thing with camera_zone while whom it follows is in there.
---@field camera_ahead number Metres that the camera looks ahead of whom it follows, where he goes.
---@field camera_loose number While whom it follows is in the air, the camera only goes up or down when he is further than so many metres from where he stood.
---@field land_color integer The colour of the land along its edges. It multiplies land_edge and land_image.
---@field land_deep integer The colour deep inside of the land. The last two digits say how much of it.
---@field land_light number How bright the line is where light from above meets the land. 0: none.
---@field land_round number How round its corners look, in metres. Only the picture changes.
---@field land_rough number How rough its edges look, in metres. 0 is straight, as in a building. Only the picture changes.
---@field land_edge string An image that runs along the edges: grass, roots, stones. Its upper third is for floors, the middle for walls, the lower third for ceilings. Left and right must fit together.
---@field land_edge_size number How high one third of that image is, in metres. A quarter of it stands over the edge.
---@field land_image string An image that fills the land. Its sides must fit together.
---@field land_fill_size number How wide that image is, in metres.
-- end of the made part

-- A kind is a file like things/imp.lua that returns such a table; main.lua lists it in game.kinds. Its properties are what every thing
-- of the kind begins with, unless the scene or qge.spawn says something else. A change of the file reaches all things at once,
-- while the game runs. Other values and functions in it are shared by all of the kind, so me.speed finds Imp.speed.

---@class Kind
---@field on_spawn? fun(me: Thing, state: table) it is in the room now
---@field on_tick? fun(me: Thing, state: table, input: Input) 60 times per second, the oldest thing first
---@field on_touch? fun(me: Thing, other: Thing, state: table) once when they begin to touch. Solid things touch each other, a sensor notices solid things of other teams
---@field on_leave? fun(me: Thing, other: Thing, state: table) once when they stop. The other one may be gone
---@field on_remove? fun(me: Thing, state: table) just before it is gone

---One of game.achievements.
---@class Achievement
---@field id string letters from a to z, digits and _: the name that Steam knows it by
---@field name string
---@field says? string what one does for it
---@field hidden? boolean true: until it is earned the list only says that there is one more

---@class Game
---@field docs table<string, table> every kind of paper
---@field new_state fun(): table the starting state: numbers, texts, booleans, things and tables of them. No endless numbers. A table `kept` in it stays when the player starts over: records, what was unlocked. Things in it are gone then
---@field on_start fun(state: table)
---@field on_tick fun(state: table, input: Input) 60 times per second, before the things
---@field stamps? table<string, StampKind> what the right button prints on a paper. Without it there are no stamps
---@field on_stamp? fun(state: table, stamp: Stamp) before on_tick, once per print. A game with stamps has it
---@field on_click? fun(state: table, click: Click) before on_tick, when the left button went down and up again without moving
---@field on_drop? fun(state: table, drop: Drop) before on_tick, when the player lets go of a paper that he has moved. A press is one of the two, never both
---@field desk? Desk its colour, and where papers lie smaller
---@field on_draw fun(state: table) once per frame, over the papers; may read state and things, never change them
---@field on_draw_under? fun(state: table) the same under the papers: on the desk, or in the room
---@field kinds? table<string, Kind> the kinds of things in the room, such as { hero = require "things/hero" }
---@field scene? string the first room, a file in scenes/. With kinds or a scene, everything above may be left out
---@field achievements? Achievement[] what a player can earn, in the order of the list in the pause screen. 100 at most
---@field version? integer 1 when left out. A higher one when what lies in `state` has another meaning than before. Fields that are only new need none: they are added to every saved game, also inside of tables, but never to lists
---@field on_load? fun(state: table, version: integer) once after a game was loaded that another version saved, which is the number it gets. The new fields are there already. Rename and move here what is no longer where it was: if version < 2 then state.gold, state.coins = state.coins, nil end. It has all functions of on_tick. The things of the saved room have the fields of then: when on_spawn of a kind gives more today, say qge.load_scene(name) here, and that room begins anew before anything of the old one runs. A mistake here means that the saved game cannot be used
---@field own_pause? boolean true: the game makes something of Escape and Start itself. Without it a finished game (`qge export`) shows a pause screen with volumes and keys, and input:pressed("menu") never comes. With it, too, whoever holds Escape for a second gets that screen, so everybody can leave. It also opens when the gamepad in use is pulled out or Steam's overlay opens
