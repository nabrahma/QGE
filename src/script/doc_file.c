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
};
static const Prop PAGE_PROPS[] = {
    {"color", PROP_COLOR, P(color), 0, 0, 0, {0}, NULL, "page", "The colour of this page. Left out, it is that of the paper."},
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

#define TABLE(props) {props, sizeof(props) / sizeof *(props)}
const DocBlock DOC_BLOCK[DOC_BLOCKS] = {
    [DOC_TEXT] = {"text", "DocText", "Print that is the same on every paper of this kind.", "text", 2, 3, TABLE(TEXT_PROPS)},
    [DOC_FIELD] = {"field", "DocField", "A place for text that differs from paper to paper. It is empty until qge.set_text fills it.", "field", 0, 3, TABLE(FIELD_PROPS)},
    [DOC_REGION] = {"region", "DocRegion", "A part of the paper that knows when a stamp or a click hits it.", "region", 0, 3, TABLE(REGION_PROPS)},
    [DOC_BOX] = {"box", "DocBox", "A coloured area, or a frame.", "box", 2, 2, TABLE(BOX_PROPS)},
    [DOC_LINE] = {"line", "DocLine", "A line from one place to another.", "line", 3, 2, TABLE(LINE_PROPS)},
    [DOC_PAPER] = {"paper", "Doc", "One kind of paper. It comes first, and once.", NULL, 0, 1, TABLE(PAPER_PROPS)},
    [DOC_PAGE] = {"page", "DocPage", "Another side of the paper, for all that stands below it. qge.set_page turns to it.", NULL, 0, 0, TABLE(PAGE_PROPS)},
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
    if (!doc->name) return refuse_doc(why, DOC_STRINGS_FULL, NULL);
    docs->doc_count++;
    return true;
}

bool doc_page(DocSet *docs, bool first, const DocPart *page, char why[WORLD_WHY]) {
    DocDef *doc = &docs->docs[docs->doc_count - 1];
    if (!first && doc->page_count == DOC_PAGES) return refuse_doc(why, "a document has at most 16 pages", NULL);
    if (!first) doc->page_count++;
    doc->page_color[doc->page_count - 1] = page->color;
    return true;
}

static bool sticks_out(char why[WORLD_WHY], const char *what, int32_t place, int32_t paper, bool down) {
    char is[32], most[32];
    text_put_number(is, sizeof is, (float)place);
    text_put_number(most, sizeof most, (float)paper);
    return refuse_doc(why, what, down ? " at y = " : " at x = ", is, ", outside its paper, which is ", most, down ? " high" : " wide", NULL);
}

bool doc_item(DocSet *docs, DocBlockKind kind, const DocPart *p, char why[WORLD_WHY]) {
    DocDef *doc = &docs->docs[docs->doc_count - 1];
    const bool letters = kind == DOC_TEXT || kind == DOC_FIELD;
    const char *text = kind == DOC_TEXT ? p->text : p->name;
    if (docs->item_count == DOC_ITEM_MAX) return refuse_doc(why, "all documents together have more than 4096 items", NULL);
    DocItem it = {.kind = kind, .x = p->at[0], .y = p->at[1], .w = letters ? p->width : p->size[0], .h = letters ? 0 : p->size[1], .size = letters ? p->letters : 0, .value = p->value,
                  .color = p->color, .edge_color = p->edge_color, .corner = p->corner, .edge = p->edge, .align = p->align, .font = p->font, .underline = p->underline, .page = (uint8_t)(doc->page_count - 1)};
    if (kind == DOC_FIELD) it.edge_color = RULE;                                // of its line, which has no colour of its own
    if (kind == DOC_LINE) it.w = p->to[0] - it.x, it.h = p->to[1] - it.y, it.size = p->width;
    if (it.x > doc->w) return sticks_out(why, "begins", it.x, doc->w, false);
    if (it.y > doc->h) return sticks_out(why, "begins", it.y, doc->h, true);
    if (it.x + it.w > doc->w) return sticks_out(why, "ends", it.x + it.w, doc->w, false);
    const int32_t bottom = it.y + (letters ? it.size : it.h);
    if (bottom > doc->h) return sticks_out(why, "ends", bottom, doc->h, true);
    for (uint32_t i = 0; kind == DOC_FIELD && i < doc->item_count; i++) {       // set_text could not tell them apart
        const DocItem *other = &docs->items[doc->first_item + i];
        if (other->kind == DOC_FIELD && strcmp(other->text, text) == 0) return refuse_doc(why, "this field is already on the document", NULL);
    }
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

static bool read_block(Reading *r, const TextLine *line) {
    char *why = r->error->message;
    if (!finish_block(r)) return false;
    r->block = IN_NOTHING;
    for (int i = 0; i < DOC_BLOCKS; i++)
        if (text_is(line->key, line->key_bytes, DOC_BLOCK[i].head)) r->block = i;
    r->line = line->number;
    if (r->block == IN_NOTHING) return refuse_doc(why, "a document has only [paper], [page], [text], [field], [region], [box] and [line]", NULL) || wrong(r, line->number);
    if (r->block != DOC_PAPER && !r->paper) return refuse_doc(why, "[paper] comes first, with size = 620 300", NULL) || wrong(r, line->number);
    if (r->block == DOC_PAPER && r->paper) return refuse_doc(why, "there is a second [paper]. Another side of the same paper begins with [page]", NULL) || wrong(r, line->number);
    r->paper = true;
    r->seen = 0;
    doc_part_start(&r->part, (DocBlockKind)r->block);
    return true;
}

static bool no_such_property(Reading *r, const TextLine *line) {
    const DocBlock *b = &DOC_BLOCK[r->block];
    const char *names[16];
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

static bool read_property(Reading *r, const TextLine *line) {
    char *why = r->error->message;
    if (r->block == IN_NOTHING) return refuse_doc(why, "[paper] comes first, with size = 620 300", NULL) || wrong(r, line->number);
    const DocBlock *b = &DOC_BLOCK[r->block];
    const int32_t n = prop_find(&b->table, line->key, line->key_bytes);
    if (n < 0) return no_such_property(r, line) || wrong(r, line->number);
    if (r->seen >> n & 1) return refuse_doc(why, "this property was already set in this block", NULL) || wrong(r, line->number);
    r->seen |= 1ull << n;
    const Prop *p = &b->table.props[n];
    PropValue v;
    if (!prop_from_text(p, line->value, line->value_bytes, &v, why)) return wrong(r, line->number);
    if (p->at == offsetof(DocPart, name) && !v.bytes) return refuse_doc(why, "name must not be empty", NULL) || wrong(r, line->number);
    prop_store(p, &r->part, &v);
    if (p->at == offsetof(DocPart, text) && !unescape(r->part.text)) return refuse_doc(why, "a \\ begins \\n, a new line, or \\\\, the sign itself", NULL) || wrong(r, line->number);
    return true;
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

bool doc_read(DocSet *docs, const char *name, const char *text, size_t bytes, SceneError *error) {
    *error = (SceneError){0};
    Reading r = {.docs = docs, .error = error, .name = name, .block = IN_NOTHING};
    const char *at = text, *end = text + bytes;
    if (bytes >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) at += 3;   // the mark that Notepad puts before UTF-8
    TextLine line = {0};
    const char *head = at;
    while (head < end && (blank(*head) || *head == '\n' || *head == '#')) {     // blank lines and remarks may stand above it
        const char *stop = *head == '#' ? memchr(head, '\n', (size_t)(end - head)) : head;
        head = stop ? stop + 1 : end;
    }
    if (!head_ok(head, end) || !text_line(&at, end, &line)) return refuse_doc(error->message, "a document begins with the line: qge document 1", NULL) || wrong(&r, 1);
    while (text_line(&at, end, &line)) {
        if (!line.key) return refuse_doc(error->message, "expected a name, = and a value", NULL) || wrong(&r, line.number);
        if (line.section ? !read_block(&r, &line) : !read_property(&r, &line)) return false;
    }
    if (!r.paper) return refuse_doc(error->message, "[paper] is missing, with size = 620 300", NULL) || wrong(&r, line.number);
    return finish_block(&r);
}

bool doc_name(const char *file, char name[SCRIPT_NAME_MAX + 1]) {
    static const char FOLDER[] = "documents/", ENDING[] = ".doc";
    const size_t bytes = strlen(file), folder = sizeof FOLDER - 1, ending = sizeof ENDING - 1;
    if (bytes <= folder + ending || bytes - folder - ending > SCRIPT_NAME_MAX || memcmp(file, FOLDER, folder) != 0 || memcmp(file + bytes - ending, ENDING, ending + 1) != 0) return false;
    memcpy(name, file + folder, bytes - folder - ending);
    name[bytes - folder - ending] = 0;
    return true;
}
