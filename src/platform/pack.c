#include "platform/pack.h"
#include <stdlib.h>
#include <string.h>

// ---- the pack ----
// Everything is copied out with memcpy: behind a program nothing is aligned.
PackEntry pack_entry(const Pack *p, uint32_t i) {
    PackEntry e;
    memcpy(&e, p->entries + i * sizeof e, sizeof e);
    return e;
}
const char *pack_name(const Pack *p, uint32_t i) { return p->names + pack_entry(p, i).name; }

// A signature stands at the very end of a signed Windows program, and its header says where it begins. Whoever signed it filled up to 8
// bytes before that with zeros.
static uint32_t number_at(const uint8_t *from) {
    uint32_t v;
    memcpy(&v, from, sizeof v);
    return v;
}
static size_t bytes_without_signature(const uint8_t *file, size_t bytes) {
    enum { HEADER = 24 + 112 + 5 * 8, SIGNATURE = 24 + 112 + 4 * 8 };           // from "PE" to the end of the fifth directory, and to where that begins
    if (bytes < 64 || memcmp(file, "MZ", 2) != 0) return bytes;
    const size_t pe = number_at(file + 60);
    if (pe > bytes || bytes - pe < HEADER || memcmp(file + pe, "PE\0", 4) != 0 || file[pe + 24] != 0x0B || file[pe + 25] != 2) return bytes;
    const size_t at = number_at(file + pe + SIGNATURE), size = number_at(file + pe + SIGNATURE + 4);
    if (size == 0 || at > bytes || bytes - at != size) return bytes;
    size_t end = at;
    while (end > 0 && at - end < 7 && file[end - 1] == 0) end--;
    return end;
}

const char *pack_open(Pack *p, const void *file, size_t bytes) {
    static const char DAMAGED[] = "the list of the packed files is damaged";
    PackTrailer t;
    *p = (Pack){0};
    bytes = bytes_without_signature(file, bytes);
    if (bytes < sizeof t) return NULL;
    const uint8_t *end = (const uint8_t *)file + bytes - sizeof t;
    memcpy(&t, end, sizeof t);
    if (memcmp(t.magic, "QGEP", 4) != 0) return NULL;
    if (t.version != PACK_VERSION) return "the files were packed by another version of QGE";
    uint64_t list = (uint64_t)t.count * sizeof(PackEntry) + t.name_bytes;
    if (t.count > PACK_MAX_FILES || t.bytes > bytes || t.bytes < sizeof t + list) return DAMAGED;
    uint64_t file_bytes = t.bytes - sizeof t - list;
    Pack found = {.files = end - list - file_bytes, .entries = end - list, .names = (const char *)end - t.name_bytes, .count = t.count};
    if (hash_bytes(HASH_START, found.entries, (size_t)list) != t.hash) return DAMAGED;
    uint64_t name = 0, offset = 0;                         // everything lies behind each other, so there is one way to write a pack
    for (uint32_t i = 0; i < t.count; i++) {
        PackEntry e = pack_entry(&found, i);
        if (e.name != name || e.offset != offset || e.packed > e.bytes || e.bytes > INT32_MAX || e.packed > file_bytes - offset) return DAMAGED;
        const char *text = found.names + name, *zero = memchr(text, 0, (size_t)(t.name_bytes - name));
        if (!zero || zero == text || zero - text >= PACK_NAME) return DAMAGED;
        if (i > 0 && strcmp(pack_name(&found, i - 1), text) >= 0) return DAMAGED;
        name += (uint64_t)(zero - text) + 1;
        offset += e.packed;
    }
    if (name != t.name_bytes || offset != file_bytes) return DAMAGED;
    *p = found;
    return NULL;
}

uint32_t pack_first(const Pack *p, const char *start) {
    uint32_t low = 0, high = p->count;
    while (low < high) {
        uint32_t middle = (low + high) / 2;
        if (strcmp(pack_name(p, middle), start) < 0) low = middle + 1;
        else high = middle;
    }
    return low;
}
int32_t pack_find(const Pack *p, const char *name) {
    uint32_t i = pack_first(p, name);
    return i < p->count && strcmp(pack_name(p, i), name) == 0 ? (int32_t)i : -1;
}

