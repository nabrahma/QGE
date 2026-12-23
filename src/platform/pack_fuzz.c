// Any bytes may stand behind the program, and whatever is squeezed must come out again as it was.
#include "platform/pack.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static void read_all(const uint8_t *file, size_t size) {
    Pack p;
    if (pack_open(&p, file, size)) return;
    for (uint32_t i = 0; i < p.count; i++) {
        PackEntry e = pack_entry(&p, i);
        if (pack_find(&p, pack_name(&p, i)) != (int32_t)i) abort();
        if (e.bytes > 1 << 20) continue;                   // a small file may promise a large one, that only takes time
        void *out = malloc(e.bytes + !e.bytes);
        pack_read(&p, i, out);
        free(out);
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size == 0) return 0;
    int what = data[0] % 3;
    data++, size--;
    if (what == 0) {                                       // a pack, once as it is and once with the hashes repaired
        read_all(data, size);
        PackTrailer t;
        if (size < sizeof t) return 0;
        uint8_t *file = malloc(size), *end = file + size - sizeof t;
        memcpy(file, data, size);
        memcpy(&t, end, sizeof t);
        memcpy(t.magic, "QGEP", 4);
        t.version = PACK_VERSION;
        uint64_t list = (uint64_t)(t.count %= 64) * sizeof(PackEntry) + (t.name_bytes %= 1024);
        if (list <= size - sizeof t) {
            t.bytes = size;
            uint8_t *entries = end - list, *names = end - t.name_bytes;
            uint32_t offset = 0, name = 0;
            for (uint32_t i = 0; i < t.count; i++) {       // the lengths stay as they came
                PackEntry e;
                memcpy(&e, entries + i * sizeof e, sizeof e);
                e.offset = offset;
                e.name = name;
                if (e.packed <= size && offset <= size - sizeof t - list && e.packed <= size - sizeof t - list - offset) e.hash = hash_bytes(HASH_START, file + offset, e.packed);
                offset += e.packed;
                while (name < t.name_bytes && names[name]) name++;
                name++;
                memcpy(entries + i * sizeof e, &e, sizeof e);
            }
            t.hash = hash_bytes(HASH_START, entries, (size_t)list);
            memcpy(end, &t, sizeof t);
            read_all(file, size);
        }
        free(file);
    } else if (what == 1) {                                // squeezed bytes
        if (size < 3) return 0;
        size_t bytes = (size_t)(data[0] | data[1] << 8 | (data[2] & 3) << 16) + 1;
        void *out = malloc(bytes);
        pack_unsqueeze(data + 3, size - 3, out, bytes);
        free(out);
    } else {                                               // there and back
        uint8_t *packed = malloc(size + 1), *out = malloc(size + 1);
        size_t n = pack_squeeze(data, size, packed);
        if (n && (!pack_unsqueeze(packed, n, out, size) || memcmp(out, data, size) != 0)) abort();
        free(packed);
        free(out);
    }
    return 0;
}
