-- The people in the directory and the calls of the first shift. `want` is a row in `people`; 0 means refuse.
return {
  people = {
    { name = "Ada Finch",    number = "114", about = "Baker, Mill Lane",      small = "" },
    { name = "Tom Reyes",    number = "207", about = "Oakhaven Mill",         small = "Night foreman" },
    { name = "Tom Reyes",    number = "270", about = "Oakhaven Mill",         small = "Dismissed in March" },
    { name = "Ilse Marr",    number = "331", about = "Wife of Dr. Marr",      small = "" },
    { name = "Dr. H. Marr",  number = "332", about = "Physician",             small = "" },
    { name = "Peter Voss",   number = "415", about = "Railway station",       small = "" },
    { name = "June Okafor",  number = "428", about = "School, headmistress",  small = "" },
    { name = "Sam Pell",     number = "503", about = "Garage, Station Road",  small = "" },
    { name = "Rosa Lind",    number = "519", about = "Flower shop",           small = "" },
    { name = "Eli Crane",    number = "602", about = "Church warden",         small = "" },
    { name = "Mae Holt",     number = "644", about = "Post office",           small = "" },
    { name = "Walter Dunn",  number = "710", about = "Night watch, quarry",   small = "" },
  },
  calls = {
    { text = "The bakery, please. It's about a cake.",                   want = 1 },
    { text = "Get me the doctor's wife. Not the doctor.",                want = 4 },
    { text = "Tom Reyes at the mill. The one still working there.",      want = 2 },
    { text = "Whoever watches the quarry at night.",                     want = 12 },
    { text = "Anyone. I just want to hear who picks up.",                want = 0 },
    { text = "Tom again. The other Tom. He'll know why.",                want = 3 },
  },
}
