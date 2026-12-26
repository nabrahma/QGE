// Apart from the loader, so that the cook tool can check what it wrote with the same code.
#include "assets/assets.h"
#include "assets/model_blob.h"
#include "base/base.h"
#include <string.h>

enum { IMAGE_SIDE_MAX = 16384, SOUND_HZ = 48000 };

bool blob_valid(const void *blob, size_t bytes, BlobType type) {
    BlobHeader h;
    if (!blob || bytes < sizeof h) return false;
    memcpy(&h, blob, sizeof h);
    if (h.magic != BLOB_MAGIC || h.version != BLOB_VERSION || h.type != (uint32_t)type || h.pad != 0 || h.total_size != bytes) return false;
    // Every size follows from cpu_size and the length, so there is one way to write a blob.
    uint64_t gpu_offset = (sizeof h + (uint64_t)h.cpu_size + BLOB_ALIGN - 1) / BLOB_ALIGN * BLOB_ALIGN;
    if (gpu_offset > bytes || h.gpu_offset != gpu_offset || h.gpu_size != bytes - gpu_offset) return false;
    const uint8_t *payload = (const uint8_t *)blob + sizeof h;
    switch (type) {
    case BLOB_FONT:
        if (h.cpu_size == 0) return false;
        break;
    case BLOB_IMAGE: {
        ImageBlob image;
        if (h.cpu_size != sizeof image) return false;
        memcpy(&image, payload, sizeof image);
        if (image.width == 0 || image.width > IMAGE_SIDE_MAX || image.height == 0 || image.height > IMAGE_SIDE_MAX) return false;
        if (image.columns == 0 || image.rows == 0 || image.width % image.columns != 0 || image.height % image.rows != 0) return false;
        if (image.packed > 1 || h.gpu_size != (uint64_t)image.width * image.height * 4 + (image.packed ? packed_bytes(image.width, image.height) : 0)) return false;
        break;
    }
    case BLOB_SOUND: {
        SoundBlob sound;
        if (h.cpu_size != sizeof sound) return false;
        memcpy(&sound, payload, sizeof sound);
        if (sound.hz != SOUND_HZ || sound.frames == 0 || sound.frames > INT32_MAX || sound.channels < 1 || sound.channels > 2 || sound.packed > 1) return false;
        if (h.gpu_size != (sound.packed ? qoa_bytes(sound.frames, sound.channels) : (uint64_t)sound.frames * sound.channels * sizeof(int16_t))) return false;
        break;
    }
    case BLOB_MODEL:
        if (h.gpu_size != 0 || (uintptr_t)blob % 8 != 0) return false;   // its numbers are read where they lie
        break;
    default: return false;
    }
    if (hash_bytes(HASH_START, payload, bytes - sizeof h) != h.content_hash) return false;   // late: it reads everything
    return type != BLOB_MODEL || model_valid(payload, h.cpu_size);
}
