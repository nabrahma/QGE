// An open document: its text as the sheet that the game would show, its undo, and everything one can do with what is on it. The text in
// the tab is the truth. A change is a list of DocChanges that is tried on a copy of the text; the sheet, the list and the inspector are
// read from that copy, so nothing on the screen can say something else than the file will. The picture and the mouse are in ed_sheet.c.
#include "editor/ed.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TEXT_ROOM = TAB_CAP, MOST_PAPER_CHANGES = 2 * PAPER_BLOCKS };
static const char HEAD_OF_ALL[] = "qge document 1\n[paper]\nsize = 8192 8192\n";                // for blocks that stand alone, as in the clipboard

bool ed_is_paper(const char *path) {
    char name[SCRIPT_NAME_MAX + 1];
    return doc_name(path, name);
}
bool ed_as_sheet(const Tab *t) { return t->paper && !t->as_text; }

// ---- memory: most projects of a room have no document, so nothing is taken before the first one is opened ----
static bool ready(Editor *e) {
    PaperView *v = &e->paper;
    if (v->block) return true;
    const size_t bytes = sizeof(DocSet) + sizeof(DeskState) + 3 * TEXT_ROOM + PAPER_BLOCKS * (sizeof(DocBlockKind) + 2 * sizeof(DocPart) + sizeof(uint64_t) + 9)
        + MOST_PAPER_CHANGES * sizeof(DocChange) + 16 * TYPED_CAP + (512 << 10);
    v->block = plat_allocate(bytes);
    if (!v->block) return false;
    Arena a = arena_make(v->block, bytes);
    v->docs = PUSH_ARRAY(&a, DocSet, 1);
    v->desk = PUSH_ARRAY(&a, DeskState, 1);
    for (int i = 0; i < 3; i++) v->texts[i] = arena_push(&a, TEXT_ROOM, 16);
    v->kinds = PUSH_ARRAY(&a, DocBlockKind, PAPER_BLOCKS);
    v->parts = PUSH_ARRAY(&a, DocPart, PAPER_BLOCKS);
    v->edits = PUSH_ARRAY(&a, DocPart, PAPER_BLOCKS);
    v->given = PUSH_ARRAY(&a, uint64_t, PAPER_BLOCKS);
    v->lines = PUSH_ARRAY(&a, uint32_t, PAPER_BLOCKS);
    v->item_of = PUSH_ARRAY(&a, uint32_t, PAPER_BLOCKS);
    v->page_of = PUSH_ARRAY(&a, uint8_t, PAPER_BLOCKS);
    v->changes = PUSH_ARRAY(&a, DocChange, MOST_PAPER_CHANGES);
    if (!v->changes || !doc_init(&v->typed, &a, TYPED_CAP)) {
        plat_free(v->block);
        *v = (PaperView){0};
        return false;
    }
    v->nearer = 4;
    v->hot_handle = -1;
    return true;
}
void ed_paper_close(Editor *e) {
    if (e->paper.block) plat_free(e->paper.block);
    e->paper = (PaperView){0};
}
bool ed_paper_tab(Editor *e, Tab *t) {
    if (t->paper) return true;
    t->paper = ready(e) ? plat_allocate(sizeof(PaperTab)) : NULL;
    if (!t->paper) return false;
    memset(t->paper, 0, sizeof *t->paper);
    return true;
}
void ed_paper_forget(Editor *e, Tab *t) {
    if (!t->paper) return;
    if (strcmp(e->paper.path, t->path) == 0) e->paper.path[0] = 0, e->paper.ahead = false;
    plat_free(t->paper);
    t->paper = NULL;
}

// ---- the sheet of a text ----
static void lay_it_down(PaperView *v, uint32_t page) {     // on a desk of its own, with the examples written into its fields
    const char *why;
    memset(v->desk, 0, sizeof *v->desk);
    v->desk->next_id = 1;                                  // 0 is no paper
    const int32_t id = desk_add_paper(v->desk, v->docs, v->docs->docs[0].name, 0, 0, 0, &why);
    if (id <= 0) return;
    if (page) desk_set_page(v->desk, v->docs, id, (int32_t)page + 1, &why);
    for (uint32_t i = 1; i < v->count; i++)
        if (v->kinds[i] == DOC_FIELD && v->page_of[i] == page && v->parts[i].text[0]) desk_set_text(v->desk, v->docs, id, v->parts[i].name, v->parts[i].text, &why);
}

static bool read_text(PaperView *v, const char *path, const char *text, size_t bytes) {
    char name[SCRIPT_NAME_MAX + 1];
    DocSet *d = v->docs;
    d->doc_count = d->item_count = d->stamp_count = d->string_bytes = 0;
    d->pictures = false;
    v->error = (SceneError){0};
    if (!doc_name(path, name) || !doc_read(d, name, text, bytes, &v->error)) return false;
    v->count = doc_parts(text, bytes, v->kinds, v->parts, v->given, v->lines, PAPER_BLOCKS);
    v->page_count = d->docs[0].page_count;
    uint32_t page = 0, item = d->docs[0].first_item;
    memset(v->page_head, 0, sizeof v->page_head);
    v->page_from[0] = 1;
    for (uint32_t i = 0; i < v->count; i++) {
        if (v->kinds[i] == DOC_PAGE) {                     // the first side may have its heading, too
            if (i > 1) v->page_to[page++] = i;
            v->page_head[page] = i, v->page_from[page] = i + 1;
        }
        v->page_of[i] = (uint8_t)page;
        v->item_of[i] = v->kinds[i] < DOC_PAPER ? item++ : 0;
    }
    v->page_to[page] = v->count;
    return true;
}

