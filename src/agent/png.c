// Pictures as PNG: deflate with its fixed codes, which needs no second pass and makes a picture of ours 20 to 50 times smaller.
#include "agent/inner.h"
#include <string.h>

enum { WINDOW = 32768, HASH_BITS = 15, LONGEST = 258, TRIES = 24 };
typedef struct { uint8_t *out; size_t used; uint32_t bits, bit_count; } Bits;

static void put_bits(Bits *b, uint32_t value, uint32_t count) {                         // the lowest first
    b->bits |= value << b->bit_count;
    b->bit_count += count;
    for (; b->bit_count >= 8; b->bit_count -= 8, b->bits >>= 8) b->out[b->used++] = (uint8_t)b->bits;
}
static void put_code(Bits *b, uint32_t code, uint32_t count) {                          // Huffman codes stand the other way round
    uint32_t turned = 0;
    for (uint32_t i = 0; i < count; i++) turned |= (code >> i & 1) << (count - 1 - i);
    put_bits(b, turned, count);
}
static void put_symbol(Bits *b, uint32_t s) {              // RFC 1951, 3.2.6
    if (s < 144) put_code(b, 0x30 + s, 8);
    else if (s < 256) put_code(b, 0x190 + s - 144, 9);
    else if (s < 280) put_code(b, s - 256, 7);
    else put_code(b, 0xC0 + s - 280, 8);
}
static void put_match(Bits *b, uint32_t length, uint32_t distance) {
    static const uint16_t LENGTHS[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258, 259};
    static const uint16_t DISTANCES[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    uint32_t i = 0, k = 29;
    while (length >= LENGTHS[i + 1]) i++;
    while (distance < DISTANCES[k]) k--;
    put_symbol(b, 257 + i);
    put_bits(b, length - LENGTHS[i], i < 8 || i == 28 ? 0 : (i - 4) / 4);
    put_code(b, k, 5);
    put_bits(b, distance - DISTANCES[k], k < 4 ? 0 : (k - 2) / 2);
}

static uint32_t hash3(const uint8_t *p) { return ((uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]) * 2654435761u >> (32 - HASH_BITS); }

static size_t deflate(const uint8_t *src, size_t bytes, uint8_t *out) {
    static int64_t head[1 << HASH_BITS], before[WINDOW];   // where these three bytes stood last, and before that
    Bits b = {.out = out};
    memset(head, -1, sizeof head);
    put_bits(&b, 1 | 1 << 1, 3);                           // the last block, with fixed codes
    for (size_t at = 0; at < bytes;) {
        size_t best = 0, from = 0, most = bytes - at < LONGEST ? bytes - at : LONGEST;
        if (most >= 3) {
            int64_t other = head[hash3(src + at)];
            for (int i = 0; i < TRIES && other >= 0 && at - (size_t)other <= WINDOW; i++, other = before[other % WINDOW]) {
                size_t n = 0;
                while (n < most && src[(size_t)other + n] == src[at + n]) n++;
                if (n > best) { best = n; from = (size_t)other; }
                if (n == most) break;
            }
        }
        size_t step = best >= 3 ? best : 1;
        if (best >= 3) put_match(&b, (uint32_t)best, (uint32_t)(at - from));
        else put_symbol(&b, src[at]);
        for (; step; step--, at++) {
            if (at + 3 > bytes) continue;
            uint32_t h = hash3(src + at);
            before[at % WINDOW] = head[h];
            head[h] = (int64_t)at;
        }
    }
    put_symbol(&b, 256);
    put_bits(&b, 0, 7);
    return b.used;
}

static void put_u32(uint8_t *to, uint32_t n) {
    for (int i = 0; i < 4; i++) to[i] = (uint8_t)(n >> (24 - 8 * i));
}
static uint8_t *put_chunk(uint8_t *to, const char *name, size_t bytes) {                // its content is at to + 8 already
    put_u32(to, (uint32_t)bytes);
    memcpy(to + 4, name, 4);
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < bytes + 4; i++) {
        crc ^= to[4 + i];
        for (int k = 0; k < 8; k++) crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320u : 0);
    }
    put_u32(to + 8 + bytes, ~crc);
    return to + 12 + bytes;
}

// Behind the header it says who made it, so that `shot --out` knows which pictures it may replace.
static const char MADE_BY[] = "Software\0qge shot";
enum { MADE_BY_AT = 8 + 12 + 13, MADE_BY_BYTES = sizeof MADE_BY - 1 };
bool png_is_ours(const uint8_t *file, size_t bytes) {
    return bytes > MADE_BY_AT + 8 + MADE_BY_BYTES && memcmp(file + 1, "PNG", 3) == 0 && memcmp(file + MADE_BY_AT + 4, "tEXt", 4) == 0 && memcmp(file + MADE_BY_AT + 8, MADE_BY, MADE_BY_BYTES) == 0;
}

// Behind the picture: its rows, as deflate gets them. Nine bits is the longest code of one byte.
static size_t rows_bytes(uint32_t w, uint32_t h, uint32_t channels) { return ((size_t)w * channels + 1) * h; }
static size_t room(uint32_t w, uint32_t h, uint32_t channels) { return 128 + rows_bytes(w, h, channels) * 9 / 8 + rows_bytes(w, h, channels); }
size_t png_room(uint32_t w, uint32_t h) { return room(w, h, 3); }
size_t png_image_room(uint32_t w, uint32_t h) { return room(w, h, 4); }

static size_t make(const uint8_t *rgba, uint32_t w, uint32_t h, uint32_t channels, uint8_t *out) {
    size_t bytes = rows_bytes(w, h, channels), stride = (size_t)w * channels + 1;
    uint8_t *rows = out + room(w, h, channels) - bytes;
    uint32_t low = 1, high = 0;
    for (uint32_t y = h; y-- > 0;) {                       // from below, so the row above is still what it was
        uint8_t *row = rows + y * stride;
        row[0] = y ? 2 : 0;                                // differences to the row above: flat areas become zeros
        for (uint32_t x = 0; x < w * channels; x++) {
            const uint8_t *p = rgba + ((size_t)y * w + x / channels) * 4 + x % channels;
            row[1 + x] = (uint8_t)(p[0] - (y ? p[-(ptrdiff_t)w * 4] : 0));
        }
    }
    for (size_t i = 0; i < bytes; i++) {                   // Adler-32
        low = (low + rows[i]) % 65521;
        high = (high + low) % 65521;
    }
    static const uint8_t MAGIC[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    memcpy(out, MAGIC, 8);
    uint8_t *at = out + 8;
    put_u32(at + 8, w);
    put_u32(at + 12, h);
    memcpy(at + 16, (const uint8_t[5]){8, channels == 4 ? 6 : 2, 0, 0, 0}, 5);              // eight bits, red green blue, and alpha
    at = put_chunk(at, "IHDR", 13);
    if (channels == 3) {                                   // a picture of an image is not the image: that one belongs to the game, and nothing is written into it
        memcpy(at + 8, MADE_BY, MADE_BY_BYTES);
        at = put_chunk(at, "tEXt", MADE_BY_BYTES);
    }
    at[8] = 0x78;
    at[9] = 0x01;
    size_t packed = deflate(rows, bytes, at + 10);
    put_u32(at + 10 + packed, high << 16 | low);
    at = put_chunk(at, "IDAT", packed + 6);
    at = put_chunk(at, "IEND", 0);
    return (size_t)(at - out);
}
size_t png_write(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *out) { return make(rgba, w, h, 3, out); }
size_t png_image(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *out) { return make(rgba, w, h, 4, out); }
