-- The directory: its size, what is printed on it, and which areas react to a stamp. Its lines come from a table, so a script makes it.
-- The slip of a call is always the same. It was laid out with the mouse and is a file: documents/slip.doc.
local people = require("shift_data").people

local directory = { w = 880, h = 980, items = { { text = "OAKHAVEN DIRECTORY", x = 60, y = 50, size = 40 } } }
for i, p in ipairs(people) do
  local y = 60 + i * 70
  local items = directory.items
  items[#items + 1] = { text = p.number .. "   " .. p.name, x = 60, y = y, size = 30 }
  items[#items + 1] = { text = p.about, x = 480, y = y, size = 24 }
  items[#items + 1] = { text = p.small, x = 480, y = y + 30, size = 6 }        -- readable only through the lens
  items[#items + 1] = { region = "person", value = i, x = 40, y = y - 14, w = 800, h = 66 }
end

return { directory = directory }