static void clamp_chosen(PaperView *v, PaperTab *t) {      // the text is another one than it was
    uint32_t kept = 0;
    if (t->page >= v->page_count) t->page = v->page_count - 1;
    for (uint32_t i = 0; i < t->chosen_count; i++)
        if (t->chosen[i] && t->chosen[i] < v->count && v->page_of[t->chosen[i]] == t->page && (t->chosen_count == 1 || v->kinds[t->chosen[i]] != DOC_PAGE)) t->chosen[kept++] = t->chosen[i];            // the heading of a page only alone
    t->chosen_count = kept;
}

static void nothing_held(PaperView *v) {
    v->hand = SHEET_FREE;
    v->editing = false;
    v->typing = v->carried = v->pressed = 0;
    v->typed_new = v->typed_focus = v->typed_wrong = false;
    v->dragged = v->row_press = v->page_dragged = 0;
    v->guide[0].on = v->guide[1].on = false;
    v->label[0] = 0;
    v->hot = 0, v->hot_handle = -1;
}

PaperTab *ed_paper_open(Editor *e) {
    Tab *t = ed_tab(e);
    return t ? t->paper : NULL;
}
PaperView *ed_paper(Editor *e) {
    PaperView *v = &e->paper;
    Tab *t = ed_tab(e);
    if (!t || !t->paper || !v->block) return NULL;
    if (strcmp(v->path, t->path) != 0 || v->version != t->doc.version) {
        ed_copy(v->path, sizeof v->path, t->path);
        v->version = t->doc.version;
        v->ahead = false;
        nothing_held(v);                                   // whatever the mouse was holding is something else now
        v->bytes = t->doc.length < TEXT_ROOM ? t->doc.length : 0;
        memcpy(v->texts[0], t->doc.text, v->bytes);
        v->broken = !read_text(v, v->path, v->texts[0], v->bytes);
        if (!v->broken) clamp_chosen(v, t->paper), lay_it_down(v, t->paper->page);
    }
    return v->broken ? NULL : v;
}

// ---- changing: ed_paper_new, any changes, try, and when the hand lets go, done ----
void ed_paper_new(PaperView *v) { v->change_count = 0; }
DocChange *ed_paper_change(PaperView *v, DocChangeKind what) {
    static DocChange spare;
    static DocPart spare_part;
    // Moves and removals have no values, so there are never more parts than blocks.
    const bool full = v->change_count >= MOST_PAPER_CHANGES || ((what == DOC_SET || what == DOC_ADD) && v->change_count >= PAPER_BLOCKS);
    DocChange *c = full ? &spare : &v->changes[v->change_count];
    *c = (DocChange){.what = what, .count = 1, .part = full ? &spare_part : what == DOC_SET || what == DOC_ADD ? &v->edits[v->change_count] : NULL};
    if (!full) v->change_count++;
    return c;
}
void ed_paper_set(PaperView *v, uint32_t block, const char *prop, const PropValue *value) {
    const PropTable *table = &DOC_BLOCK[v->kinds[block]].table;
    const int32_t n = prop_find(table, prop, (uint32_t)strlen(prop));
    if (n < 0) return;
    DocChange *c = NULL;
    for (uint32_t i = v->change_count; i-- > 0 && !c;)     // one change has all properties of a block
        if (v->changes[i].what != DOC_SET) break;
        else if (v->changes[i].block == block) c = &v->changes[i];
    if (!c) {
        c = ed_paper_change(v, DOC_SET);
        c->block = block;
        *(DocPart *)(uintptr_t)c->part = v->parts[block];
    }
    if (value) {
        prop_store(&table->props[n], (DocPart *)(uintptr_t)c->part, value);
        c->given |= 1ull << n, c->dropped &= ~(1ull << n);
    } else c->dropped |= 1ull << n, c->given &= ~(1ull << n);
}
uint64_t ed_doc_given(DocBlockKind kind, const char *words) {
    const PropTable *table = &DOC_BLOCK[kind].table;
    uint64_t bits = 0;
    for (const char *at = words; *at;) {
        const size_t n = strcspn(at, " ");
        const int32_t prop = prop_find(table, at, (uint32_t)n);
        if (prop >= 0) bits |= 1ull << prop;
        at += n;
        while (*at == ' ') at++;
    }
    return bits;
}

static void begin(Editor *e, PaperView *v, const PaperTab *t) {
    if (v->ahead) return;
    v->was[0] = t->page;
    v->was_count = t->chosen_count + 1;
    memcpy(v->was + 1, t->chosen, t->chosen_count * sizeof *t->chosen);
    v->said = e->status_count;
}

bool ed_paper_try(Editor *e) {
    PaperView *v = ed_paper(e);
    Tab *t = ed_tab(e);
    if (!v) return false;
    begin(e, v, t->paper);
    const char *from = t->doc.text;
    size_t bytes = t->doc.length;
    int to = 1;                                            // texts[0] stays until it has gone well
    SceneError why = {0};
    bool ok = bytes < TEXT_ROOM;
    if (!v->change_count && ok) memcpy(v->texts[to], from, bytes), from = v->texts[to];
    for (uint32_t i = 0; i < v->change_count && ok; i++) {
        bytes = doc_write(from, bytes, &v->changes[i], v->texts[to], TEXT_ROOM - 1, why.message);
        ok = bytes > 0;
        from = v->texts[to];
        to = 3 - to;
    }
    if (ok && read_text(v, v->path, from, bytes)) {
        const int last = from == v->texts[1] ? 1 : 2;
        char *old = v->texts[0];
        v->texts[0] = v->texts[last], v->texts[last] = old;
        v->bytes = bytes;
        v->ahead = true;
        if (t->paper->page >= v->page_count) t->paper->page = v->page_count - 1;
        lay_it_down(v, t->paper->page);
        return true;
    }
    if (ok) why = v->error;
    read_text(v, v->path, v->texts[0], v->bytes);
    v->error = why;
    return false;
}

