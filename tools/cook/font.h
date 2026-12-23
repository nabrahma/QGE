// The font cooker with a character list of the caller's choice, for tools/cook/check.
#pragma once
#include "cook.h"

bool cook_font_characters(const Bytes &source, const std::vector<uint32_t> &characters, Cooked &out, std::string &error);
