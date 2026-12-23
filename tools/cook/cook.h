// The cook tool turns the files of an artist into blobs (src/assets/assets.h). C++ is allowed only in this folder.
// cook.cpp walks the folders, adds the BlobHeader and stores the result; each cooker below only fills in a payload.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

using Bytes = std::vector<uint8_t>;
struct Source {
    Bytes bytes;
    std::string ending;                       // of the file name, in lower case, with the dot
    uint32_t columns = 1, rows = 1;           // of a sheet of pictures: hero@8x4.png
};
struct Cooked {
    Bytes cpu, gpu;                           // blob = header, cpu part, padding to BLOB_ALIGN, gpu part
    std::vector<std::string> warnings;        // what was left out or done differently, a line each
};

// The same input always gives the same bytes, on every system. On failure `error` says why and false is returned.
bool cook_font(const Source &source, Cooked &out, std::string &error);    // .ttf: font.cpp, read back by src/text
bool cook_image(const Source &source, Cooked &out, std::string &error);   // .png, .jpg: image.cpp, an ImageBlob and RGBA8 pixels
bool cook_sound(const Source &source, Cooked &out, std::string &error);   // .wav, .ogg: sound.cpp, a SoundBlob and int16 mono at 48 kHz
bool cook_model(const Source &source, Cooked &out, std::string &error);   // .glb: model.cpp, src/assets/model_blob.h

bool read_picture(const uint8_t *file, size_t bytes, uint32_t &width, uint32_t &height, Bytes &rgba, std::string &error);   // image.cpp

// ---- files ----
bool read_file(const std::string &path, Bytes &out);                      // paths are UTF-8 with '/'
bool write_file(const std::string &path, const void *data, size_t bytes); // a file is complete from the moment it has its name

extern "C" int cook_main(int argc, char **argv);                          // cook <from> <to>, argv[0] is not looked at

// ---- pack.cpp: what stands behind the program ----
int pack_command(int argc, char **argv);                                  // pack <pack file> <list>, a line each: <name>=<file, or folder*ending>
int unpack_command(int argc, char **argv);                                // unpack <program or pack file> <folder>, for looking into it
int join_command(int argc, char **argv);                                  // join <program> <pack file> <new program>