bool pack_whole(const Pack *p) {
    for (uint32_t i = 0; i < p->count; i++) {
        const PackEntry e = pack_entry(p, i);
        if (hash_bytes(HASH_START, p->files + e.offset, e.packed) != e.hash) return false;
    }
    return true;
}

bool pack_read(const Pack *p, uint32_t i, void *dst) {
    PackEntry e = pack_entry(p, i);
    const uint8_t *from = p->files + e.offset;
    if (hash_bytes(HASH_START, from, e.packed) != e.hash) return false;
    if (e.packed != e.bytes) return pack_unsqueeze(from, e.packed, dst, e.bytes);
    if (e.bytes) memcpy(dst, from, e.bytes);
    return true;
}

size_t pack_room(const PackFile *files, uint32_t count) {
    size_t room = sizeof(PackTrailer);
    for (uint32_t i = 0; i < count; i++) room += files[i].packed_bytes + sizeof(PackEntry) + strlen(files[i].name) + 1;
    return room;
}

bool pack_build(const PackFile *files, uint32_t count, void *dst) {
    if (count > PACK_MAX_FILES) return false;
    PackTrailer t = {.bytes = pack_room(files, count), .count = count, .version = PACK_VERSION, .magic = {'Q', 'G', 'E', 'P'}};
    uint64_t offset = 0;
    for (uint32_t i = 0; i < count; i++) {
        size_t n = strlen(files[i].name);
        if (n == 0 || n >= PACK_NAME || (i > 0 && strcmp(files[i - 1].name, files[i].name) >= 0)) return false;
        if (files[i].packed_bytes) memcpy((uint8_t *)dst + offset, files[i].packed, files[i].packed_bytes);
        offset += files[i].packed_bytes;
        t.name_bytes += (uint32_t)n + 1;
    }
    if (offset > UINT32_MAX) return false;
    uint8_t *entries = (uint8_t *)dst + offset, *names = entries + count * sizeof(PackEntry);
    PackEntry e = {0};
    for (uint32_t i = 0; i < count; i++) {
        e.packed = files[i].packed_bytes;
        e.bytes = files[i].bytes;
        e.hash = hash_bytes(HASH_START, files[i].packed, e.packed);
        memcpy(entries + i * sizeof e, &e, sizeof e);
        memcpy(names + e.name, files[i].name, strlen(files[i].name) + 1);
        e.name += (uint32_t)strlen(files[i].name) + 1;
        e.offset += e.packed;
    }
    t.hash = hash_bytes(HASH_START, entries, count * sizeof e + t.name_bytes);
    memcpy(names + t.name_bytes, &t, sizeof t);
    return true;
}

// ---- the squeezed form ----
// Blocks of 64 KiB. First 16 bits for each: its filter. If that is d > 0, every byte of the block is the difference to the
// byte d places before it, which suits pictures and sound. Then the blocks, each with its own two Huffman codes, as bits
// that are taken from the low end of each byte:
//
//   lengths of the codes for literals and match lengths, then for distances: 4 bits each; 15 = 3 to 66 times 0, 6 bits more
//   until the block is full: a literal, or a match length and a distance. Distance 0 = the same as last time
//
// A length or distance is a slot and some plain bits, see `Slot`. Matches look at the filtered bytes of all blocks before.
enum { BLOCK = 64 * 1024, LITERALS = 256, LENGTHS = 32, MAINS = LITERALS + LENGTHS, DISTANCES = 64, MIN_MATCH = 3 };
enum { CODE_BITS = 12, ZEROS = 15, ZEROS_MIN = 3, ZEROS_BITS = 6 };