static void as_before(Editor *e, PaperView *v) {           // the view, while something is tried: changes are counted from the text of the tab
    if (!v->ahead) return;
    v->bytes = ed_tab(e)->doc.length;
    memcpy(v->texts[0], ed_tab(e)->doc.text, v->bytes);
    read_text(v, v->path, v->texts[0], v->bytes);
}

void ed_paper_refuse(Editor *e) {
    char text[WORLD_WHY + 40];
    ed_text(text, sizeof text, "Not changed: %s", e->paper.error.message[0] ? e->paper.error.message : "that is not possible");
    ed_status(e, SAY_BAD, text);
}

void ed_paper_back(Editor *e) {
    PaperView *v = &e->paper;
    PaperTab *t = ed_paper_open(e);
    if (!t || !v->ahead) return;
    t->page = v->was[0];
    t->chosen_count = v->was_count - 1;
    memcpy(t->chosen, v->was + 1, t->chosen_count * sizeof *t->chosen);
    v->path[0] = 0;
    ed_paper(e);
}

bool ed_paper_done(Editor *e, const char *format, ...) {
    PaperView *v = &e->paper;
    Tab *t = ed_tab(e);
    if (!v->ahead || !t || !t->paper) return true;
    char what[CHANGE_NAME];
    va_list list;
    va_start(list, format);
    vsnprintf(what, sizeof what, format, list);
    va_end(list);
    for (size_t n = strlen(what); n && (what[n - 1] & 0x80); n--)                 // a name that was cut in the middle of a letter
        if ((what[n - 1] & 0xC0) == 0xC0) what[n - 1] = 0;
    for (char *c = what; *c; c++)
        if (*c == '\n') *c = ' ';
    e->awake = 3;
    if (v->bytes == t->doc.length && memcmp(v->texts[0], t->doc.text, v->bytes) == 0) {                                      // it came back to where it was: no step
        v->ahead = false;
        return true;
    }
    if (!ed_replace_text(&t->doc, v->texts[0], (uint32_t)v->bytes)) {
        ed_paper_back(e);
        ed_status(e, SAY_BAD, "Not changed: the file of this document would be larger than 128 KiB");
        return false;
    }
    v->ahead = false;
    v->version = t->doc.version;
    v->pressed = v->row_press = 0;                         // whatever is still under a button that is held has another number now
    clamp_chosen(v, t->paper);
    uint32_t now[PAPER_BLOCKS + 1];
    now[0] = t->paper->page;
    memcpy(now + 1, t->paper->chosen, t->paper->chosen_count * sizeof *now);
    ed_steps_add(&t->paper->steps, t->doc.steps[t->doc.step_now - 1].group, what, v->was, v->was_count, now, t->paper->chosen_count + 1);
    if (v->said == e->status_count) {
        what[0] = (char)(what[0] - 32);
        ed_status(e, SAY_NOTE, what);
        ed_copy(e->status_tab, sizeof e->status_tab, t->path);
    }
    return true;
}

void ed_paper_settle(Editor *e) {
    PaperView *v = &e->paper;
    if (!v->block || !ed_paper_open(e) || strcmp(v->path, ed_tab(e)->path) != 0) return;
    if (v->editing) ed_paper_edited(e);
    else if (v->carried) ed_paper_back(e);
    else if (v->typing) ed_typing_ends(e, true);
    else if (v->ahead) ed_paper_done(e, "changed the paper");
    nothing_held(v);
}

// ---- who is chosen ----
bool ed_paper_chosen(const PaperTab *t, uint32_t block) {
    for (uint32_t i = 0; i < t->chosen_count; i++)
        if (t->chosen[i] == block) return true;
    return false;
}
void ed_paper_choose(Editor *e, uint32_t block, bool add) {
    PaperTab *t = ed_paper_open(e);
    const PaperView *v = &e->paper;
    if (!t) return;
    if (!add || (t->chosen_count && v->kinds[t->chosen[0]] == DOC_PAGE) || (block && v->kinds[block] == DOC_PAGE)) t->chosen_count = 0;
    if (!block) return;
    for (uint32_t i = 0; i < t->chosen_count; i++)
        if (t->chosen[i] == block) {
            memmove(&t->chosen[i], &t->chosen[i + 1], (t->chosen_count - i - 1) * sizeof *t->chosen);
            t->chosen_count--;
            return;
        }
    if (t->chosen_count < PAPER_BLOCKS) t->chosen[t->chosen_count++] = block;
    e->paper.show_row = block;
}
void ed_paper_page(Editor *e, uint32_t page) {
    PaperTab *t = ed_paper_open(e);
    PaperView *v = ed_paper(e);
    if (!v || page >= v->page_count || page == t->page) return;
    ed_paper_settle(e);
    t->page = page;
    t->chosen_count = 0;
    lay_it_down(v, page);
}

// ---- how something is called, and where it is ----
void ed_paper_name(const PaperView *v, uint32_t block, char *out, size_t cap) {
    const DocPart *p = &v->parts[block];
    switch (v->kinds[block]) {
    case DOC_TEXT: {
        char line[40];
        ed_copy(line, sizeof line, p->text);
        line[strcspn(line, "\n")] = 0;
        if (!line[0]) ed_copy(out, cap, "empty text");
        else ed_text(out, cap, strlen(line) < strlen(p->text) ? "%s\xE2\x80\xA6" : "%s", line);
        break;
    }
    case DOC_FIELD:
    case DOC_REGION: ed_copy(out, cap, p->name); break;
    case DOC_PICTURE: ed_copy(out, cap, p->name[0] ? p->name : ed_file_name(p->picture)); break;
    case DOC_PAGE: ed_text(out, cap, "page %u", v->page_of[block] + 1u); break;
    case DOC_BOX: case DOC_LINE: case DOC_PAPER: case DOC_BLOCKS: ed_copy(out, cap, DOC_BLOCK[v->kinds[block]].head); break;
    }
}
void ed_paper_look(const PaperView *v, uint32_t block, const char **icon, uint32_t *color) {
    static const char *const ICONS[DOC_BLOCKS] = {[DOC_TEXT] = ICON_TYPE, [DOC_FIELD] = ICON_TEXT_CURSOR_INPUT, [DOC_REGION] = ICON_STAMP, [DOC_BOX] = ICON_SQUARE, [DOC_LINE] = ICON_MINUS,
                                                  [DOC_PICTURE] = ICON_IMAGE, [DOC_PAPER] = ICON_FILE, [DOC_PAGE] = ICON_BOOK_OPEN};
    *icon = ICONS[v->kinds[block]];
    *color = v->kinds[block] == DOC_FIELD ? UI_BLUE : v->kinds[block] == DOC_REGION ? UI_GREEN : UI_DIM;
}

