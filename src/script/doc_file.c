// Documents: the tables of their properties, the files documents/<name>.doc, and what they share with game.docs in Lua.
#include "script/script_private.h"
#include <stdarg.h>
#include <string.h>

// ---- the tables ----
#define P(field) offsetof(DocPart, field), sizeof(((DocPart *)0)->field)
#define SIDE DOC_SIDE_MAX
#define INK 0x2B2621FFu
#define TYPED 0x222C4AFFu
#define RULE 0x463C2D2Eu

static const Prop PAPER_PROPS[] = {
    {"size", PROP_PAIR, P(size), 1, SIDE, 10, {0}, NULL, "paper", "Its width and its height. One unit of it is one unit of the desk, which is 1920 by 1080."},
    {"color", PROP_COLOR, P(color), 0, 0, 0, {0xECE3CDFFu}, NULL, "paper", "The colour of the paper."},
    {"corner", PROP_WHOLE, P(corner), 0, 400, 1, {3}, NULL, "paper", "How round its corners are."},
    {"picture", PROP_ASSET, P(picture), 0, 0, 0, {0}, "images", "paper", "An image from assets/images that fills the paper, under everything on it."},
};
static const Prop PAGE_PROPS[] = {
    {"color", PROP_COLOR, P(color), 0, 0, 0, {0}, NULL, "page", "The colour of this page. Left out, it is that of the paper."},
    {"picture", PROP_ASSET, P(picture), 0, 0, 0, {0}, "images", "page", "An image that fills this page. Left out, it is that of the paper."},
};
static const Prop TEXT_PROPS[] = {
    {"at", PROP_PAIR, P(at), 0, SIDE, 10, {0}, NULL, "place", "Where it begins, counted from the top left corner of the paper: right, down. With align and without a width, the middle or the right end of its lines is there."},
    {"size", PROP_WHOLE, P(letters), 1, 512, 2, {28}, NULL, "text", "Of the letters. 28 is easy to read, below 16 only the lens helps."},
    {"text", PROP_TEXT, P(text), 0, 0, 0, {0}, NULL, "text", "What is printed, at most 1023 bytes. \\n begins a new line."},
    {"width", PROP_WHOLE, P(width), 0, SIDE, 10, {0}, NULL, "text", "Lines that are longer break here. 0: they never break."},
    {"color", PROP_COLOR, P(color), 0, 0, 0, {INK}, NULL, "text", "Of the letters. The last two digits make them see-through."},
    {"align", PROP_CHOICE, P(align), 0, 2, 1, {ALIGN_LEFT}, "left|middle|right", "text", "Where each line goes within width. Without a width it goes around its place."},
    {"font", PROP_CHOICE, P(font), 0, 1, 1, {DOC_PLAIN}, "plain|typed", "text", "plain is print. typed is a typewriter: every letter is as wide as the others."},
};
static const Prop FIELD_PROPS[] = {
    {"name", PROP_TEXT, P(name), 0, 0, 0, {0}, NULL, "field", "For qge.set_text. Every field of a document has its own."},
    {"at", PROP_PAIR, P(at), 0, SIDE, 10, {0}, NULL, "place", "Where its text begins, counted from the top left corner of the paper: right, down. With align and without a width, the middle or the right end of its lines is there."},
    {"size", PROP_WHOLE, P(letters), 1, 512, 2, {28}, NULL, "text", "Of the letters. 28 is easy to read, below 16 only the lens helps."},
    {"width", PROP_WHOLE, P(width), 0, SIDE, 10, {0}, NULL, "text", "Lines that are longer break here. 0: they never break."},
    {"color", PROP_COLOR, P(color), 0, 0, 0, {TYPED}, NULL, "text", "Of the letters. The last two digits make them see-through."},
    {"align", PROP_CHOICE, P(align), 0, 2, 1, {ALIGN_LEFT}, "left|middle|right", "text", "Where each line goes within width. Without a width it goes around its place."},
    {"font", PROP_CHOICE, P(font), 0, 1, 1, {DOC_PLAIN}, "plain|typed", "text", "plain is print. typed is a typewriter: every letter is as wide as the others."},
    {"underline", PROP_YES_NO, P(underline), 0, 1, 1, {0}, NULL, "text", "A thin line below it, also while it is empty. It is as long as width."},
    {"example", PROP_TEXT, P(text), 0, 0, 0, {0}, NULL, "field", "What the Document screen writes there, so that one sees how much room a text needs. The game never shows it. At most 155 bytes."},
};
static const Prop REGION_PROPS[] = {
    {"name", PROP_TEXT, P(name), 0, 0, 0, {0}, NULL, "region", "What on_stamp and on_click get as region. Several may have the same name."},
    {"at", PROP_PAIR, P(at), 0, SIDE, 10, {0}, NULL, "place", "Its top left corner, counted from that of the paper: right, down."},
    {"size", PROP_PAIR, P(size), 1, SIDE, 10, {0}, NULL, "place", "Its width and its height."},
    {"value", PROP_WHOLE, P(value), -2147483648.0f, 2147483648.0f, 1, {0}, NULL, "region", "A number for the rules, which on_stamp and on_click get with it."},
    {"underline", PROP_YES_NO, P(underline), 0, 1, 1, {1}, NULL, "region", "A thin line below it, as on a form. Nothing else of a region is to be seen."},
    {"color", PROP_COLOR, P(color), 0, 0, 0, {RULE}, NULL, "region", "Of that line."},
};
static const Prop BOX_PROPS[] = {
    {"at", PROP_PAIR, P(at), 0, SIDE, 10, {0}, NULL, "place", "Its top left corner, counted from that of the paper: right, down."},
    {"size", PROP_PAIR, P(size), 1, SIDE, 10, {0}, NULL, "place", "Its width and its height."},
    {"color", PROP_COLOR, P(color), 0, 0, 0, {RULE}, NULL, "look", "What fills it. With 00 at the end only the edge is to be seen."},
    {"corner", PROP_WHOLE, P(corner), 0, 400, 1, {0}, NULL, "look", "How round its corners are."},
    {"edge", PROP_WHOLE, P(edge), 0, 100, 1, {0}, NULL, "look", "How wide the line around it is, inside of its size. 0: there is none."},
    {"edge_color", PROP_COLOR, P(edge_color), 0, 0, 0, {INK}, NULL, "look", "Of the line around it."},
};
static const Prop LINE_PROPS[] = {
    {"at", PROP_PAIR, P(at), 0, SIDE, 10, {0}, NULL, "place", "Where it begins, counted from the top left corner of the paper: right, down."},
    {"to", PROP_PAIR, P(to), 0, SIDE, 10, {0}, NULL, "place", "Where it ends, counted in the same way."},
    {"width", PROP_WHOLE, P(width), 1, 400, 1, {2}, NULL, "look", "How wide it is."},
    {"color", PROP_COLOR, P(color), 0, 0, 0, {INK}, NULL, "look", "Its colour. The last two digits make it see-through."},
};
static const Prop PICTURE_PROPS[] = {
    {"at", PROP_PAIR, P(at), 0, SIDE, 10, {0}, NULL, "place", "Its top left corner, counted from that of the paper: right, down."},
    {"size", PROP_PAIR, P(size), 1, SIDE, 10, {0}, NULL, "place", "Its width and its height. The image is stretched to it."},
    {"picture", PROP_ASSET, P(picture), 0, 0, 0, {0}, "images", "picture", "An image from assets/images."},
    {"name", PROP_TEXT, P(name), 0, 0, 0, {0}, NULL, "picture", "For qge.set_picture, which gives one paper another image here. Every picture with a name has its own."},
    {"frame", PROP_WHOLE, P(frame), 0, 4095, 1, {0}, NULL, "picture", "Which picture of a sheet, counted from 0, left to right and then down. zoe@4x2.png is a sheet of 4 by 2."},
    {"flip", PROP_YES_NO, P(flip), 0, 1, 1, {0}, NULL, "look", "Mirrors it, left to right."},
    {"color", PROP_COLOR, P(color), 0, 0, 0, {0xFFFFFFFFu}, NULL, "look", "Multiplies its colours: white leaves them alone. The last two digits make it see-through."},
    {"corner", PROP_WHOLE, P(corner), 0, 400, 1, {0}, NULL, "look", "How round its corners are."},
};

