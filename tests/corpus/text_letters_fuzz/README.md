`small.qgeb` has the letters of a very small Japanese game with both Chinese translations: `、。「」ア日本直“”…` and the wide space.
Make it again after a change of `src/text/font_blob.h` or `tools/cook/font.cpp`:

    cmake --build build --target cook_font
    build/cook_font letters assets/letters/cjk.ttc tests/corpus/text_letters_fuzz/small.qgeb 3000 3001 3002 300C 300D 30A2 65E5 672C 76F4 201C 201D 2026
