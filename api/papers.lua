---@meta
-- What stands in game.docs: { letter = Doc, bill = Doc }, in game.stamps and in game.desk. The engine refuses every other key, with the place of the mistake.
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

---One stamp: game.stamps = { approved = { text = "APPROVED", color = 0x226E42EB }, denied = { text = "DENIED" } }.
---The keys 1 to 9 take them, by name or as `key` says, and the right button prints. The first one is in the hand at the start, see qge.hold.
---A game without game.stamps has no stamps, and on_stamp is never called.
---@class StampKind
---@field text? string what it prints; its name when left out
---@field color? integer 0xRRGGBBAA, dark blue
---@field size? integer of the letters, 30
---@field w? integer width of the frame; as wide as the text needs
---@field h? integer height of the frame, 52
---@field frame? "single"|"double"|"none" the line around it, "single"
---@field key? integer 1 to 9: the key that takes it

---The desk itself: game.desk = { color = 0x3A2A1EFF, mat = false }.
---@class Desk
---@field color? integer 0xRRGGBBAA, the wood
---@field mat? boolean|integer the green mat on it: false takes it away, a colour gives it another one
---@field areas? DeskArea[] at most 8. Where two overlap, the first one counts

---A part of the desk with a name: { name = "counter", x = 0, y = 0, w = 1920, h = 380, small = 0.4 }. drop.area and qge.paper(id).area say which one a paper is in.
---@class DeskArea
---@field name string
---@field x integer its top left corner on the desk
---@field y integer
---@field w integer
---@field h integer
---@field small? number 0.1 to 1: papers whose middle lies here are drawn so large, as if far away, and grow when they are taken out. 1 when left out

---An invisible area that knows when a stamp or a click hits it: on_stamp then gets stamp.region = "yes" and stamp.value = 1, on_click the same.
---@class DocRegion
---@field region string its name
---@field value? integer 0 when left out
---@field x integer
---@field y integer
---@field w integer
---@field h integer
