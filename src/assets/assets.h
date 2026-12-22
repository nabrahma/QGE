// Cooked files: relocatable blobs, validated before use, behind handles that survive a reload.
// tools/cook writes them; docs in tools/cook/README.md.
#ifndef QGE_ASSETS_H
#define QGE_ASSETS_H
#include "base/base.h"

typedef struct {
    uint32_t magic, type, version, total_size;
    uint64_t content_hash;                                 // of everything after the header
    uint32_t cpu_size, gpu_offset, gpu_size, pad;
} BlobHeader;
_Static_assert(sizeof(BlobHeader) == 40, "BlobHeader");
typedef int32_t Rel;                                       // offset from this field's own address, 0 = null
static inline const void *rel_get(const Rel *r) { return *r ? (const char *)r + *r : NULL; }

enum { BLOB_MAGIC = 0x42454751, BLOB_ALIGN = 16 };         // "QGEB"
typedef enum { BLOB_FONT = 1, BLOB_IMAGE = 2, BLOB_SOUND = 3 } BlobType;
typedef struct { uint32_t width, height; } ImageBlob;      // then RGBA8 pixels, not premultiplied, at gpu_offset
typedef struct { uint32_t frames, hz; } SoundBlob;         // then int16 mono samples at gpu_offset

bool        blob_valid(const void *blob, size_t bytes, BlobType type);     // checks every offset; any bytes are safe input

bool        assets_init(Arena *level, const char *folder); // where cook wrote its output
Handle      asset_load(const char *name, BlobType type);   // load time: "fonts/noto-sans". 0 when missing or malformed
const void *asset_get(Handle h, size_t *bytes);            // the blob; valid until the next assets_update that swaps it
uint32_t    assets_update(void);                           // once per frame: polls, re-hashes, swaps; returns how many changed
bool        asset_changed(Handle h);                       // by the last assets_update

// The watcher treats a changed size or time as a hint and trusts only the content hash.
typedef struct Watcher Watcher;
Watcher    *watcher_create(Arena *a, uint32_t max_files);
int32_t     watcher_add(Watcher *w, const char *path);     // -1 when full
uint32_t    watcher_poll(Watcher *w, uint64_t now_ns, int32_t *changed, uint32_t cap);   // non-blocking; every 100 ms at most
#endif