enum { DOC_PROPS_MAX = 16 };                                       // of one block; the test of the tables looks at it
#define TABLE(props) {props, sizeof(props) / sizeof *(props)}
const DocBlock DOC_BLOCK[DOC_BLOCKS] = {
    [DOC_TEXT] = {"text", "DocText", "Print that is the same on every paper of this kind.", "text", 2, 3, TABLE(TEXT_PROPS)},
    [DOC_FIELD] = {"field", "DocField", "A place for text that differs from paper to paper. It is empty until qge.set_text fills it.", "field", 0, 3, TABLE(FIELD_PROPS)},
    [DOC_REGION] = {"region", "DocRegion", "A part of the paper that knows when a stamp or a click hits it.", "region", 0, 3, TABLE(REGION_PROPS)},
    [DOC_BOX] = {"box", "DocBox", "A coloured area, or a frame.", "box", 2, 2, TABLE(BOX_PROPS)},
    [DOC_LINE] = {"line", "DocLine", "A line from one place to another.", "line", 3, 2, TABLE(LINE_PROPS)},
    [DOC_PICTURE] = {"picture", "DocPicture", "An image, such as a photo or a coat of arms. With a name the game can change it on every paper: qge.set_picture.", "picture", 2, 2, TABLE(PICTURE_PROPS)},
    [DOC_PAPER] = {"paper", "Doc", "One kind of paper.", NULL, 0, 1, TABLE(PAPER_PROPS)},
    [DOC_PAGE] = {"page", "DocPage", "Another side of the paper, as in a booklet. qge.set_page turns to it.", NULL, 0, 0, TABLE(PAGE_PROPS)},
};

