// Any file as a language, and any text in it: no line may write past its place, and what comes out is always a text.
#include "session/session.h"
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t bytes) {
    static _Alignas(16) uint8_t memory[4 * 1024 * 1024];
    static Words *w;
    static char text[4096], heard[64 * 1024];
    if (words_bytes() > sizeof memory) __builtin_trap();
    if (!w) w = words_init(memory);
    const char *why;
    const uint32_t line = words_read(w, (const char *)data, bytes, &why);
    if ((line != 0) != (why != NULL)) __builtin_trap();
    uint32_t missing;
    if (words_count(w, &missing) < missing) __builtin_trap();
    words_hear(w, true);
    for (size_t at = 0; at < bytes;) {                     // each part of it that one could draw
        size_t n = 0;
        while (at + n < bytes && data[at + n] && data[at + n] != '=' && n < sizeof text - 1) n++;
        memcpy(text, data + at, n);
        text[n] = 0;
        if (!memchr(words_of(w, text), 0, 8192)) __builtin_trap();
        at += n + 1;
    }
    size_t length;
    words_heard(w, heard, sizeof heard, &length);
    if (length >= sizeof heard || strlen(heard) != length) __builtin_trap();
    return 0;
}
