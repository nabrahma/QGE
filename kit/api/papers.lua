---@meta
-- What stands in game.docs: { letter = Doc, bill = Doc }, in game.stamps and in game.desk. The engine refuses every other key, with the place of the mistake.
-- Places are whole units from the paper's top left corner. On the desk one unit of a paper is one unit of the canvas.

-- made by the program from the tables in src/script/doc_file.c. Do not change this part by hand: ./build/engine_tests --filter=doc_api_is_the_table --write=1
---One kind of paper: game.docs.letter = { w = 620, h = 800, items = { ... } }. Or a file documents/letter.doc, see `qge help document`.
---@class Doc
---@field w integer Its width and its height. One unit of it is one unit of the desk, which is 1920 by 1080.
---@field h integer The second of these two numbers.
---@field color? integer|string The colour of the paper. Usually 0xECE3CDFF.
---@field corner? integer How round its corners are. Usually 3.
---@field picture? string An image from assets/images that fills the paper, under everything on it.
---@field pages? DocPage[] Instead of items: the sides of a booklet, at most 16.
---@field items? table[] A list of DocText, DocField, DocRegion, DocBox, DocLine and DocPicture. The later ones lie over the earlier ones, and nothing may stick out of the paper.

---Another side of the paper, as in a booklet. qge.set_page turns to it: { items = { ... } }
---@class DocPage
---@field color? integer|string The colour of this page. Left out, it is that of the paper.
---@field picture? string An image that fills this page. Left out, it is that of the paper.
---@field items? table[] A list of DocText, DocField, DocRegion, DocBox, DocLine and DocPicture. The later ones lie over the earlier ones, and nothing may stick out of the paper.

---Print that is the same on every paper of this kind: { text = "INVOICE", x = 40, y = 40, size = 36 }
---@class DocText
---@field x integer Where it begins, counted from the top left corner of the paper: right, down. With align and without a width, the middle or the right end of its lines is there.
---@field y integer The second of these two numbers.
---@field size integer Of the letters. 28 is easy to read, below 16 only the lens helps.
---@field text string What is printed, at most 1023 bytes. \n begins a new line.
---@field width? integer Lines that are longer break here. 0: they never break. Usually 0.
---@field color? integer|string Of the letters. The last two digits make them see-through. Usually 0x2B2621FF.
---@field align? "left"|"middle"|"right" Where each line goes within width. Without a width it goes around its place. Usually "left".
---@field font? "plain"|"typed" plain is print. typed is a typewriter: every letter is as wide as the others. Usually "plain".

---A place for text that differs from paper to paper. It is empty until qge.set_text fills it: { field = "name", x = 40, y = 110, size = 28 }
---@class DocField
---@field field string For qge.set_text. Every field of a document has its own.
---@field x integer Where its text begins, counted from the top left corner of the paper: right, down. With align and without a width, the middle or the right end of its lines is there.
---@field y integer The second of these two numbers.
---@field size integer Of the letters. 28 is easy to read, below 16 only the lens helps.
---@field width? integer Lines that are longer break here. 0: they never break. Usually 0.
---@field color? integer|string Of the letters. The last two digits make them see-through. Usually 0x222C4AFF.
---@field align? "left"|"middle"|"right" Where each line goes within width. Without a width it goes around its place. Usually "left".
---@field font? "plain"|"typed" plain is print. typed is a typewriter: every letter is as wide as the others. Usually "plain".
---@field underline? boolean A thin line below it, also while it is empty. It is as long as width. Usually false.
---@field example? string What the Document screen writes there, so that one sees how much room a text needs. The game never shows it. At most 155 bytes.

---A part of the paper that knows when a stamp or a click hits it: { region = "yes", value = 1, x = 40, y = 300, w = 260, h = 90 }
---@class DocRegion
---@field region string What on_stamp and on_click get as region. Several may have the same name.
---@field x integer Its top left corner, counted from that of the paper: right, down.
---@field y integer The second of these two numbers.
---@field w integer Its width and its height.
---@field h integer The second of these two numbers.
---@field value? integer A number for the rules, which on_stamp and on_click get with it. Usually 0.
---@field underline? boolean A thin line below it, as on a form. Nothing else of a region is to be seen. Usually true.
---@field color? integer|string Of that line. Usually 0x463C2D2E.

---A coloured area, or a frame: { box = 0x7A2E2EFF, x = 0, y = 0, w = 620, h = 80 }
---@class DocBox
---@field x integer Its top left corner, counted from that of the paper: right, down.
---@field y integer The second of these two numbers.
---@field w integer Its width and its height.
---@field h integer The second of these two numbers.
---@field box integer|string What fills it. With 00 at the end only the edge is to be seen.
---@field corner? integer How round its corners are. Usually 0.
---@field edge? integer How wide the line around it is, inside of its size. 0: there is none. Usually 0.
---@field edge_color? integer|string Of the line around it. Usually 0x2B2621FF.

---A line from one place to another: { line = 0x2B2621FF, x = 40, y = 90, to_x = 580, to_y = 90 }
---@class DocLine
---@field x integer Where it begins, counted from the top left corner of the paper: right, down.
---@field y integer The second of these two numbers.
---@field to_x integer Where it ends, counted in the same way.
---@field to_y integer The second of these two numbers.
---@field width? integer How wide it is. Usually 2.
---@field line integer|string Its colour. The last two digits make it see-through.

---An image, such as a photo or a coat of arms. With a name the game can change it on every paper: qge.set_picture: { picture = "zoe", name = "photo", x = 40, y = 60, w = 120, h = 150 }
---@class DocPicture
---@field x integer Its top left corner, counted from that of the paper: right, down.
---@field y integer The second of these two numbers.
---@field w integer Its width and its height. The image is stretched to it.
---@field h integer The second of these two numbers.
---@field picture string An image from assets/images.
---@field name? string For qge.set_picture, which gives one paper another image here. Every picture with a name has its own.
---@field frame? integer Which picture of a sheet, counted from 0, left to right and then down. zoe@4x2.png is a sheet of 4 by 2. Usually 0.
---@field flip? boolean Mirrors it, left to right. Usually false.
---@field color? integer|string Multiplies its colours: white leaves them alone. The last two digits make it see-through. Usually 0xFFFFFFFF.
---@field corner? integer How round its corners are. Usually 0.

-- end of the made part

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
---@field picture? string an image in assets/images that it prints instead of the text and the line. w or h make it large, 52 high when nothing is said. The text still hangs on the cursor

---The desk itself: game.desk = { color = 0x3A2A1EFF, mat = false }.
---@class Desk
---@field color? integer 0xRRGGBBAA, the wood
---@field mat? boolean|integer the green mat on it: false takes it away, a colour gives it another one
---@field picture? string an image in assets/images over all of the desk, which is 1920 by 1080. Then there is no mat unless you ask for one
---@field areas? DeskArea[] at most 8. Where two overlap, the first one counts

---A part of the desk with a name: { name = "counter", x = 0, y = 0, w = 1920, h = 380, small = 0.4 }. drop.area and qge.paper(id).area say which one a paper is in.
---@class DeskArea
---@field name string
---@field x integer its top left corner on the desk
---@field y integer
---@field w integer
---@field h integer
---@field small? number 0.1 to 1: papers whose middle lies here are drawn so large, as if far away, and grow when they are taken out. 1 when left out