typedef struct { uint32_t slot, bits, base; } Slot;        // value = base + the next `bits` bits
static Slot slot_of(uint32_t value) {                      // 0, 1, 2, 3, 4-5, 6-7, 8-11, 12-15, 16-23...
    if (value < 4) return (Slot){value, 0, value};
    uint32_t top = 31;
    while (!(value >> top)) top--;
    uint32_t second = value >> (top - 1) & 1;
    return (Slot){2 * top + second, top - 1, (2 | second) << (top - 1)};
}
static Slot slot_at(uint32_t slot) {
    if (slot < 4) return (Slot){slot, 0, slot};
    return (Slot){slot, slot / 2 - 1, (2 | (slot & 1)) << (slot / 2 - 1)};
}

// Canonical codes: shorter ones first, then by symbol. Turned around, because bits come from the low end.
// False when the lengths ask for more codes than there are.
static bool make_codes(const uint8_t *lengths, uint32_t count, uint16_t *codes) {
    uint32_t next = 0;
    for (uint32_t length = 1; length <= CODE_BITS; length++) {
        for (uint32_t i = 0; i < count; i++) {
            if (lengths[i] != length) continue;
            if (next >> length) return false;
            uint32_t turned = 0;
            for (uint32_t b = 0; b < length; b++) turned |= (next >> b & 1) << (length - 1 - b);
            codes[i] = (uint16_t)turned;
            next++;
        }
        next *= 2;
    }
    return true;
}

// ---- reading ----
typedef struct { const uint8_t *at, *end; uint64_t bits; uint32_t count, missing; } Bits;   // missing: bytes read past the end, as zeros

static void refill(Bits *b) {                              // at least 56 bits
    if (b->end - b->at >= 8) {
        uint64_t next;
        memcpy(&next, b->at, 8);
        b->bits |= next << b->count;
        b->at += (63 - b->count) >> 3;
        b->count |= 56;
        return;
    }
    for (; b->count <= 56; b->count += 8) {
        if (b->at < b->end) b->bits |= (uint64_t)*b->at++ << b->count;
        else b->missing++;
    }
}
static uint32_t take(Bits *b, uint32_t count) {
    uint32_t value = (uint32_t)(b->bits & ((1ull << count) - 1));
    b->bits >>= count;
    b->count -= count;
    return value;
}

typedef struct { uint16_t of[1 << CODE_BITS]; } Table;     // symbol * 16 + length of its code; 0 = no such code

static bool read_table(Bits *b, uint32_t count, Table *t) {
    uint8_t lengths[MAINS];
    uint16_t codes[MAINS];
    for (uint32_t i = 0; i < count;) {
        refill(b);
        uint32_t length = take(b, 4), times = 1;
        if (length == ZEROS) times = ZEROS_MIN + take(b, ZEROS_BITS), length = 0;
        if (length > CODE_BITS || times > count - i) return false;
        while (times--) lengths[i++] = (uint8_t)length;
    }
    if (!make_codes(lengths, count, codes)) return false;
    memset(t, 0, sizeof *t);
    for (uint32_t i = 0; i < count; i++)
        for (uint32_t at = codes[i]; lengths[i] && at < 1 << CODE_BITS; at += 1u << lengths[i]) t->of[at] = (uint16_t)(i << 4 | lengths[i]);
    return true;
}

static int32_t symbol(Bits *b, const Table *t) {
    uint32_t found = t->of[b->bits & ((1 << CODE_BITS) - 1)];
    if (!found) return -1;
    take(b, found & 15);
    return (int32_t)(found >> 4);
}

