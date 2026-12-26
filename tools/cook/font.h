// The font cooker with a character list of the caller's choice, for tools/cook/check, and with the letters of one game.
#pragma once
#include "cook.h"
extern "C" {
#include "text/letters.h"
}

bool cook_font_characters(const Bytes &source, const std::vector<uint32_t> &characters, Cooked &out, std::string &error);
// source: assets/letters/cjk.ttc. forms: a bit for every LetterForm that a player can choose. unknown: characters of the set that it does not have.
bool cook_letters(const uint8_t *source, size_t bytes, const uint8_t set[LETTER_SET], LetterForm as_written, uint32_t forms, Cooked &out, std::vector<uint32_t> &unknown, std::string &error);

// ---- letters.cpp ----
struct GameLetters { Bytes set; LetterForm as_written = LETTERS_SIMPLIFIED; uint32_t forms = 0; uint64_t key = 0; };
bool find_letters(const std::string &project, GameLetters &out);          // false: there is no Chinese or Japanese in any file of this project
bool make_letters(const GameLetters &letters, Cooked &out, std::string &error);