static const TextRun *run_of(const PaperView *v, uint32_t block) {
    const DocPart *p = &v->parts[block];
    return p->text[0] ? text_layout_aligned(p->font == DOC_TYPED ? FONT_CODE : FONT_TEXT, p->text, (float)p->letters, (float)p->width, p->align) : NULL;
}
void ed_paper_box(const PaperView *v, uint32_t block, bool ink, int32_t out[4]) {
    const DocPart *p = &v->parts[block];
    const int32_t x = p->at[0], y = p->at[1];
    if (v->kinds[block] == DOC_PAPER || v->kinds[block] == DOC_PAGE) {
        out[0] = out[1] = 0, out[2] = v->parts[0].size[0], out[3] = v->parts[0].size[1];
    } else if (v->kinds[block] == DOC_LINE) {
        out[0] = x < p->to[0] ? x : p->to[0], out[1] = y < p->to[1] ? y : p->to[1];
        out[2] = x > p->to[0] ? x : p->to[0], out[3] = y > p->to[1] ? y : p->to[1];
    } else if (v->kinds[block] == DOC_TEXT || v->kinds[block] == DOC_FIELD) {
        out[0] = x, out[1] = y, out[2] = x + p->width, out[3] = y + p->letters;
        if (!ink) return;
        const TextRun *run = run_of(v, block);
        const float high = (float)p->letters * 1.36f;      // of a line of the font
        const int32_t wide = p->width ? p->width : run ? (int32_t)ceilf(run->width) : v->kinds[block] == DOC_FIELD ? p->letters * 5 : p->letters;
        if (!p->width) out[0] = x - (int32_t)((float)wide * 0.5f * (float)p->align);
        out[2] = out[0] + wide;
        out[3] = y + (int32_t)ceilf(run ? run->height : high);
    } else out[0] = x, out[1] = y, out[2] = x + p->size[0], out[3] = y + p->size[1];
}
bool ed_paper_fits(const PaperView *v, uint32_t block) {   // on the paper, within its width, and on one line when that has a rule below it
    const DocPart *p = &v->parts[block];
    const TextRun *run = v->kinds[block] == DOC_FIELD || v->kinds[block] == DOC_TEXT ? run_of(v, block) : NULL;
    if (!run) return true;
    const float left = p->width ? (float)p->at[0] : (float)p->at[0] - run->width * 0.5f * (float)p->align;
    if (left < -0.5f || left + run->width > (float)v->parts[0].size[0] + 0.5f || (float)p->at[1] + run->height > (float)v->parts[0].size[1] + 0.5f) return false;
    return (!p->width || run->width <= (float)p->width + 0.5f) && !(p->underline && run->line_count > 1);
}

// ---- adding ----
static bool taken(const PaperView *v, uint32_t ours, DocBlockKind kind, const char *name) {
    for (uint32_t i = 1; i < v->count; i++)
        if (i != ours && v->kinds[i] == kind && strcmp(v->parts[i].name, name) == 0) return true;
    for (uint32_t i = 0; i < v->change_count; i++)         // and among those that come with it
        if (v->changes[i].what == DOC_ADD && v->changes[i].kind == kind && strcmp(v->changes[i].part->name, name) == 0) return true;
    return false;
}
// qge.set_text and qge.set_picture know a field and a picture by its name, so there is one of each. "name" becomes "name2".
static void own_name(const PaperView *v, uint32_t ours, DocBlockKind kind, char name[SCRIPT_NAME_MAX + 1]) {
    if ((kind != DOC_FIELD && kind != DOC_PICTURE) || !name[0]) return;
    char base[SCRIPT_NAME_MAX + 1], end[16];
    ed_copy(base, sizeof base, name);
    size_t n = strlen(base);
    while (n > 1 && base[n - 1] >= '0' && base[n - 1] <= '9') n--;
    uint32_t number = base[n] ? (uint32_t)strtoul(base + n, NULL, 10) % 100000 + 1 : 2;
    base[n] = 0;
    for (; taken(v, ours, kind, name); number++) {
        ed_text(end, sizeof end, "%u", number);
        ed_copy(name, SCRIPT_NAME_MAX + 1 - strlen(end), base);
        memcpy(name + strlen(name), end, strlen(end) + 1);
    }
}

uint32_t ed_paper_add(Editor *e, DocBlockKind kind, const DocPart *part, uint64_t given, const char *base) {
    PaperView *v = ed_paper(e);
    PaperTab *t = ed_paper_open(e);
    if (!v) return 0;
    as_before(e, v);
    const uint32_t at = v->page_to[t->page];
    ed_paper_new(v);
    DocPart one = *part;
    if (base) ed_copy(one.name, sizeof one.name, base), own_name(v, 0, kind, one.name);
    DocChange *c = ed_paper_change(v, DOC_ADD);
    c->to = at, c->kind = kind, c->given = given;
    *(DocPart *)(uintptr_t)c->part = one;
    if (!ed_paper_try(e)) return 0;
    ed_paper_choose(e, at, false);
    return at;
}

