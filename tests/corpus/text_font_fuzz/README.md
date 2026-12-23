`small.qgeb` is a cooked font with six characters: space, `-`, `.`, `r`, `ì` and `г`. It is small, so the fuzzer changes
offsets and counts more often than pixels. Make it again after a change of `src/text/font_blob.h` or `tools/cook/font.cpp`:

    cmake --build build --target cook_font
    build/cook_font assets/fonts/noto-sans.ttf tests/corpus/text_font_fuzz/small.qgeb 20 2D 2E 72 EC 433
