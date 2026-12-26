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
enum { BLOB_VERSION = 4 };                                 // raised when the layout of any blob changes
typedef enum { BLOB_FONT = 1, BLOB_IMAGE = 2, BLOB_SOUND = 3, BLOB_MODEL = 4 } BlobType;   // BLOB_MODEL: assets/model_blob.h
// Then RGBA8 pixels, sRGB, not premultiplied, at gpu_offset. A sheet has columns * rows pictures of the same size: the first
// is at the top left, the next one to its right. An image that is no sheet is a sheet of one. With `packed` the same picture follows
// once more, for the 3D room, as packed_bytes of BC7: sRGB, premultiplied as light, the full size first and then each smaller level.
typedef struct { uint32_t width, height, columns, rows, packed; } ImageBlob;
static inline uint32_t packed_levels(uint32_t w, uint32_t h) {     // down to where the shorter side has one texel, as the GPU's own
    uint32_t n = 1;
    for (uint32_t side = w < h ? w : h; side > 1; side >>= 1) n++;
    return n;
}
static inline size_t packed_bytes(uint32_t w, uint32_t h) {        // 16 for 4 by 4 texels; what sticks out of the picture is stored too
    size_t bytes = 0;
    for (uint32_t n = packed_levels(w, h); n > 0; n--, w >>= 1, h >>= 1) bytes += (size_t)(((w ? w : 1) + 3) / 4) * (((h ? h : 1) + 3) / 4) * 16;
    return bytes;
}
// Then, at gpu_offset, int16 samples, two channels side by side, or packed: a file of base/qoa.h.
typedef struct { uint32_t frames, hz, channels, packed; } SoundBlob;

bool        blob_valid(const void *blob, size_t bytes, BlobType type);     // checks every offset; any bytes are safe input

// A font is checked here from the outside only; text_init checks what is in its cpu part.

enum { MAX_ASSETS = 256 };
bool        assets_init(Arena *level, const char *folder); // where cook wrote its output; false when the arena is too small
Handle      asset_load(const char *name, BlobType type);   // load time: "fonts/noto-sans". 0 when missing or malformed
const void *asset_get(Handle h, size_t *bytes);            // the blob; valid until the next assets_update that swaps it
uint32_t    assets_update(void);                           // once per frame: polls, re-hashes, swaps; returns how many changed
bool        asset_changed(Handle h);                       // by the last assets_update
const char *assets_error(void);                            // why the last load or swap was refused; "" when it was not

// The watcher treats a changed size or time as a hint and trusts only the content hash. A deleted file is no change;
// it is reported when it comes back with other content. It takes 64 KiB from the arena, more when a file is larger.
typedef struct Watcher Watcher;
Watcher    *watcher_create(Arena *a, uint32_t max_files);  // NULL when the arena is too small
int32_t     watcher_add(Watcher *w, const char *path);     // loading time, before you read the file yourself; -1 when full
int32_t     watcher_add_loaded(Watcher *w, const char *path, const void *content, size_t bytes);   // when you have just read it
// Call it once per frame. It never blocks, looks at every file each 100 ms, and returns at most one changed file per call.
uint32_t    watcher_poll(Watcher *w, uint64_t now_ns, int32_t *changed, uint32_t cap);
const void *watcher_content(const Watcher *w, size_t *bytes);   // the new content of the file just returned, until the next poll
int32_t     watcher_refused(const Watcher *w);             // the last file that changed and is too large for its memory: nobody will see it. -1 = none
#endif