// ---- messages. Lists of texts end with NULL ----
static bool refuse_doc(char why[WORLD_WHY], ...) {
    va_list list;
    va_start(list, why);
    uint32_t at = 0;
    for (const char *part; (part = va_arg(list, const char *)) != NULL;)
        for (; *part && at < WORLD_WHY - 1; part++) why[at++] = *part;
    va_end(list);
    why[at] = 0;
    return false;
}

void doc_part_start(DocPart *part, DocBlockKind kind) {
    memset(part, 0, sizeof *part);
    prop_defaults(&DOC_BLOCK[kind].table, part);
}

// ---- filling a set. Every `why` is written without the place ----
const char *docs_keep(DocSet *docs, const char *text, size_t bytes) {
    if (DOC_STRINGS - docs->string_bytes < bytes + 1) return NULL;
    char *kept = memcpy(docs->strings + docs->string_bytes, text, bytes);
    kept[bytes] = 0;
    docs->string_bytes += (uint32_t)bytes + 1;
    return kept;
}

static bool keep_picture(DocSet *docs, const DocPart *part, const char **out) {      // false: no room. NULL when there is none
    if (!part->picture[0]) return true;
    docs->pictures = true;
    return (*out = docs_keep(docs, part->picture, strlen(part->picture))) != NULL;
}

bool doc_begin(DocSet *docs, const char *name, bool in_lua, const DocPart *paper, char why[WORLD_WHY]) {
    const uint32_t hash = hash_name(name);
    for (uint32_t i = 0; i < docs->doc_count; i++) {
        const DocDef *d = &docs->docs[i];
        if (d->hash != hash) continue;
        if (strcmp(d->name, name) != 0) return refuse_doc(why, "please rename it, the engine cannot tell its name from another one", NULL);
        return refuse_doc(why, "there is a document \"", name, d->in_lua && !in_lua ? "\" in game.docs of main.lua, too. Keep one of them" : "\" already", NULL);
    }
    if (docs->doc_count == DOC_MAX) return refuse_doc(why, "there are more than 128 documents", NULL);
    DocDef *doc = &docs->docs[docs->doc_count];
    *doc = (DocDef){.name = docs_keep(docs, name, strlen(name)), .hash = hash, .in_lua = in_lua, .w = paper->size[0], .h = paper->size[1], .first_item = docs->item_count,
                    .page_count = 1, .color = paper->color, .corner = paper->corner};
    if (!doc->name || !keep_picture(docs, paper, &doc->picture)) return refuse_doc(why, DOC_STRINGS_FULL, NULL);
    docs->doc_count++;
    return true;
}

bool doc_page(DocSet *docs, bool first, const DocPart *page, char why[WORLD_WHY]) {
    DocDef *doc = &docs->docs[docs->doc_count - 1];
    if (!first && doc->page_count == DOC_PAGES) return refuse_doc(why, "a document has at most 16 pages", NULL);
    if (!first) doc->page_count++;
    doc->page_color[doc->page_count - 1] = page->color;
    return keep_picture(docs, page, &doc->page_picture[doc->page_count - 1]) || refuse_doc(why, DOC_STRINGS_FULL, NULL);
}

static bool sticks_out(char why[WORLD_WHY], const char *what, int32_t place, int32_t paper, bool down) {
    char is[32], most[32];
    text_put_number(is, sizeof is, (float)place);
    text_put_number(most, sizeof most, (float)paper);
    return refuse_doc(why, what, down ? " at y = " : " at x = ", is, ", outside its paper, which is ", most, down ? " high" : " wide", NULL);
}

uint16_t doc_key(DocBlockKind kind, const char *name) {
    const uint32_t name_of = hash_name(name), h = kind == DOC_PICTURE ? name_of * 0x9E3779B1u + 1 : name_of;       // saves hold these numbers
    return (uint16_t)(h ^ h >> 16);
}

