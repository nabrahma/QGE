// The cook tool turns the files of an artist into blobs (src/assets/assets.h). C++ is allowed only in this folder.
// cook.cpp walks the folders, adds the BlobHeader and stores the result; each cooker below only fills in a payload.
#pragma once
#include <cstdint>
#include <map>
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
bool cook_sound(const Source &source, Cooked &out, std::string &error);   // .wav, .ogg: sound.cpp, a SoundBlob at 48 kHz
bool cook_model(const Source &source, Cooked &out, std::string &error);   // .glb: model.cpp, src/assets/model_blob.h

bool read_picture(const uint8_t *file, size_t bytes, uint32_t &width, uint32_t &height, Bytes &rgba, std::string &error);   // image.cpp
// pack_picture.cpp: packed_bytes of BC7, every level, multiplied by alpha when cut_out. noise: the mean square of what is lost in the full size.
Bytes pack_picture(const Bytes &rgba, uint32_t w, uint32_t h, bool cut_out, double *noise);
extern bool cook_plain;                                                   // models only, and their pictures stay RGBA8: for `qge art` and `qge look`, which have no graphics card
bool worth_packing(uint32_t w, uint32_t h, double noise);                 // image.cpp

bool image_blob(uint32_t side, const Bytes &rgba, Bytes &blob);           // cook.cpp: a square picture as `cook` would write it

// ---- files ----
bool read_file(const std::string &path, Bytes &out);                      // paths are UTF-8 with '/'
bool write_file(const std::string &path, const void *data, size_t bytes); // a file is complete from the moment it has its name

extern "C" int cook_main(int argc, char **argv);                          // cook <from> <to>, argv[0] is not looked at
extern "C" const void *(*cook_letters_file)(size_t *bytes);               // assets/letters/cjk.ttc, asked for only when a game needs it. It stays in memory

// ---- pack.cpp: what stands behind the program ----
int pack_command(int argc, char **argv);                                  // pack <pack file> <list>, a line each: <name>=<file, or folder*ending>
int unpack_command(int argc, char **argv);                                // unpack <program or pack file> <folder>, for looking into it
int join_command(int argc, char **argv);                                  // join <program> <pack file> <new program>
struct Packed { Bytes content, squeezed; };                               // squeezed is empty when that would not be smaller
bool make_pack(std::map<std::string, Packed> &items, Bytes &out, std::string &error);   // the names sorted by byte value, as a map does. It fills in `squeezed`
// Whole or not at all, also when `target` is running: Windows does not let anybody replace a running program, but it lets it get another
// name. May be run like the program `like`. nullptr = fine, else what is wrong.
const char *write_program(const std::string &target, const Bytes &all, const std::string &like);

// ---- export.cpp and program.cpp: a finished game as one program ----
// export <program> <project> <target> <title> <maker> <version> <icon, or ""> <list>: writes the target, and the list of what is in it.
extern "C" int export_main(int argc, char **argv);
struct Dress { std::string title, maker, version, file; Bytes icon; uint32_t side = 0; };   // file: its own name; icon: side * side RGBA8
void shrink(const Bytes &from, uint32_t side, uint32_t to, Bytes &out);   // a square picture, every new pixel the mean of what lies under it. to <= side
// A Windows program without anything behind it gets this name, icon and version, no console, and keeps the resources it had.
// Any other bytes, a Linux program for one, stay as they are. false: `error` says why.
bool dress_program(Bytes &program, const Dress &dress, std::string &error);
