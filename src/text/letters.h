// Chinese and Japanese letters. There are thousands, so a font with all of them would be larger than most games. `qge cook` looks which
// ones the files of a game contain and makes a blob of these alone. This is what it and the engine agree on.
#ifndef QGE_LETTERS_H
#define QGE_LETTERS_H
#include "base/base.h"

// The same character is often written a little differently in each. AS_WRITTEN: what the game is written in, whichever that is.
typedef enum { LETTERS_AS_WRITTEN, LETTERS_SIMPLIFIED, LETTERS_JAPANESE, LETTERS_TRADITIONAL, LETTER_FORMS } LetterForm;
LetterForm letter_form(const char *language);              // of a code such as "ja", "zh-CN" or "zh-TW". AS_WRITTEN for every other language

enum { LETTER_SET = 0x30000 / 8 };                         // bytes: a bit for every character below U+30000
// Adds the characters above ASCII of a text to the set. True when one of them is a Chinese or a Japanese letter.
bool       letters_take(uint8_t set[LETTER_SET], const char *text, size_t bytes);
static inline bool letters_has(const uint8_t set[LETTER_SET], uint32_t c) { return c < LETTER_SET * 8 && (set[c / 8] >> c % 8 & 1); }

// Characters such as quotes, long dashes and dots, which Latin fonts have too. Among Chinese and Japanese ones they are as wide as those,
// so whoever makes letters adds them. 0 at the end.
extern const uint32_t LETTERS_SHARED[];

uint32_t   text_decode(const char **at, const char *end);  // the next character. A byte that is not part of correct UTF-8 becomes U+FFFD on its own
bool       is_wide_letter(uint32_t c);                     // Chinese, Japanese and their punctuation: a line may end beside it without a space
bool       line_may_break(uint32_t before, uint32_t after);          // between two characters of which one is wide: no line starts with 。 or ends with 「
#endif