bool doc_item(DocSet *docs, DocBlockKind kind, const DocPart *p, char why[WORLD_WHY]) {
    DocDef *doc = &docs->docs[docs->doc_count - 1];
    const bool letters = kind == DOC_TEXT || kind == DOC_FIELD;
    const char *text = kind == DOC_TEXT ? p->text : p->name;
    if (docs->item_count == DOC_ITEM_MAX) return refuse_doc(why, "all documents together have more than 4096 items", NULL);
    DocItem it = {.kind = kind, .x = p->at[0], .y = p->at[1], .w = letters ? p->width : p->size[0], .h = letters ? 0 : p->size[1], .size = letters ? p->letters : 0, .value = p->value,
                  .color = p->color, .edge_color = p->edge_color, .corner = p->corner, .edge = p->edge, .align = p->align, .font = p->font, .underline = p->underline, .page = (uint8_t)(doc->page_count - 1), .frame = p->frame, .flip = p->flip, .picture = ""};
    if (kind == DOC_FIELD) it.edge_color = RULE;                                // of its line, which has no colour of its own
    if (kind == DOC_LINE) it.w = p->to[0] - it.x, it.h = p->to[1] - it.y, it.size = p->width;
    if (it.x > doc->w) return sticks_out(why, "begins", it.x, doc->w, false);
    if (it.y > doc->h) return sticks_out(why, "begins", it.y, doc->h, true);
    if (it.x + it.w > doc->w) return sticks_out(why, "ends", it.x + it.w, doc->w, false);
    const int32_t bottom = it.y + (letters ? it.size : it.h);
    if (bottom > doc->h) return sticks_out(why, "ends", bottom, doc->h, true);
    if (kind == DOC_FIELD && strlen(p->text) > SCRIPT_TEXT_MAX) return refuse_doc(why, "example is longer than 155 bytes, and qge.set_text takes no more", NULL);
    if (kind == DOC_PICTURE && !p->picture[0] && !text[0]) return refuse_doc(why, "a picture needs picture = and the name of an image, or a name of its own for qge.set_picture", NULL);
    for (uint32_t i = 0; (kind == DOC_FIELD || (kind == DOC_PICTURE && text[0])) && i < doc->item_count; i++) {       // set_text and set_picture could not tell them apart
        const DocItem *other = &docs->items[doc->first_item + i];
        if (other->kind != DOC_FIELD && (other->kind != DOC_PICTURE || !other->text[0])) continue;
        if (other->kind == kind && strcmp(other->text, text) == 0) return refuse_doc(why, kind == DOC_FIELD ? "this field is already on the document" : "there is a picture with this name on the document already", NULL);
        // A paper keeps what the game wrote under a short number made of the name, and once in 65,536 two names have the same.
        if (doc_key(other->kind, other->text) == doc_key(kind, text)) return refuse_doc(why, "by bad luck QGE cannot tell the name ", text, " from ", other->text, ", which is on this document, too. Another name helps", NULL);
    }
    if (kind == DOC_PICTURE && !keep_picture(docs, p, &it.picture)) return refuse_doc(why, DOC_STRINGS_FULL, NULL);
    it.text = docs_keep(docs, text, strlen(text));
    if (!it.text) return refuse_doc(why, DOC_STRINGS_FULL, NULL);
    docs->items[docs->item_count++] = it;
    doc->item_count++;
    return true;
}

void docs_sort(DocSet *docs) {                                     // by name: the files come after those in Lua
    for (uint32_t i = 1; i < docs->doc_count; i++) {
        const DocDef one = docs->docs[i];
        uint32_t to = i;
        for (; to > 0 && strcmp(docs->docs[to - 1].name, one.name) > 0; to--) docs->docs[to] = docs->docs[to - 1];
        docs->docs[to] = one;
    }
}


// ---- files ----
typedef struct {
    DocSet     *docs;
    SceneError *error;
    const char *name;
    int         block;                                             // DocBlockKind of the block we are in, or IN_NOTHING
    uint32_t    line;                                              // where it began
    uint64_t    seen;                                              // properties in it
    bool        paper, page;                                       // there was one
    DocPart     part;
} Reading;
enum { IN_NOTHING = -1 };
static const char BLOCK_NAMES[] = "a document has only [paper], [page], [text], [field], [picture], [region], [box] and [line]";
static const char NO_VALUE[] = "expected a name, = and a value";

static bool wrong(Reading *r, uint32_t line) {                     // the message is there already
    r->error->line = line ? line : 1;
    return false;
}

// \n is a new line and \\ the sign itself: a text is one line in the file.
static bool unescape(char *text) {
    char *to = text;
    for (const char *from = text; *from; from++) {
        if (*from != '\\') { *to++ = *from; continue; }
        from++;
        if (*from != 'n' && *from != '\\') return false;
        *to++ = *from == 'n' ? '\n' : '\\';
    }
    *to = 0;
    return true;
}

static bool finish_block(Reading *r) {
    if (r->block == IN_NOTHING) return true;
    char *why = r->error->message;
    const DocBlock *b = &DOC_BLOCK[r->block];
    for (uint32_t i = 0; i < b->needed; i++)
        if (!(r->seen >> i & 1)) return refuse_doc(why, "[", b->head, "] needs a line with ", b->table.props[i].name, " = ...", NULL) || wrong(r, r->line);
    bool ok;
    if (r->block == DOC_PAPER) ok = doc_begin(r->docs, r->name, false, &r->part, why);
    else if (r->block == DOC_PAGE) {
        ok = doc_page(r->docs, !r->page && r->docs->docs[r->docs->doc_count - 1].item_count == 0, &r->part, why);      // the first side may have its heading, too
        r->page = true;
    } else ok = doc_item(r->docs, (DocBlockKind)r->block, &r->part, why);
    return ok || wrong(r, r->line);
}

