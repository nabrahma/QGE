// Any bytes may be a documents/*.doc file. It is read or refused with a line and a sentence, and changing it touches only what was asked.
#include "script/qge_script.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static void expect(bool ok, const char *what) {
    if (ok) return;
    fprintf(stderr, "broken: %s\n", what);
    abort();
}

enum { ROOM = 128 * 1024 };
static DocSet docs;
static char once[ROOM], twice[ROOM];

static void look_at_it(const DocDef *d) {
    expect(d->w > 0 && d->w <= DOC_SIDE_MAX && d->h > 0 && d->h <= DOC_SIDE_MAX && d->page_count > 0 && d->page_count <= DOC_PAGES && d->corner >= 0, "a sheet");
    for (uint32_t i = 0; i < d->item_count; i++) {
        const DocItem *it = &docs.items[d->first_item + i];
        const int32_t right = it->x + it->w, bottom = it->y + it->h;
        expect(it->kind <= DOC_PICTURE && it->flip <= 1 && it->page < d->page_count && it->align <= ALIGN_RIGHT && it->font <= DOC_TYPED && it->underline <= 1, "an item");
        expect(it->x >= 0 && it->x <= d->w && it->y >= 0 && it->y <= d->h && right >= 0 && right <= d->w && bottom >= 0 && bottom <= d->h, "an item lies on its sheet");
        expect(it->text >= docs.strings && it->text + strlen(it->text) < docs.strings + docs.string_bytes, "its text");
        expect(!it->picture[0] || (it->picture >= docs.strings && it->picture + strlen(it->picture) < docs.strings + docs.string_bytes), "its image");
    }
}

// The change is made from the bytes too, so that the seeds are documents and nothing else.
static void change_it(const char *text, size_t size, bool good) {
    static DocPart part;
    char why[WORLD_WHY];
    SceneError error;
    Pcg32 r;
    pcg32_seed(&r, hash_bytes(HASH_START, text, size), 1);
    const uint32_t blocks = doc_blocks(text, size, NULL, 0);
    DocChange c = {.what = (DocChangeKind)pcg32_below(&r, 4), .part = &part};
    c.block = pcg32_below(&r, blocks + 1), c.count = pcg32_below(&r, 3), c.to = pcg32_below(&r, blocks + 2), c.kind = (DocBlockKind)pcg32_below(&r, DOC_BLOCKS);
    uint64_t given = 0;
    DocBlockKind kind = c.kind;
    if (!doc_block(text, size, c.block, &kind, &part, &given, &error)) {
        expect(error.message[0] && !(good && c.block < blocks), "a good document has only good blocks");
        doc_part_start(&part, c.kind);
    } else if (doc_write(text, size, &(DocChange){DOC_SET, .block = c.block, .part = &part, .given = given}, once, sizeof once, why)) {
        // A line without = stops the reading above, so all lines are properties here, and setting them to what they are changes nothing.
        expect(memcmp(once, text, size) == 0, "to set what it is changes nothing");
    }
    if (c.what == DOC_ADD) doc_part_start(&part, c.kind);
    c.given = pcg32_next(&r);
    c.dropped = pcg32_next(&r);
    c.dropped &= pcg32_next(&r);
    const size_t n = doc_write(text, size, &c, once, sizeof once, why);
    if (!n) { expect(why[0] != 0, "a refusal says why"); return; }
    const uint32_t count = c.count ? c.count : 1, now = doc_blocks(once, n, NULL, 0);
    expect(now == (c.what == DOC_ADD ? blocks + 1 : c.what == DOC_REMOVE ? blocks - count : blocks), "so many blocks");
    if (c.what == DOC_ADD) {
        const size_t m = doc_write(once, n, &(DocChange){DOC_REMOVE, .block = c.to}, twice, sizeof twice, why);
        expect(m >= size && m <= size + 2 && memcmp(twice, text, size) == 0, "added and removed, it is the same, at most with the end of its last line");
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
    if (size > ROOM / 2) return 0;
    char *text = malloc(size ? size : 1);                          // of its own size, so that a read past the end is seen
    if (!text) return 0;
    memcpy(text, data, size);
    SceneError error = {0};
    memset(&docs, 0, sizeof docs);
    const bool good = doc_read(&docs, "it", text, size, &error);
    if (good) {
        expect(docs.doc_count == 1 && docs.string_bytes <= DOC_STRINGS, "one document");
        look_at_it(&docs.docs[0]);
    } else {
        uint32_t lines = 1;
        for (size_t i = 0; i < size; i++) lines += text[i] == '\n';
        expect(error.message[0] && strlen(error.message) < sizeof error.message && error.line >= 1 && error.line <= lines, "a mistake has a line and a sentence");
    }
    if (size) change_it(text, size, good);
    free(text);
    return 0;
}
