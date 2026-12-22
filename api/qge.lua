---@meta
-- The QGE script API, v0.1. This file is the contract: the engine must match it, and your editor reads it for autocomplete.
-- Positions are whole canvas units on a 1920 x 1080 desk. Angles are whole degrees. Time is in ticks, 60 per second.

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

---A random whole number from 1 to n. Always use this one: it is saved and replayed with the game.
---@param n integer
---@return integer
function qge.random(n) end

---@param sound string a file name in assets/sounds, without the ending
function qge.play(sound) end

---Prints to the console. Never affects the game.
---@param text string
function qge.log(text) end

---Only inside on_draw. Colours are 0xRRGGBBAA.
---@param text string
---@param x integer
---@param y integer
---@param size integer 24 or more
---@param color? integer
function qge.draw_text(text, x, y, size, color) end

---Only inside on_draw.
---@param x integer
---@param y integer
---@param w integer
---@param h integer
---@param color integer
function qge.draw_rect(x, y, w, h, color) end

---@class Input
---@field x integer cursor
---@field y integer cursor
---@field pressed boolean left button went down on this tick

---@class Stamp
---@field art "connect"|"refuse"
---@field paper integer id of the paper that was stamped
---@field doc string its document name
---@field region string? the region under the stamp's centre, if any
---@field value integer? that region's value
---@field x integer position on the document
---@field y integer position on the document

---@class Game
---@field docs table<string, table> every kind of paper
---@field new_state fun(): table the starting state
---@field on_start fun(state: table)
---@field on_tick fun(state: table, input: Input) 60 times per second
---@field on_stamp fun(state: table, stamp: Stamp) before on_tick, once per stamp
---@field on_draw fun(state: table) once per frame; may read state, never change it