static int block_named(const TextLine *head) {
    for (int i = 0; i < DOC_BLOCKS; i++)
        if (text_is(head->key, head->key_bytes, DOC_BLOCK[i].head)) return i;
    return IN_NOTHING;
}

static bool read_block(Reading *r, const TextLine *line) {
    char *why = r->error->message;
    if (!finish_block(r)) return false;
    r->block = block_named(line);
    r->line = line->number;
    if (r->block == IN_NOTHING) return refuse_doc(why, BLOCK_NAMES, NULL) || wrong(r, line->number);
    if (r->block != DOC_PAPER && !r->paper) return refuse_doc(why, "[paper] comes first, with size = 620 300", NULL) || wrong(r, line->number);
    if (r->block == DOC_PAPER && r->paper) return refuse_doc(why, "there is a second [paper]. Another side of the same paper begins with [page]", NULL) || wrong(r, line->number);
    r->paper = true;
    r->seen = 0;
    doc_part_start(&r->part, (DocBlockKind)r->block);
    return true;
}

static bool no_such_property(Reading *r, const TextLine *line) {
    const DocBlock *b = &DOC_BLOCK[r->block];
    const char *names[DOC_PROPS_MAX] = {0};
    char name[40], all[WORLD_WHY];
    size_t used = 0;
    uint32_t bytes = 0;
    for (; bytes < line->key_bytes && bytes < sizeof name - 1 && line->key[bytes] > ' ' && line->key[bytes] < 127; bytes++) name[bytes] = line->key[bytes];
    name[bytes] = 0;
    for (uint32_t i = 0; i < b->table.count; i++) names[i] = b->table.props[i].name;
    const int32_t near = nearest_word(name, bytes, names, b->table.count);
    if (near >= 0) return refuse_doc(r->error->message, "[", b->head, "] has no ", name, ". Did you mean ", names[near], "?", NULL);
    for (uint32_t i = 0; i < b->table.count; i++) {
        const char *between = i == 0 ? "" : i + 1 == b->table.count ? " and " : ", ";
        const size_t n = strlen(between), m = strlen(names[i]);
        memcpy(all + used, between, n);
        memcpy(all + used + n, names[i], m);
        used += n + m;
    }
    all[used] = 0;
    return refuse_doc(r->error->message, "[", b->head, "] has no ", name, ", only ", all, NULL);
}

// The one place that turns what a line says into a value.
static bool take_value(const Prop *p, const char *text, uint32_t bytes, DocPart *part, char why[WORLD_WHY]) {
    PropValue v;
    if (!prop_from_text(p, text, bytes, &v, why)) return false;
    if (p->at == offsetof(DocPart, name) && !v.bytes) return refuse_doc(why, "name must not be empty", NULL);
    prop_store(p, part, &v);
    return p->at != offsetof(DocPart, text) || unescape(part->text) || refuse_doc(why, "a \\ begins \\n, a new line, or \\\\, the sign itself", NULL);
}

static bool read_property(Reading *r, const TextLine *line) {
    char *why = r->error->message;
    if (r->block == IN_NOTHING) return refuse_doc(why, "[paper] comes first, with size = 620 300", NULL) || wrong(r, line->number);
    const DocBlock *b = &DOC_BLOCK[r->block];
    const int32_t n = prop_find(&b->table, line->key, line->key_bytes);
    if (n < 0) return no_such_property(r, line) || wrong(r, line->number);
    if (r->seen >> n & 1) return refuse_doc(why, "this property was already set in this block", NULL) || wrong(r, line->number);
    r->seen |= 1ull << n;
    return take_value(&b->table.props[n], line->value, line->value_bytes, &r->part, why) || wrong(r, line->number);
}

// The first line. It is neither a [section] nor a name and a value, so text_line only says that it is there.
static bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }
static bool head_ok(const char *at, const char *end) {
    static const char HEAD[] = "qge document 1";
    while (at < end && (blank(*at) || *at == '\n')) at++;
    if ((size_t)(end - at) < sizeof HEAD - 1 || memcmp(at, HEAD, sizeof HEAD - 1) != 0) return false;
    at += sizeof HEAD - 1;
    while (at < end && blank(*at)) at++;
    return at == end || *at == '\n';
}

static const char *after_mark(const char *text, size_t bytes) {      // the one that Notepad puts before UTF-8
    return bytes >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0 ? text + 3 : text;
}