bool pack_unsqueeze(const void *src, size_t packed, void *dst, size_t bytes) {
    const uint8_t *filters = src;
    size_t filter_bytes = (bytes + BLOCK - 1) / BLOCK * 2;
    if (packed < filter_bytes) return false;
    Bits b = {.at = filters + filter_bytes, .end = filters + packed};
    Table mains, distances;
    uint8_t *out = dst;
    uint32_t last = 0;
    for (size_t at = 0, block_end; at < bytes; at = block_end) {
        block_end = bytes - at > BLOCK ? at + BLOCK : bytes;
        if (!read_table(&b, MAINS, &mains) || !read_table(&b, DISTANCES, &distances)) return false;
        while (at < block_end) {
            refill(&b);
            int32_t s = symbol(&b, &mains);
            if (s < 0) return false;
            if (s < LITERALS) { out[at++] = (uint8_t)s; continue; }
            Slot l = slot_at((uint32_t)s - LITERALS);
            size_t length = MIN_MATCH + l.base + take(&b, l.bits);
            refill(&b);
            int32_t d = symbol(&b, &distances);
            if (d < 0) return false;
            Slot far = slot_at((uint32_t)d);
            uint32_t distance = far.base + take(&b, far.bits);
            if (distance == 0) distance = last;
            if (distance == 0 || distance > at || length > block_end - at) return false;
            last = distance;
            for (const uint8_t *from = out + at - distance, *stop = from + length; from < stop;) out[at++] = *from++;
        }
        if (b.missing * 8 > b.count) return false;         // or a cut off file would go on with zeros for ever
    }
    // Everything has to be used up, so there is one length for one content.
    if ((size_t)(b.end - b.at) * 8 + b.count - b.missing * 8 >= 8) return false;
    for (size_t i = 0; i < bytes; i += BLOCK) {
        const uint8_t *f = filters + i / BLOCK * 2;
        size_t d = f[0] | (size_t)f[1] << 8, end = bytes - i > BLOCK ? i + BLOCK : bytes;
        if (d == 0) continue;
        for (size_t at = i > d ? i : d; at < end; at++) out[at] = (uint8_t)(out[at] + out[at - d]);
    }
    return true;
}

// ---- writing ----
typedef struct { uint32_t length, value; } Token;          // length 0: `value` is a literal, else it is a distance, or 0 for the last one again

typedef struct {
    uint8_t *at, *end;
    uint64_t bits;
    uint32_t count;
    bool     full;
} Writer;
static void put(Writer *w, uint32_t value, uint32_t count) {
    w->bits |= (uint64_t)value << w->count;
    for (w->count += count; w->count >= 8; w->count -= 8, w->bits >>= 8) {
        if (w->at == w->end) w->full = true;
        else *w->at++ = (uint8_t)w->bits;
    }
}

// The lengths of a Huffman code, by joining the two rarest again and again. No code may be longer than CODE_BITS: if one
// is, the counts are made more alike and it starts over.
static void code_lengths(const uint32_t *counts, uint32_t count, uint8_t *lengths) {
    uint32_t weight[2 * MAINS], left[MAINS];
    uint16_t parent[2 * MAINS];
    memcpy(left, counts, count * sizeof *left);
    for (;;) {
        uint32_t nodes = count, used = 0, only = 0;
        for (uint32_t i = 0; i < count; i++) if ((weight[i] = left[i]) != 0) used++, only = i;
        memset(lengths, 0, count);
        if (used == 1) lengths[only] = 1;
        if (used <= 1) return;
        for (uint32_t joined = 1; joined < used; joined++) {
            uint32_t a = UINT32_MAX, b = UINT32_MAX;       // the two smallest; of equals the first
            for (uint32_t i = 0; i < nodes; i++) {
                if (!weight[i]) continue;
                if (a == UINT32_MAX || weight[i] < weight[a]) b = a, a = i;
                else if (b == UINT32_MAX || weight[i] < weight[b]) b = i;
            }
            weight[nodes] = weight[a] + weight[b];
            weight[a] = weight[b] = 0;
            parent[a] = parent[b] = (uint16_t)nodes++;
        }
        uint32_t longest = 0;
        for (uint32_t i = 0; i < count; i++) {
            uint32_t length = 0;
            for (uint32_t at = i; left[i] && at != nodes - 1; at = parent[at]) length++;
            lengths[i] = (uint8_t)length;
            if (length > longest) longest = length;
        }
        if (longest <= CODE_BITS) return;
        for (uint32_t i = 0; i < count; i++) if (left[i]) left[i] = left[i] / 2 + 1;
    }
}

static void put_lengths(Writer *w, const uint8_t *lengths, uint32_t count) {
    for (uint32_t i = 0, run; i < count; i += run) {
        for (run = 0; i + run < count && !lengths[i + run] && run < ZEROS_MIN + (1 << ZEROS_BITS) - 1; run++) {}
        if (run < ZEROS_MIN) run = 1, put(w, lengths[i], 4);
        else put(w, ZEROS, 4), put(w, run - ZEROS_MIN, ZEROS_BITS);
    }
}

