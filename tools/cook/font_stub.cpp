// In the place of font.cpp until that file exists; CMakeLists.txt chooses. Delete it then.
#include "cook.h"

bool cook_font(const Bytes &, Cooked &, std::string &error) {
    error = "fonts are not supported yet";
    return false;
}
