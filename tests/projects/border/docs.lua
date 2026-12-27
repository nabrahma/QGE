-- The papers of the house. Those of the visitors are files in documents/.
return {
  rules = { w = 400, h = 480, color = 0xD8CFA8FF, items = {
    { box = 0x3C423FFF, x = 0, y = 0, w = 400, h = 60 },
    { text = "TODAY: 12 JUNE", x = 0, y = 14, width = 400, size = 28, align = "middle", color = 0xE4D9C3FF },
    { text = "Let in only who has", x = 30, y = 90, size = 26 },
    { text = "1. the face in the passport", x = 30, y = 146, size = 24, width = 340 },
    { text = "2. the same name on both papers", x = 30, y = 196, size = 24, width = 340 },
    { text = "3. a permit that is good today", x = 30, y = 276, size = 24, width = 340 },
    { text = "Keys 1 and 2: the stamps", x = 30, y = 420, size = 20, color = 0x7A6C55FF },
  } },
  notice = { w = 520, h = 240, color = 0xE7B9A8FF, items = {
    { text = "NOTICE", x = 30, y = 24, size = 32, color = 0x8C2A22FF },
    { field = "why", x = 30, y = 84, size = 26, width = 460 },
  } },
}