bool doc_read(DocSet *docs, const char *name, const char *text, size_t bytes, SceneError *error) {
    *error = (SceneError){0};
    Reading r = {.docs = docs, .error = error, .name = name, .block = IN_NOTHING};
    const char *at = after_mark(text, bytes), *end = text + bytes;
    TextLine line = {0};
    const char *head = at;
    while (head < end && (blank(*head) || *head == '\n' || *head == '#')) {     // blank lines and remarks may stand above it
        const char *stop = *head == '#' ? memchr(head, '\n', (size_t)(end - head)) : head;
        head = stop ? stop + 1 : end;
    }
    if (!head_ok(head, end) || !text_line(&at, end, &line)) return refuse_doc(error->message, "a document begins with the line: qge document 1", NULL) || wrong(&r, 1);
    while (text_line(&at, end, &line)) {
        if (!line.key) return refuse_doc(error->message, NO_VALUE, NULL) || wrong(&r, line.number);
        if (line.section ? !read_block(&r, &line) : !read_property(&r, &line)) return false;
    }
    if (!r.paper) return refuse_doc(error->message, "[paper] is missing, with size = 620 300", NULL) || wrong(&r, line.number);
    return finish_block(&r);
}

// ---- changing a file ----
typedef struct {
    size_t   from;                                                 // where what belongs to it begins: blank lines and remarks above its head
    size_t   head, body;                                           // its [head], and what follows that line
    size_t   end;                                                  // behind its last line
    uint32_t line;
    int      kind;                                                 // or IN_NOTHING
} Block;

static bool blank_line(const char *text, size_t from, size_t to) {
    while (from < to && (blank(text[from]) || text[from] == '\n')) from++;
    return from == to;
}
static size_t line_end(const char *text, size_t from, size_t bytes) {
    const char *stop = memchr(text + from, '\n', bytes - from);
    return stop ? (size_t)(stop - text) + 1 : bytes;
}
// Remarks right below a block are part of it when a blank line follows them, otherwise they speak of the next one.
static size_t border(const char *text, size_t from, size_t to, bool last) {
    for (size_t at = from, next; at < to; at = next)
        if (next = line_end(text, at, to), blank_line(text, at, next)) return at;
    return last ? to : from;
}

// The nth block. Of the number behind the last one: where a new one can begin. False: there are not so many. *count: how many there are.
static bool find_block(const char *text, size_t bytes, uint32_t n, Block *out, uint32_t *count) {
    const char *at = after_mark(text, bytes), *end = text + bytes;
    TextLine line = {0};
    size_t done = 0;                                               // behind the last line that says something
    uint32_t found = 0;
    bool inside = false;
    *out = (Block){0};
    while (text_line(&at, end, &line)) {
        if (line.section) {
            size_t start = (size_t)(line.key - text);
            while (start > done && text[start - 1] != '\n') start--;
            if (found == n) *out = (Block){border(text, done, start, false), start, (size_t)(at - text), (size_t)(at - text), line.number, block_named(&line)};
            inside = found++ == n;
        }
        done = (size_t)(at - text);
        if (inside) out->end = done;
    }
    if (count) *count = found;
    if (found == n) out->from = out->end = border(text, done, bytes, true);
    return n < found;
}

uint32_t doc_blocks(const char *text, size_t bytes, DocBlockKind *kinds, uint32_t cap) {
    const char *at = after_mark(text, bytes), *end = text + bytes;
    TextLine line = {0};
    uint32_t found = 0;
    while (text_line(&at, end, &line)) {
        if (!line.section) continue;
        const int kind = block_named(&line);
        if (found < cap) kinds[found] = kind == IN_NOTHING ? DOC_BLOCKS : (DocBlockKind)kind;
        found++;
    }
    return found;
}

bool doc_block(const char *text, size_t bytes, uint32_t block, DocBlockKind *kind, DocPart *part, uint64_t *given, SceneError *error) {
    Block b;
    *error = (SceneError){0};
    if (!find_block(text, bytes, block, &b, NULL)) return refuse_doc(error->message, "the document has not so many parts", NULL);
    Reading r = {.error = error, .block = b.kind, .line = b.line};
    if (b.kind == IN_NOTHING) return refuse_doc(error->message, BLOCK_NAMES, NULL) || wrong(&r, b.line);
    doc_part_start(&r.part, (DocBlockKind)b.kind);
    const char *at = text + b.body;
    for (TextLine line = {.number = b.line}; text_line(&at, text + b.end, &line);)
        if (!line.key) return refuse_doc(error->message, NO_VALUE, NULL) || wrong(&r, line.number);
        else if (!read_property(&r, &line)) return false;
    *kind = (DocBlockKind)b.kind;
    *part = r.part;
    *given = r.seen;
    error->line = b.line;
    return true;
}

