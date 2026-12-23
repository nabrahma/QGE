---@meta
-- What stands in game.docs: { letter = Doc, bill = Doc }. The engine refuses every other key, with the place of the mistake.
-- Places are whole units from the paper's top left corner. On the desk one unit of a paper is one unit of the canvas.

---One kind of paper: game.docs.letter = { w = 600, h = 800, items = { ... } }. qge.add_paper("letter", x, y) puts one on the desk.
---@class Doc
---@field w integer width
---@field h integer height
---@field items? table[] a list of DocText, DocField and DocRegion, in any order; nothing may stick out of the paper

---Print that is the same on every paper of this kind: { text = "INVOICE", x = 40, y = 40, size = 36 }
---@class DocText
---@field text string at most 1023 bytes; \n starts a new line
---@field x integer
---@field y integer top of the first line
---@field size integer 28 is easy to read; below 16 only the lens helps
---@field width? integer lines break here

---A place for text that differs from paper to paper. Empty until qge.set_text(id, "name", "Ada Finch") fills it.
---@class DocField
---@field field string its name for qge.set_text
---@field x integer
---@field y integer
---@field size integer
---@field width? integer lines break here

---An invisible area that knows when a stamp hits it: on_stamp then gets stamp.region = "yes" and stamp.value = 1.
---@class DocRegion
---@field region string its name
---@field value? integer 0 when left out
---@field x integer
---@field y integer
---@field w integer
---@field h integer
