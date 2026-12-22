-- Every kind of paper: its size, what is printed on it, and which areas react to a stamp.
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

return {
  directory = directory,
  slip = {
    w = 620, h = 300,
    items = {
      { text = "INCOMING CALL", x = 40, y = 40, size = 28 },
      { field = "request", x = 40, y = 110, size = 32, width = 540 },
    },
  },
}