uint32_t doc_parts(const char *text, size_t bytes, DocBlockKind *kinds, DocPart *parts, uint64_t *given, uint32_t *lines, uint32_t cap) {
    const char *at = after_mark(text, bytes), *end = text + bytes;
    TextLine line = {0};
    SceneError error;
    Reading r = {.error = &error, .block = IN_NOTHING};
    uint32_t found = 0;
    while (text_line(&at, end, &line)) {
        if (line.section) {
            if (found == cap || (r.block = block_named(&line)) == IN_NOTHING) return 0;
            kinds[found] = (DocBlockKind)r.block;
            lines[found] = line.number;
            given[found] = r.seen = 0;
            doc_part_start(&parts[found++], (DocBlockKind)r.block);
            r.line = line.number;
        } else if (found) {
            if (!line.key || !read_property(&r, &line)) return 0;
            const Prop *p = &DOC_BLOCK[r.block].table.props[prop_find(&DOC_BLOCK[r.block].table, line.key, line.key_bytes)];
            const PropValue v = prop_load(p, &r.part);
            prop_store(p, &parts[found - 1], &v);
            given[found - 1] = r.seen;
        }
    }
    return found;
}

typedef struct { char *text; size_t used, cap; const char *line_end; } Out;      // used may pass cap: then it did not fit
static void put(Out *o, const char *text, size_t bytes) {
    if (o->used <= o->cap && bytes <= o->cap - o->used) memcpy(o->text + o->used, text, bytes);
    else o->used = o->cap + 1;
    if (o->used <= o->cap) o->used += bytes;
}
static void put_text(Out *o, const char *text) { put(o, text, strlen(text)); }
static void put_line_end(Out *o) {                                 // unless a line just ended
    if (o->used && o->used <= o->cap && o->text[o->used - 1] != '\n') put_text(o, o->line_end);
}

enum { VALUE_TEXT = 2 * SCRIPT_LINE_MAX + 72 };
// What stands behind the = for this value. It is read again in the way of a file, so nothing is written that could not be read.
static bool value_text(const Prop *p, const DocPart *part, char out[VALUE_TEXT], DocPart *again, char why[WORLD_WHY]) {
    const PropValue v = prop_load(p, part);
    if (p->at == offsetof(DocPart, text)) {
        char *to = out;
        for (const char *from = part->text; *from; from++) {
            if (*from == '\n' || *from == '\\') *to++ = '\\', *to++ = *from == '\n' ? 'n' : '\\';
            else *to++ = *from;
        }
        *to = 0;
    } else prop_to_text(p, &v, out, VALUE_TEXT);
    return take_value(p, out, (uint32_t)strlen(out), again, why);
}
static void put_property(Out *o, const Prop *p, const char *value) {
    put_text(o, p->name);
    put_text(o, " = ");
    put_text(o, value);
}

static bool set_properties(Out *o, const char *text, size_t bytes, const Block *b, const DocChange *c, char why[WORLD_WHY]) {
    const PropTable *table = &DOC_BLOCK[b->kind].table;
    char value[VALUE_TEXT];
    DocPart now, then;
    struct { size_t from, value, value_end, to; } lines[DOC_PROPS_MAX] = {0};      // where the file says each of them; to 0 = it does not
    const char *at = text + b->body;
    for (TextLine line = {0}; text_line(&at, text + b->end, &line);) {
        const int32_t n = line.key && line.value ? prop_find(table, line.key, line.key_bytes) : -1;
        if (n < 0 || lines[n].to) continue;
        size_t from = (size_t)(line.key - text);
        while (from > b->body && text[from - 1] != '\n') from--;
        lines[n].from = from, lines[n].value = (size_t)(line.value - text), lines[n].value_end = lines[n].value + line.value_bytes, lines[n].to = (size_t)(at - text);
    }
    // A property that has no line yet gets one behind that of the nearest one before it in the table, or below the head.
    size_t copied = 0;
    for (size_t place = b->body;;) {                              // from line to line, as they stand in the file
        for (uint32_t n = 0; n < table->count; n++) {
            const Prop *p = &table->props[n];
            size_t behind = b->body;
            for (uint32_t k = 0; k < n; k++)
                if (lines[k].to) behind = lines[k].to;
            if (lines[n].to || !((c->given & ~c->dropped) >> n & 1) || behind != place) continue;
            if (!value_text(p, c->part, value, &then, why)) return false;
            put(o, text + copied, place - copied);
            copied = place;
            const bool open = o->used && o->used <= o->cap && o->text[o->used - 1] != '\n';       // the file ends without the end of a line, and does so again
            if (open) put_text(o, o->line_end);
            put_property(o, p, value);
            if (!open) put_text(o, o->line_end);
        }
        size_t next = SIZE_MAX;
        uint32_t which = 0;
        for (uint32_t n = 0; n < table->count; n++)
            if (lines[n].to > place && lines[n].to < next) next = lines[n].to, which = n;
        if (next == SIZE_MAX) break;
        const Prop *p = &table->props[which];
        place = next;
        if (c->dropped >> which & 1) {
            if (which < DOC_BLOCK[b->kind].needed) return refuse_doc(why, "[", DOC_BLOCK[b->kind].head, "] needs ", p->name, NULL);
            put(o, text + copied, lines[which].from - copied);
            copied = place;
        } else if (c->given >> which & 1) {
            if (!value_text(p, c->part, value, &then, why)) return false;
            char nothing[WORLD_WHY];
            const bool same = take_value(p, text + lines[which].value, (uint32_t)(lines[which].value_end - lines[which].value), &now, nothing)
                              && memcmp((const char *)&now + p->at, (const char *)&then + p->at, p->kind == PROP_TEXT ? strlen((const char *)&then + p->at) + 1 : p->bytes) == 0;
            if (same) continue;                                    // #fff8 0 and the like stay as somebody wrote them
            put(o, text + copied, lines[which].value - copied);
            put_text(o, value);
            copied = lines[which].value_end;
        }
    }
    put(o, text + copied, bytes - copied);
    return true;
}

