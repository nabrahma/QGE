// The cook tool turns files in assets/ into blobs (src/assets/assets.h). C++ is allowed only in this folder.
// main.cpp walks the folder, adds the BlobHeader and stores the result; each cooker below only fills in a payload.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;
struct Cooked { Bytes cpu, gpu; };   // blob = header, cpu part, padding to BLOB_ALIGN, gpu part

// The same input always gives the same bytes, on every system. On failure `error` says why and false is returned.
bool cook_font(const Bytes &source, Cooked &out, std::string &error);    // .ttf: font.cpp, read back by src/text
bool cook_image(const Bytes &source, Cooked &out, std::string &error);   // .png: image.cpp, an ImageBlob and RGBA8 pixels
bool cook_sound(const Bytes &source, Cooked &out, std::string &error);   // .wav: sound.cpp, a SoundBlob and int16 mono at 48 kHz
