-- The rooms of the tower and their names. Their lands lie beside each other, and rooms.lua leads from one into the next.
local rooms = require "rooms"

local WORLD = rooms { "nave", "crypt", "cellar", "cistern", "tower", "gallery", "bell" }

WORLD.names_of = {
  nave = "The drowned nave", crypt = "The crypt", cellar = "The candle maker's cellar", cistern = "The cistern",
  tower = "The stairs that fell", gallery = "The windy gallery", bell = "The last bell",
}

return WORLD
