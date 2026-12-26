// Any bytes may arrive in blob_valid. A blob that it accepts must be readable at every place its sizes name.
#include "assets/assets.h"
#include "base/base.h"
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static void read_all(const uint8_t *blob, size_t size, BlobType type) {
    if (!blob_valid(blob, size, type)) return;
    const BlobHeader *h = (const BlobHeader *)blob;
    volatile uint32_t sum = 0;
    for (uint32_t i = 0; i < h->cpu_size; i++) sum += blob[sizeof *h + i];
    if (type == BLOB_IMAGE) {
        const ImageBlob *image = (const ImageBlob *)(h + 1);
        for (size_t i = 0; i < (size_t)image->width * image->height + (image->packed ? packed_bytes(image->width, image->height) / 4 : 0); i++) sum += ((const uint32_t *)(blob + h->gpu_offset))[i];
    } else if (type == BLOB_SOUND) {
        const SoundBlob *sound = (const SoundBlob *)(h + 1);
        const uint8_t *data = blob + h->gpu_offset;
        QoaReader reader = {0};
        int16_t out[QOA_SLICE][2];
        if (sound->packed) for (uint32_t i = 0; i < sound->frames; i += QOA_SLICE) qoa_slice(&reader, data, sound->channels, i / QOA_SLICE, out), sum += (uint32_t)out[0][0];
        else for (uint32_t i = 0; i < sound->frames * sound->channels; i++) sum += (uint32_t)((const int16_t *)(const void *)data)[i];
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    uint8_t *blob = malloc(size + !size);   // aligned to 16 here, and AddressSanitizer guards its exact end
    memcpy(blob, data, size);
    for (int type = 0; type <= 4; type++) read_all(blob, size, (BlobType)type);
    // Random bytes never have the right hash, so repair what hides the checks behind it.
    if (size >= sizeof(BlobHeader)) {
        BlobHeader h;
        memcpy(&h, blob, sizeof h);
        h.magic = BLOB_MAGIC;
        h.version = BLOB_VERSION;
        h.total_size = (uint32_t)size;
        h.pad = 0;
        h.content_hash = hash_bytes(HASH_START, blob + sizeof h, size - sizeof h);
        memcpy(blob, &h, sizeof h);
        for (int type = 0; type <= 4; type++) read_all(blob, size, (BlobType)type);
    }
    free(blob);
    return 0;
}