// ---- deleting, copying ----
static int by_number(const void *a, const void *b) { return *(const uint32_t *)a < *(const uint32_t *)b ? -1 : *(const uint32_t *)a > *(const uint32_t *)b; }
static uint32_t in_order(const PaperTab *t, uint32_t out[PAPER_BLOCKS]) {      // the chosen ones as they are drawn
    memcpy(out, t->chosen, t->chosen_count * sizeof *out);
    qsort(out, t->chosen_count, sizeof *out, by_number);
    return t->chosen_count;
}
static const char *whom(const PaperView *v, const PaperTab *t, char *out, size_t cap) {
    if (t->chosen_count == 1) ed_paper_name(v, t->chosen[0], out, cap);
    else ed_text(out, cap, "%u things", t->chosen_count);
    return out;
}
static bool page_chosen(const PaperView *v, const PaperTab *t) { return t->chosen_count && v->kinds[t->chosen[0]] == DOC_PAGE; }

// A page without a heading is only there as long as something is on it: the next [page] would become the first side.
static void keep_first_page(PaperView *v, uint32_t gone) {
    if (v->page_count < 2 || v->page_head[0] || v->page_to[0] - v->page_from[0] > gone) return;
    DocChange *c = ed_paper_change(v, DOC_ADD);
    c->to = 1, c->kind = DOC_PAGE;
    doc_part_start((DocPart *)(uintptr_t)c->part, DOC_PAGE);
}

static bool finish(Editor *e, const char *format, const char *who) {                             // try and done, with a word when it is not possible
    char what[CHANGE_NAME + 64];
    ed_text(what, sizeof what, format, who);
    if (ed_paper_try(e)) return ed_paper_done(e, "%s", what);
    if (e->paper.ahead) ed_paper_back(e);
    ed_paper_refuse(e);
    return false;
}

void ed_paper_delete(Editor *e) {
    static uint32_t order[PAPER_BLOCKS];
    PaperView *v = ed_paper(e);
    PaperTab *t = ed_paper_open(e);
    char who[64];
    if (!v || !t->chosen_count) return;
    if (page_chosen(v, t)) { ed_page_remove(e, t->page); return; }
    whom(v, t, who, sizeof who);
    const uint32_t count = in_order(t, order);
    ed_paper_new(v);
    if (t->page == 0) keep_first_page(v, count);
    const uint32_t moved = v->change_count;                // by the heading that came in front of them
    for (uint32_t i = count; i-- > 0;) ed_paper_change(v, DOC_REMOVE)->block = order[i] + moved;
    if (!ed_paper_try(e)) { ed_paper_refuse(e); return; }
    t->chosen_count = 0;
    ed_paper_done(e, "deleted %s", who);
}

static size_t as_text(PaperView *v, const PaperTab *t, char *out, size_t cap) {                  // the chosen ones, as they would stand in a file
    static uint32_t order[PAPER_BLOCKS];
    static char other[TEXT_ROOM + 64];
    char why[WORLD_WHY];
    const uint32_t count = in_order(t, order);
    size_t n = sizeof HEAD_OF_ALL - 1;
    memcpy(out, HEAD_OF_ALL, n);
    for (uint32_t i = 0; i < count && n; i++) {
        const DocChange c = {.what = DOC_ADD, .to = i + 1, .kind = v->kinds[order[i]], .part = &v->parts[order[i]], .given = v->given[order[i]]};
        memcpy(other, out, n);
        n = doc_write(other, n, &c, out, cap - 1, why);
    }
    if (!n) return 0;
    const size_t head = sizeof HEAD_OF_ALL - 1;
    memmove(out, out + head, n - head);
    out[n - head] = 0;
    return n - head;
}

static char pieces[TEXT_ROOM + 64];                        // in the clipboard, or on the way there
void ed_paper_copy(Editor *e, bool cut) {
    PaperView *v = ed_paper(e);
    PaperTab *t = ed_paper_open(e);
    char who[64], text[96];
    if (!v || !t->chosen_count || page_chosen(v, t)) return;
    if (!as_text(v, t, pieces, sizeof pieces)) { ed_status(e, SAY_BAD, "Not copied: that is too much for one document"); return; }
    plat_copy_text(pieces + strspn(pieces, "\n"));
    if (cut) { ed_paper_delete(e); return; }
    ed_text(text, sizeof text, "Copied %s", whom(v, t, who, sizeof who));
    ed_status(e, SAY_NOTE, text);
}

static void shift_part(DocPart *p, DocBlockKind kind, int32_t x, int32_t y) {
    p->at[0] += x, p->at[1] += y;
    if (kind == DOC_LINE) p->to[0] += x, p->to[1] += y;
}
static void rules_box(const DocPart *p, DocBlockKind kind, int32_t out[4]) {
    const bool letters = kind == DOC_TEXT || kind == DOC_FIELD, line = kind == DOC_LINE;
    const int32_t x = line ? p->to[0] : p->at[0] + (letters ? p->width : p->size[0]), y = line ? p->to[1] : p->at[1] + (letters ? p->letters : p->size[1]);
    out[0] = p->at[0] < x ? p->at[0] : x, out[2] = p->at[0] < x ? x : p->at[0];
    out[1] = p->at[1] < y ? p->at[1] : y, out[3] = p->at[1] < y ? y : p->at[1];
}
static int32_t kept_inside(int32_t by, int32_t low, int32_t high, int32_t side) {                // of a way to go: so far that low to high stays between 0 and side
    if (high + by > side) by = side - high;
    return low + by < 0 ? -low : by;
}

