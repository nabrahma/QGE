// The files that stand behind the program: fonts, shaders, sounds, templates, help. Private to platform, which reads them
// as pack:/name. tools/cook writes them with the code below, so this file and pack.c know nothing but base.
//
//   program | each file, squeezed | PackEntry[count], sorted by name | the names, each with a zero | PackTrailer
//
// Whoever looks for a pack reads the trailer at the very end of the file, or before the signature of a signed Windows program.
// Offsets count from the first packed file.
#ifndef QGE_PLATFORM_PACK_H
#define QGE_PLATFORM_PACK_H
#include "base/base.h"

enum { PACK_VERSION = 1, PACK_MAX_FILES = 4096, PACK_NAME = 256 };   // PACK_NAME: bytes with the zero
#define PACK_GAME "game/main.lua"                          // a program with this file is a finished game, see plat_has_game. tools/cook/export.cpp puts it there
typedef struct {
    uint32_t name, offset;                                 // where it starts, in the names and in the files
    uint32_t packed, bytes;                                // equal: stored as it is
    uint64_t hash;                                         // of the packed bytes
} PackEntry;
typedef struct {
    uint64_t bytes;                                        // of the whole pack with this trailer
    uint64_t hash;                                         // of the entries and the names
    uint32_t count, name_bytes, version;
    char     magic[4];                                     // "QGEP", the last thing in the file
} PackTrailer;
_Static_assert(sizeof(PackEntry) == 24, "PackEntry");
_Static_assert(sizeof(PackTrailer) == 32, "PackTrailer");

typedef struct { const uint8_t *files, *entries; const char *names; uint32_t count; } Pack;   // count 0 = there is none

// Any bytes are safe input for all of these. `file` is a whole program or a pack alone, and has to stay where it is.
const char *pack_open(Pack *p, const void *file, size_t bytes);   // NULL = fine, also when there is no pack; else what is wrong
PackEntry   pack_entry(const Pack *p, uint32_t i);
const char *pack_name(const Pack *p, uint32_t i);
int32_t     pack_find(const Pack *p, const char *name);           // -1 = not in it
uint32_t    pack_first(const Pack *p, const char *start);         // the first name that is not before `start`, by byte value; count = none
bool        pack_read(const Pack *p, uint32_t i, void *dst);      // all .bytes of the entry; false when they are damaged
bool        pack_whole(const Pack *p);                             // none of them is damaged. Looks at every byte
bool        pack_unsqueeze(const void *src, size_t packed, void *dst, size_t bytes);

// ---- writing, not while a game runs ----
// The same input gives the same bytes. Raise PACK_VERSION when that changes.
size_t      pack_squeeze(const void *src, size_t bytes, void *dst);   // 0: it would not get smaller, or there is no memory. dst has room for `bytes`
typedef struct { const char *name; const void *packed; uint32_t packed_bytes, bytes; } PackFile;
size_t      pack_room(const PackFile *files, uint32_t count);
bool        pack_build(const PackFile *files, uint32_t count, void *dst);   // dst has pack_room bytes. false: too many, or a name is out of order
#endif