static void put_block(Writer *w, const Token *tokens, uint32_t count) {
    uint32_t main_counts[MAINS] = {0}, distance_counts[DISTANCES] = {0};
    uint8_t main_lengths[MAINS], distance_lengths[DISTANCES];
    uint16_t main_codes[MAINS] = {0}, distance_codes[DISTANCES] = {0};
    for (uint32_t i = 0; i < count; i++) {
        if (!tokens[i].length) { main_counts[tokens[i].value]++; continue; }
        main_counts[LITERALS + slot_of(tokens[i].length - MIN_MATCH).slot]++;
        distance_counts[slot_of(tokens[i].value).slot]++;
    }
    code_lengths(main_counts, MAINS, main_lengths);
    code_lengths(distance_counts, DISTANCES, distance_lengths);
    make_codes(main_lengths, MAINS, main_codes);
    make_codes(distance_lengths, DISTANCES, distance_codes);
    put_lengths(w, main_lengths, MAINS);
    put_lengths(w, distance_lengths, DISTANCES);
    for (uint32_t i = 0; i < count; i++) {
        const Token *t = &tokens[i];
        if (!t->length) { put(w, main_codes[t->value], main_lengths[t->value]); continue; }
        Slot l = slot_of(t->length - MIN_MATCH), d = slot_of(t->value);
        put(w, main_codes[LITERALS + l.slot], main_lengths[LITERALS + l.slot]);
        put(w, t->length - MIN_MATCH - l.base, l.bits);
        put(w, distance_codes[d.slot], distance_lengths[d.slot]);
        put(w, t->value - d.base, d.bits);
    }
}

// How well a block would do with a filter: the sum of log2 over its bytes, each judged by how often it follows a zero or
// a byte that is not zero. In whole numbers, so that every system chooses the same filter.
static uint32_t log2_q8(uint32_t v) {                      // 256 * log2, off by 9% of a bit at most
    uint32_t top = 31;
    while (!(v >> top)) top--;
    return top * 256 + (uint32_t)(((uint64_t)v << 8 >> top) & 255);
}
static uint64_t cost(const uint8_t *src, size_t at, size_t end, size_t d) {
    uint32_t counts[2][256] = {{0}}, sums[2] = {0};
    uint32_t before = 1;
    for (size_t i = at; i < end; i++) {
        uint8_t v = (uint8_t)(src[i] - (d && i >= d ? src[i - d] : 0));
        counts[before][v]++;
        before = v != 0;
    }
    uint64_t bits = 0;
    for (int k = 0; k < 2; k++) {
        for (int v = 0; v < 256; v++) sums[k] += counts[k][v];
        for (int v = 0; v < 256; v++)
            if (counts[k][v]) bits += (uint64_t)counts[k][v] * (log2_q8(sums[k]) - log2_q8(counts[k][v]));
    }
    return bits;
}
static uint32_t best_filter(const uint8_t *src, size_t at, size_t end) {
    static const uint16_t TRY[] = {1, 2, 3, 4, 8, 12, 16, 24, 28, 36, 256, 512, 1024, 2048, 4096, 8192, 16384};   // sizes of samples, pixels, structs, rows
    uint64_t least = cost(src, at, end, 0);
    uint32_t best = 0;
    for (size_t i = 0; i < sizeof TRY / sizeof *TRY; i++) {
        uint64_t c = cost(src, at, end, TRY[i]);
        if (c < least - least / 32) least = c, best = TRY[i];
    }
    return best;
}

// Finds earlier places with the same bytes: a table of the last place for each hash, and from each place the one before.
enum { HASH_BITS = 16, TRIES = 16, GOOD_ENOUGH = 256 };
typedef struct { const uint8_t *src; int32_t *heads, *before; } Finder;
static uint32_t hash4(const uint8_t *p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v * 2654435761u >> (32 - HASH_BITS);
}
static uint32_t same(const uint8_t *a, const uint8_t *b, uint32_t most) {
    uint32_t n = 0;
    while (n < most && a[n] == b[n]) n++;
    return n;
}
static uint32_t price(uint32_t distance) { return distance ? 6 + slot_of(distance).bits : 2; }   // in bits, more or less