static bool paste_blocks(Editor *e, const char *text, const char *said) {
    static DocBlockKind kinds[PAPER_BLOCKS];
    static uint64_t given[PAPER_BLOCKS];
    static uint32_t lines[PAPER_BLOCKS];
    static char whole[TEXT_ROOM + 64];
    PaperView *v = ed_paper(e);
    PaperTab *t = ed_paper_open(e);
    const size_t head = sizeof HEAD_OF_ALL - 1, n = strlen(text);
    if (n + head >= sizeof whole) return false;
    memcpy(whole, HEAD_OF_ALL, head), memcpy(whole + head, text, n + 1);
    DocPart *parts = plat_allocate(PAPER_BLOCKS * sizeof *parts);
    const uint32_t count = parts ? doc_parts(whole, head + n, kinds, parts, given, lines, PAPER_BLOCKS) : 0;
    bool good = count > 1;
    int32_t all[4] = {INT32_MAX, INT32_MAX, 0, 0}, box[4];
    for (uint32_t i = 1; i < count; i++) {
        good &= kinds[i] < DOC_PAPER;
        for (uint32_t k = 0; good && k < DOC_BLOCK[kinds[i]].needed; k++) good = given[i] >> k & 1;
        rules_box(&parts[i], kinds[i], box);
        for (int k = 0; k < 2; k++) {
            if (box[k] < all[k]) all[k] = box[k];
            if (box[k + 2] > all[k + 2]) all[k + 2] = box[k + 2];
        }
    }
    if (!good || count - 1 > PAPER_BLOCKS - v->count) { plat_free(parts); return false; }
    // Exactly on top of what was copied nobody would see it: a little beside it, then, as often as it takes.
    int32_t aside = 0;
    for (bool there = true; there && aside < 400; aside += there ? 10 : 0) {
        there = false;
        for (uint32_t i = v->page_from[t->page]; i < v->page_to[t->page] && !there; i++)
            there = v->kinds[i] == kinds[1] && v->parts[i].at[0] == parts[1].at[0] + aside && v->parts[i].at[1] == parts[1].at[1] + aside;
    }
    const int32_t x = kept_inside(aside, all[0], all[2], v->parts[0].size[0]), y = kept_inside(aside, all[1], all[3], v->parts[0].size[1]);
    const uint32_t at = v->page_to[t->page];
    ed_paper_new(v);
    for (uint32_t i = 1; i < count; i++) {
        DocPart one = parts[i];
        shift_part(&one, kinds[i], x, y);
        own_name(v, 0, kinds[i], one.name);
        DocChange *c = ed_paper_change(v, DOC_ADD);
        c->to = at + i - 1, c->kind = kinds[i], c->given = given[i];
        *(DocPart *)(uintptr_t)c->part = one;
    }
    plat_free(parts);
    if (!ed_paper_try(e)) {
        ed_paper_refuse(e);
        return true;                                       // it was understood
    }
    t->chosen_count = 0;
    for (uint32_t i = 0; i + 1 < count; i++) t->chosen[t->chosen_count++] = at + i;
    v->show_row = at;
    char who[64];
    ed_paper_done(e, said, whom(v, t, who, sizeof who));
    return true;
}

void ed_paper_paste(Editor *e, const char *text) {
    PaperView *v = ed_paper(e);
    if (!v) return;
    if (!text) ed_copy(pieces, sizeof pieces, plat_paste_text()), text = pieces;
    if (!text[0]) { ed_status(e, SAY_NOTE, "There is nothing to paste"); return; }
    if (paste_blocks(e, text, "pasted %s")) return;
    if (strlen(text) > SCRIPT_LINE_MAX) { ed_status(e, SAY_BAD, "Not pasted: this is no part of a document, and too long for one text"); return; }
    DocPart part;                                          // words from somewhere else become a text
    doc_part_start(&part, DOC_TEXT);
    ed_copy(part.text, sizeof part.text, text);
    char *to = part.text;
    for (const char *from = part.text; *from; from++)
        if ((uint8_t)*from >= ' ' || *from == '\n') *to++ = *from;
    *to = 0;
    part.at[0] = part.at[1] = 40;
    if (part.at[0] > v->parts[0].size[0] / 2) part.at[0] = 0;
    if (part.at[1] + part.letters > v->parts[0].size[1]) part.at[1] = 0;
    const uint32_t made = ed_paper_add(e, DOC_TEXT, &part, 0, NULL);
    if (!made) { ed_paper_refuse(e); return; }
    int32_t box[4];
    ed_paper_box(v, made, true, box);
    if (box[2] > v->parts[0].size[0]) {                    // longer than the paper is wide: it breaks at its edge
        part.width = v->parts[0].size[0] - 2 * part.at[0];
        if (part.width > 0) ed_paper_add(e, DOC_TEXT, &part, ed_doc_given(DOC_TEXT, "width"), NULL);
    }
    ed_paper_done(e, "pasted a text");
}

void ed_paper_double(Editor *e) {
    PaperView *v = ed_paper(e);
    PaperTab *t = ed_paper_open(e);
    if (!v || !t->chosen_count) return;
    if (page_chosen(v, t)) { ed_page_copy(e, t->page); return; }
    if (!as_text(v, t, pieces, sizeof pieces) || !paste_blocks(e, pieces, "doubled %s")) ed_status(e, SAY_BAD, "Not doubled: that is too much for one document");
}

