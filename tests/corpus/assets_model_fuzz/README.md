`robot` is the cooked test model without the 40 bytes of its BlobHeader. `src/assets/model_test.c` reads it too. Make it again after a change of
`src/assets/model_blob.h` or `tools/cook/model.cpp`, from the root of the repository:

    mkdir -p build/robot/models
    python tools/cook/check/make_test_model.py build/robot/models/robot.glb
    build/qge cook build/robot build/robot/out
    python -c "import struct; b = open('build/robot/out/models/robot.blob', 'rb').read(); open('tests/corpus/assets_model_fuzz/robot', 'wb').write(b[40:40 + struct.unpack_from('<I', b, 24)[0]])"

Then copy it to `tests/corpus/art_figure_fuzz/robot`, where it is the seed of `src/art/figure_fuzz.c`.