// The match at `at` that saves the most. length 0 = none.
static Token find(const Finder *f, uint32_t at, uint32_t most, uint32_t last, int32_t *saved) {
    Token best = {0};
    *saved = 0;
    if (last && last <= at) {
        uint32_t n = same(f->src + at, f->src + at - last, most);
        if (n >= MIN_MATCH) best = (Token){n, 0}, *saved = (int32_t)(n * 5 - price(0));
    }
    if (most < 4) return best;
    int32_t place = f->heads[hash4(f->src + at)];
    for (int tries = 0; place >= 0 && tries < TRIES && best.length < GOOD_ENOUGH; tries++, place = f->before[place]) {
        if (best.length >= most || f->src[(uint32_t)place + best.length] != f->src[at + best.length]) continue;
        uint32_t n = same(f->src + at, f->src + place, most), distance = at - (uint32_t)place;
        int32_t gain = (int32_t)(n * 5) - (int32_t)price(distance);
        if (n >= 4 && gain > *saved) best = (Token){n, distance}, *saved = gain;
    }
    return best;
}
static void remember(Finder *f, uint32_t at, size_t bytes) {
    if (bytes - at < 4) return;
    uint32_t h = hash4(f->src + at);
    f->before[at] = f->heads[h];
    f->heads[h] = (int32_t)at;
}

size_t pack_squeeze(const void *src, size_t bytes, void *dst) {
    const uint8_t *in = src;
    size_t blocks = (bytes + BLOCK - 1) / BLOCK;
    if (bytes > INT32_MAX || bytes <= blocks * 2) return 0;
    uint8_t *filtered = malloc(bytes);
    Token *tokens = malloc(BLOCK * sizeof *tokens);
    Finder f = {filtered, malloc(sizeof(int32_t) << HASH_BITS), malloc(bytes * sizeof(int32_t))};
    Writer w = {.at = (uint8_t *)dst + blocks * 2, .end = (uint8_t *)dst + bytes, .full = !filtered || !tokens || !f.heads || !f.before};
    if (!w.full) memset(f.heads, 0xFF, sizeof(int32_t) << HASH_BITS);   // -1
    uint32_t last = 0;
    for (size_t start = 0; start < bytes && !w.full; start += BLOCK) {
        uint32_t end = (uint32_t)(bytes - start > BLOCK ? start + BLOCK : bytes), count = 0;
        uint32_t d = best_filter(in, start, end);
        ((uint8_t *)dst)[start / BLOCK * 2] = (uint8_t)d;
        ((uint8_t *)dst)[start / BLOCK * 2 + 1] = (uint8_t)(d >> 8);
        for (size_t i = start; i < end; i++) filtered[i] = (uint8_t)(in[i] - (d && i >= d ? in[i - d] : 0));
        for (uint32_t at = (uint32_t)start; at < end;) {
            int32_t saved, saved_next;
            Token t = find(&f, at, end - at, last, &saved);
            remember(&f, at, end);
            if (t.length && t.length < GOOD_ENOUGH && at + 1 < end) {   // one literal first may lead to a better one
                find(&f, at + 1, end - at - 1, last, &saved_next);
                if (saved_next > saved + 4) t.length = 0;
            }
            if (!t.length) { tokens[count++] = (Token){0, filtered[at++]}; continue; }
            tokens[count++] = t;
            if (t.value) last = t.value;
            for (uint32_t stop = at + t.length; ++at < stop;) remember(&f, at, end);
        }
        put_block(&w, tokens, count);
    }
    if (w.count) put(&w, 0, 8 - w.count);
    free(filtered);
    free(tokens);
    free(f.heads);
    free(f.before);
    return w.full || w.at >= w.end ? 0 : (size_t)(w.at - (uint8_t *)dst);
}