// ---- moving ----
bool ed_paper_shift(Editor *e, int32_t *x, int32_t *y) {   // measured from the text as it was, so a drag never adds up
    PaperView *v = ed_paper(e);
    const PaperTab *t = ed_paper_open(e);
    if (!v || !t->chosen_count || page_chosen(v, t)) return false;
    as_before(e, v);
    for (uint32_t i = 0; i < t->chosen_count; i++) {
        int32_t box[4];
        rules_box(&v->parts[t->chosen[i]], v->kinds[t->chosen[i]], box);
        *x = kept_inside(*x, box[0], box[2], v->parts[0].size[0]);
        *y = kept_inside(*y, box[1], box[3], v->parts[0].size[1]);
    }
    ed_paper_new(v);
    for (uint32_t i = 0; i < t->chosen_count; i++) {
        const uint32_t b = t->chosen[i];
        DocPart p = v->parts[b];
        shift_part(&p, v->kinds[b], *x, *y);
        ed_paper_set(v, b, "at", &(PropValue){.n = {p.at[0], p.at[1]}});
        if (v->kinds[b] == DOC_LINE) ed_paper_set(v, b, "to", &(PropValue){.n = {p.to[0], p.to[1]}});
    }
    return ed_paper_try(e);
}
void ed_paper_push(Editor *e, int32_t x, int32_t y) {
    PaperView *v = ed_paper(e);
    const PaperTab *t = ed_paper_open(e);
    char who[64];
    if (!v || !t->chosen_count || page_chosen(v, t)) return;
    whom(v, t, who, sizeof who);
    if (ed_paper_shift(e, &x, &y)) ed_paper_done(e, "moved %s", who);
    else ed_paper_refuse(e);
}

void ed_paper_line_up(Editor *e, LineUp how) {
    static uint32_t order[PAPER_BLOCKS];
    static int32_t boxes[PAPER_BLOCKS][4];
    PaperView *v = ed_paper(e);
    const PaperTab *t = ed_paper_open(e);
    if (!v || !t->chosen_count || page_chosen(v, t)) return;
    const uint32_t count = in_order(t, order);
    const int axis = how == SPREAD_DOWN || (how >= LINE_UP_TOP && how <= LINE_UP_BOTTOM);
    for (uint32_t i = 0; i < count; i++) ed_paper_box(v, order[i], true, boxes[i]);
    ed_paper_new(v);
    int32_t frame[4] = {0, 0, v->parts[0].size[0], v->parts[0].size[1]}, spread = 0;
    if (count > 1) ed_paper_box(v, t->chosen[t->chosen_count - 1], true, frame);
    if (how >= SPREAD_ACROSS) {
        if (count < 3) { ed_status(e, SAY_NOTE, "Choose three things or more to spread them evenly"); return; }
        for (uint32_t i = 1; i < count; i++)               // by their place
            for (uint32_t k = i; k > 0 && boxes[k - 1][axis] > boxes[k][axis]; k--) {
                int32_t box[4];
                const uint32_t one = order[k];
                order[k] = order[k - 1], order[k - 1] = one;
                memcpy(box, boxes[k], sizeof box), memcpy(boxes[k], boxes[k - 1], sizeof box), memcpy(boxes[k - 1], box, sizeof box);
            }
        spread = boxes[count - 1][axis] - boxes[0][axis + 2];                    // the room between the first and the last
        for (uint32_t i = 1; i + 1 < count; i++) spread -= boxes[i][axis + 2] - boxes[i][axis];
    }
    int32_t at = boxes[0][axis + 2];
    for (uint32_t i = 0; i < count; i++) {
        const int32_t *box = boxes[i];
        int32_t by[2] = {0, 0}, rules[4];
        if (how >= SPREAD_ACROSS) {
            if (i == 0 || i + 1 == count) continue;
            const int32_t gaps = (int32_t)count - 1, before = (int32_t)i - 1;
            by[axis] = at + (int32_t)((int64_t)spread * (before + 1) / gaps) - (int32_t)((int64_t)spread * before / gaps) - box[axis];
            at = box[axis + 2] + by[axis];
        } else {
            const int side = how % 3;                      // the first edge, the middle, the other edge
            by[axis] = side == 0 ? frame[axis] - box[axis] : side == 2 ? frame[axis + 2] - box[axis + 2] : (frame[axis] + frame[axis + 2] - box[axis] - box[axis + 2]) / 2;
        }
        rules_box(&v->parts[order[i]], v->kinds[order[i]], rules);
        by[axis] = kept_inside(by[axis], rules[axis], rules[axis + 2], v->parts[0].size[axis]);
        if (!by[axis]) continue;
        DocPart p = v->parts[order[i]];
        shift_part(&p, v->kinds[order[i]], by[0], by[1]);
        ed_paper_set(v, order[i], "at", &(PropValue){.n = {p.at[0], p.at[1]}});
        if (v->kinds[order[i]] == DOC_LINE) ed_paper_set(v, order[i], "to", &(PropValue){.n = {p.to[0], p.to[1]}});
    }
    char who[64];
    whom(v, t, who, sizeof who);
    if (v->change_count) finish(e, how >= SPREAD_ACROSS ? "spread %s" : "aligned %s", who);
    else ed_status(e, SAY_NOTE, "They stand there already");
}

