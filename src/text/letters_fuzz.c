#include "text/font_use.h"
#include <stdio.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    static _Alignas(16) uint8_t font[1 << 17];             // that of text_font_fuzz, for the letters need one under them
    static size_t font_bytes;
    if (!font_bytes) {
        FILE *file = fopen(QGE_SOURCE "/tests/corpus/text_font_fuzz/small.qgeb", "rb");
        if (!file) abort();
        font_bytes = fread(font, 1, sizeof font, file);
        fclose(file);
    }
    use_letters(font, font_bytes, data, size);
    return 0;
}