static bool add_block(Out *o, const DocChange *c, char why[WORLD_WHY]) {
    const DocBlock *b = &DOC_BLOCK[c->kind];
    char value[VALUE_TEXT];
    DocPart again;
    put_line_end(o);
    put_text(o, o->line_end);
    put_text(o, "[");
    put_text(o, b->head);
    put_text(o, "]");
    put_text(o, o->line_end);
    for (uint32_t n = 0; n < b->table.count; n++) {
        if (n >= b->needed && !(c->given >> n & 1)) continue;
        if (!value_text(&b->table.props[n], c->part, value, &again, why)) return false;
        put_property(o, &b->table.props[n], value);
        put_text(o, o->line_end);
    }
    return true;
}

size_t doc_write(const char *text, size_t bytes, const DocChange *c, char *out, size_t cap, char why[WORLD_WHY]) {
    const char *first_end = memchr(text, '\n', bytes);
    Out o = {out, 0, cap, first_end && first_end > text && first_end[-1] == '\r' ? "\r\n" : "\n"};
    const uint32_t count = c->count ? c->count : 1;
    Block block, to, behind;
    uint32_t blocks = 0;
    if (c->what != DOC_ADD && !find_block(text, bytes, c->block, &block, &blocks)) return refuse_doc(why, "the document has not so many parts", NULL);
    if ((c->what == DOC_ADD || c->what == DOC_MOVE) && !find_block(text, bytes, c->to, &to, &blocks) && c->to != blocks) return refuse_doc(why, "the document has not so many parts", NULL);
    if (c->what == DOC_REMOVE || c->what == DOC_MOVE) {
        if (count > blocks - c->block) return refuse_doc(why, "the document has not so many parts", NULL);
        find_block(text, bytes, c->block + count, &behind, NULL);
    }
    if ((c->what == DOC_ADD && c->kind == DOC_PAPER) || (c->what != DOC_SET && (c->what == DOC_ADD ? c->to : c->block) == 0) || (c->what == DOC_MOVE && c->to == 0))
        return refuse_doc(why, "[paper] comes first, and once", NULL);
    switch (c->what) {
    case DOC_SET:
        if (block.kind == IN_NOTHING) return refuse_doc(why, BLOCK_NAMES, NULL);
        if (!set_properties(&o, text, bytes, &block, c, why)) return 0;
        break;
    case DOC_ADD:
        put(&o, text, to.from);
        if (!add_block(&o, c, why)) return 0;
        put(&o, text + to.from, bytes - to.from);
        break;
    case DOC_REMOVE:
        put(&o, text, block.from);
        put(&o, text + behind.from, bytes - behind.from);
        break;
    case DOC_MOVE: {
        const bool stays = c->to >= c->block && c->to <= c->block + count, up = c->to < c->block;
        const size_t first = up ? to.from : block.from, middle = up ? block.from : behind.from, last = up ? behind.from : to.from;       // two parts that change places
        if (stays) { put(&o, text, bytes); break; }
        put(&o, text, first);
        put(&o, text + middle, last - middle);
        put_line_end(&o);
        put(&o, text + first, middle - first);
        put(&o, text + last, bytes - last);
        break;
    }
    }
    if (o.used > cap) return refuse_doc(why, "the document is too large", NULL);
    return o.used;
}

bool doc_name(const char *file, char name[SCRIPT_NAME_MAX + 1]) {
    static const char FOLDER[] = "documents/", ENDING[] = ".doc";
    const size_t bytes = strlen(file), folder = sizeof FOLDER - 1, ending = sizeof ENDING - 1;
    if (bytes <= folder + ending || bytes - folder - ending > SCRIPT_NAME_MAX || memcmp(file, FOLDER, folder) != 0 || memcmp(file + bytes - ending, ENDING, ending + 1) != 0) return false;
    memcpy(name, file + folder, bytes - folder - ending);
    name[bytes - folder - ending] = 0;
    return true;
}