// ---- what lies over what ----
void ed_paper_order(Editor *e, uint32_t before) {
    static uint32_t chosen[PAPER_BLOCKS], now[PAPER_BLOCKS + 1];                 // now: which block of before stands where
    PaperView *v = ed_paper(e);
    PaperTab *t = ed_paper_open(e);
    char who[64];
    if (!v || !t->chosen_count || page_chosen(v, t)) return;
    const uint32_t from = v->page_from[t->page], to = v->page_to[t->page], count = in_order(t, chosen);
    before = before < from ? from : before > to ? to : before;
    while (before < to && ed_paper_chosen(t, before)) before++;                  // the first one that stays
    for (uint32_t i = 0; i <= v->count; i++) now[i] = i;
    ed_paper_new(v);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t is = 0, goes = 0;
        while (now[is] != chosen[i]) is++;
        while (now[goes] != before) goes++;
        if (goes == is || goes == is + 1) continue;
        DocChange *c = ed_paper_change(v, DOC_MOVE);
        c->block = is, c->to = goes;
        if (goes > is) memmove(&now[is], &now[is + 1], (goes - is - 1) * sizeof *now), now[goes - 1] = chosen[i];
        else memmove(&now[goes + 1], &now[goes], (is - goes) * sizeof *now), now[goes] = chosen[i];
    }
    if (!v->change_count) return;
    whom(v, t, who, sizeof who);
    const uint32_t blocks = v->count;
    if (!ed_paper_try(e)) { ed_paper_refuse(e); return; }
    for (uint32_t i = 0; i < t->chosen_count; i++)
        for (uint32_t k = 0; k < blocks; k++)
            if (now[k] == t->chosen[i]) { t->chosen[i] = k; break; }
    v->show_row = t->chosen[t->chosen_count - 1];
    ed_paper_done(e, "moved %s in the order", who);
}
void ed_paper_layer(Editor *e, int way) {
    const PaperView *v = ed_paper(e);
    const PaperTab *t = ed_paper_open(e);
    if (!v || !t->chosen_count || page_chosen(v, t)) return;
    uint32_t low = UINT32_MAX, high = 0;
    for (uint32_t i = 0; i < t->chosen_count; i++) {
        if (t->chosen[i] < low) low = t->chosen[i];
        if (t->chosen[i] > high) high = t->chosen[i];
    }
    ed_paper_order(e, way == -2 ? 0 : way == -1 ? low - 1 : way == 1 ? high + 2 : UINT32_MAX);
}

// ---- pages ----
static void add_page(PaperView *v, uint32_t to, const DocPart *part, uint64_t given) {
    DocChange *c = ed_paper_change(v, DOC_ADD);
    c->to = to, c->kind = DOC_PAGE, c->given = given;
    if (part) *(DocPart *)(uintptr_t)c->part = *part;
    else doc_part_start((DocPart *)(uintptr_t)c->part, DOC_PAGE);
}
static bool page_room(Editor *e, const PaperView *v) {
    if (v->page_count < DOC_PAGES) return true;
    ed_status(e, SAY_BAD, "A document has at most 16 pages");
    return false;
}
static void show_page(Editor *e, uint32_t page) {          // after a try, before it is done
    PaperTab *t = ed_paper_open(e);
    t->page = page, t->chosen_count = 0;
    lay_it_down(&e->paper, page);
}
void ed_page_add(Editor *e) {                              // behind the one that is on the screen
    PaperView *v = ed_paper(e);
    PaperTab *t = ed_paper_open(e);
    if (!v || !page_room(e, v)) return;
    ed_paper_new(v);
    uint32_t to = v->page_to[t->page];
    if (t->page == 0 && !v->page_head[0] && v->page_to[0] == v->page_from[0]) add_page(v, to++, NULL, 0);                 // an empty first side needs its heading now
    add_page(v, to, NULL, 0);
    if (!ed_paper_try(e)) { ed_paper_refuse(e); return; }
    show_page(e, t->page + 1);
    ed_paper_done(e, "added page %u", t->page + 1);
}
void ed_page_copy(Editor *e, uint32_t page) {
    PaperView *v = ed_paper(e);
    if (!v || page >= v->page_count || !page_room(e, v)) return;
    const uint32_t head = v->page_head[page], items = v->page_to[page] - v->page_from[page];
    ed_paper_new(v);
    uint32_t to = v->page_to[page];
    if (page == 0 && !head && !items) add_page(v, to++, NULL, 0);
    add_page(v, to++, head ? &v->parts[head] : NULL, head ? v->given[head] : 0);
    for (uint32_t i = 0; i < items; i++) {
        const uint32_t b = v->page_from[page] + i;
        DocPart one = v->parts[b];
        own_name(v, 0, v->kinds[b], one.name);
        DocChange *c = ed_paper_change(v, DOC_ADD);
        c->to = to++, c->kind = v->kinds[b], c->given = v->given[b];
        *(DocPart *)(uintptr_t)c->part = one;
    }
    if (!ed_paper_try(e)) { ed_paper_refuse(e); return; }
    show_page(e, page + 1);
    ed_paper_done(e, "copied page %u", page + 1);
}
void ed_page_remove(Editor *e, uint32_t page) {
    PaperView *v = ed_paper(e);
    if (!v || page >= v->page_count) return;
    if (v->page_count == 1) { ed_status(e, SAY_NOTE, "A document has at least one page"); return; }
    const uint32_t from = v->page_head[page] ? v->page_head[page] : v->page_from[page];
    ed_paper_new(v);
    if (v->page_to[page] > from) {                         // the first side without a heading: the next [page] becomes the first one
        DocChange *c = ed_paper_change(v, DOC_REMOVE);
        c->block = from, c->count = v->page_to[page] - from;
    }
    if (!ed_paper_try(e)) { ed_paper_refuse(e); return; }
    show_page(e, page ? page - 1 : 0);
    ed_paper_done(e, "removed page %u", page + 1);
}
void ed_page_move(Editor *e, uint32_t page, uint32_t before) {                   // before: as they are now, page_count = behind the last one
    PaperView *v = ed_paper(e);
    if (!v || page >= v->page_count || before > v->page_count || before == page || before == page + 1) return;
    ed_paper_new(v);
    uint32_t extra = 0;
    if (!v->page_head[0]) add_page(v, 1, NULL, 0), extra = 1;                    // every page needs one now
    const uint32_t first = v->page_head[0] ? v->page_head[0] : 1;
    const uint32_t from = page ? v->page_head[page] + extra : first, end = v->page_to[page] + extra;
    DocChange *c = ed_paper_change(v, DOC_MOVE);
    c->block = from, c->count = end - from;
    c->to = before == v->page_count ? v->count + extra : before ? v->page_head[before] + extra : first;
    if (!ed_paper_try(e)) { ed_paper_refuse(e); return; }
    show_page(e, before > page ? before - 1 : before);
    ed_paper_done(e, "moved page %u", page + 1);
}
