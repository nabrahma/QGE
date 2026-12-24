// Documents as files: the tables, what a file may say, and that a file and game.docs in Lua mean the same.
#include "script/qge_script.h"
#include "base/test.h"
#include <stdio.h>
#include <string.h>

static DocSet file_set, lua_set;
static SceneError error;
static _Alignas(16) uint8_t memory[SCRIPT_MEMORY];
static Script *lua_open(void) {
    static const ScriptHost nobody;
    return script_create(memory, sizeof memory, 1, &nobody);
}
static bool read_doc(const char *name, const char *text) { return doc_read(&file_set, name, text, strlen(text), &error); }

#define GAME(docs) "local g = { docs = { " docs " } } function g.new_state() return {} end function g.on_start(state) end function g.on_tick(state, input) end function g.on_draw(state) end return g"

TEST(doc_tables_are_whole) {
    for (int k = 0; k < DOC_BLOCKS; k++) {
        const DocBlock *b = &DOC_BLOCK[k];
        static DocPart part;
        CHECK(b->head && b->api && b->help[strlen(b->help) - 1] == '.' && b->needed <= b->table.count && b->carries < b->table.count);
        CHECK((b->lua != NULL) == (k <= DOC_LINE));
        prop_defaults(&b->table, &part);
        for (uint32_t i = 0; i < b->table.count; i++) {
            const Prop *p = &b->table.props[i];
            char why[WORLD_WHY];
            CHECK(prop_find(&b->table, p->name, (uint32_t)strlen(p->name)) == (int32_t)i && p->group[0] && p->help[strlen(p->help) - 1] == '.');
            CHECK((size_t)p->at + p->bytes <= sizeof part && (p->kind != PROP_PAIR || p->bytes == 8));
            CHECK(p->kind == PROP_COLOR || p->kind == PROP_TEXT || (p->low < p->high && p->step > 0));
            PropValue v = prop_load(p, &part);
            CHECK(i < b->needed || prop_check(p, &v, why));        // what it is when nobody says anything is allowed
            for (uint32_t n = 0; n < i; n++) CHECK(b->table.props[n].at + b->table.props[n].bytes <= p->at || p->at + p->bytes <= b->table.props[n].at);
        }
    }
    printf("  a document is %u bytes, an item %u, a set %u\n", (unsigned)sizeof(DocDef), (unsigned)sizeof(DocItem), (unsigned)sizeof(DocSet));
}

TEST(doc_file_says_it_all) {
    memset(&file_set, 0, sizeof file_set);
    CHECK(read_doc("passport", "\xEF\xBB\xBF# made by hand\r\n\r\nqge document 1\r\n\r\n[paper]\r\nsize = 620 300\r\ncolor = #7a2e2e\r\n\r\n[page]\r\n[text]\r\nat = 310 40\r\nsize = 40\r\ntext =  A\\nB \\\\ # c \r\n"
                  "align = middle\r\nfont = typed\r\ncolor = #ff880080\r\n[page]\r\ncolor = #ece3cd\r\n[field]\r\nname = who\r\nat = 40 110\r\nsize = 32\r\nwidth = 540\r\nunderline = yes\r\n"
                  "[region]\r\nname = visa\r\nat = 40 200\r\nsize = 300 80\r\nvalue = -7\r\n[box]\r\nat = 0 0\r\nsize = 620 20\r\ncorner = 4\r\nedge = 2\r\nedge_color = #000000\r\n[line]\r\nat = 580 90\r\nto = 40 80\r\nwidth = 3"));
    CHECK(read_doc("blank", "qge document 1\n[paper]\nsize = 1 8192") && read_doc("zoo", "qge document 1\n[paper]\nsize = 10 10\n[line]\nat = 0 0\nto = 10 10\n[page]\n[page]\n"));
    docs_sort(&file_set);
    CHECK(file_set.doc_count == 3 && strcmp(file_set.docs[0].name, "blank") == 0 && strcmp(file_set.docs[2].name, "zoo") == 0);
    CHECK(file_set.docs[0].page_count == 1 && file_set.docs[0].item_count == 0 && file_set.docs[2].page_count == 3 && file_set.docs[2].item_count == 1);        // what stands before the first [page] is on the first page
    const DocDef *d = &file_set.docs[1];
    CHECK(d->w == 620 && d->h == 300 && d->color == 0x7A2E2EFF && d->corner == 3 && d->page_count == 2 && d->page_color[0] == 0 && d->page_color[1] == 0xECE3CDFF && d->item_count == 5);
    const DocItem *i = &file_set.items[d->first_item];
    CHECK(i[0].kind == DOC_TEXT && i[0].page == 0 && strcmp(i[0].text, "A\nB \\ # c") == 0 && i[0].x == 310 && i[0].y == 40 && i[0].size == 40 && i[0].align == ALIGN_MIDDLE && i[0].font == DOC_TYPED && i[0].color == 0xFF880080 && i[0].w == 0);
    CHECK(i[1].kind == DOC_FIELD && i[1].page == 1 && strcmp(i[1].text, "who") == 0 && i[1].w == 540 && i[1].underline && i[1].font == DOC_PLAIN && i[1].align == ALIGN_LEFT);
    CHECK(i[2].kind == DOC_REGION && strcmp(i[2].text, "visa") == 0 && i[2].w == 300 && i[2].h == 80 && i[2].value == -7 && i[2].underline);
    CHECK(i[3].kind == DOC_BOX && i[3].w == 620 && i[3].h == 20 && i[3].corner == 4 && i[3].edge == 2 && i[3].edge_color == 0x000000FF);
    CHECK(i[4].kind == DOC_LINE && i[4].x == 580 && i[4].y == 90 && i[4].w == -540 && i[4].h == -10 && i[4].size == 3);
    char name[SCRIPT_NAME_MAX + 1];
    CHECK(doc_name("documents/pass port.doc", name) && strcmp(name, "pass port") == 0);
    CHECK(!doc_name("documents/.doc", name) && !doc_name("main.lua", name) && !doc_name("documents/a.lua", name) && !doc_name("document/a.doc", name));
}

// One random document at a time, written in both ways. Both say yes and mean the same, or both say no with the same words.
static size_t lua_text(char *out, const char *text) {
    size_t n = 0;
    for (out[n++] = '"'; *text; text++) n += (size_t)sprintf(out + n, "\\x%02x", (uint8_t)*text);
    out[n++] = '"';
    return n;
}
TEST(doc_file_and_lua_mean_the_same) {
    static char file[8192], lua[16384];
    Script *s = lua_open();
    Pcg32 r;
    pcg32_seed(&r, 13, 3);
    int good = 0, refused = 0;
    for (int round = 0; round < 1500; round++) {
        size_t f = 0, l = 0;
        f += (size_t)sprintf(file + f, "qge document 1\n");
        l += (size_t)sprintf(lua + l, "local g = { docs = { it = ");
        const int first = (int)pcg32_below(&r, DOC_LINE + 1);
        const int kinds[] = {DOC_PAPER, first, (int)pcg32_below(&r, DOC_LINE + 1)};
        for (int n = 0; n < 3; n++) {
            const DocBlock *b = &DOC_BLOCK[kinds[n]];
            f += (size_t)sprintf(file + f, "[%s]\n", b->head);
            l += (size_t)sprintf(lua + l, n == 0 ? "{ " : n == 1 ? "items = { { " : "}, { ");
            for (uint32_t i = 0; i < b->table.count; i++) {
                const Prop *p = &b->table.props[i];
                const uint32_t left_out = pcg32_below(&r, 3), far = pcg32_below(&r, 40), most = far == 0 ? 9000 : 700, more = kinds[n] == DOC_PAPER ? 1400 : 0;
                char text[WORLD_WHY];
                PropValue v = {0};
                if (i >= b->needed && left_out == 0 && !(b->lua && i == b->carries)) continue;         // without it, Lua does not know what this is
                for (int k = 0; k < 2; k++) {
                    const uint32_t part = p->kind == PROP_COLOR ? pcg32_next(&r) : pcg32_below(&r, p->high < most ? (uint32_t)p->high + 1 : most) + (p->kind == PROP_PAIR ? more : 0);
                    v.n[k] = part < p->low ? p->low : part;
                }
                static const char *const WORDS[] = {"a", "Zo\xC3\xAB = 7", "two words", "#1", "[page]"};
                if (p->kind == PROP_TEXT) v.text = WORDS[pcg32_below(&r, 5)], v.bytes = (uint32_t)strlen(v.text);
                if (p->kind == PROP_CHOICE) { static DocPart part; prop_store(p, &part, &v); v = prop_load(p, &part); }
                prop_to_text(p, &v, text, sizeof text);
                f += (size_t)sprintf(file + f, "%s = %s\n", p->name, text);
                const char *key = b->lua && i == b->carries ? b->lua : p->name;
                if (p->kind == PROP_PAIR) l += (size_t)sprintf(lua + l, strcmp(key, "at") == 0 ? "x = %d, y = %d, " : strcmp(key, "to") == 0 ? "to_x = %d, to_y = %d, " : "w = %d, h = %d, ", (int)v.n[0], (int)v.n[1]);
                else if (p->kind == PROP_COLOR) l += (size_t)sprintf(lua + l, "%s = 0x%08X, ", key, (uint32_t)v.n[0]);
                else if (p->kind == PROP_YES_NO) l += (size_t)sprintf(lua + l, "%s = %s, ", key, v.n[0] != 0 ? "true" : "false");
                else if (p->kind == PROP_WHOLE) l += (size_t)sprintf(lua + l, "%s = %d, ", key, (int)v.n[0]);
                else l += (size_t)sprintf(lua + l, "%s = ", key), l += lua_text(lua + l, text), l += (size_t)sprintf(lua + l, ", ");
            }
        }
        sprintf(lua + l, "} } } } } function g.new_state() return {} end function g.on_start(state) end function g.on_tick(state, input) end function g.on_draw(state) end return g");
        memset(&file_set, 0, sizeof file_set);
        const bool as_file = read_doc("it", file), as_lua = script_load(s, &(ScriptFile){"main.lua", lua, strlen(lua)}, 1, &lua_set);
        bool same = as_file == as_lua && (!as_file || (file_set.item_count == 2 && lua_set.item_count == 2 && file_set.docs[0].w == lua_set.docs[0].w && file_set.docs[0].h == lua_set.docs[0].h
                                                       && file_set.docs[0].color == lua_set.docs[0].color && file_set.docs[0].corner == lua_set.docs[0].corner));
        for (int i = 0; as_file && same && i < 2; i++) {
            DocItem a = file_set.items[i], b = lua_set.items[i];
            same = strcmp(a.text, b.text) == 0;
            a.text = b.text = NULL;
            same &= memcmp(&a, &b, sizeof a) == 0;
        }
        // Lua has other names for the numbers, and sees at once that x is outside of the paper.
        if (!as_file && !as_lua) same = strstr(script_error(s), error.message) || (strstr(script_error(s), " must be from ") && (strstr(error.message, " must be from ") || strstr(error.message, "begins at") || strstr(error.message, "ends at")));
        CHECK(same);
        if (!same) { printf("%s\n%s\n%s %s\n", file, lua, error.message, script_error(s)); break; }
        good += as_file, refused += !as_file;
    }
    printf("  %d good ones, %d refused\n", good, refused);
    CHECK(good > 300 && refused > 50);
    script_destroy(s);
}

#define PAPER "qge document 1\n[paper]\nsize = 100 100\n"
TEST(doc_mistakes_have_a_line) {
    static const struct { const char *text; uint32_t line; const char *says; } BAD[] = {
        {"", 1, "begins with the line: qge document 1"}, {"qge scene 1\n", 1, "begins with the line"}, {"\n\nqge document 2\n", 1, "begins with the line"}, {"qge document 11\n", 1, "begins with the line"},
        {"qge document 1\n", 1, "[paper] is missing"}, {"qge document 1\nsize = 1 1\n", 2, "[paper] comes first"}, {"qge document 1\n[text]\n", 2, "[paper] comes first"},
        {"qge document 1\n[paper]\ncolor = #ffffff\n", 2, "[paper] needs a line with size = ..."}, {"qge document 1\n[paper]\nsize = 10\n", 3, "size needs two whole numbers, like 40 60"},
        {"qge document 1\n[paper]\nsize = 10 20 30\n", 3, "size needs two whole numbers"}, {"qge document 1\n[paper]\nsize = 10 0\n", 3, "size must be from 1 to 8192"}, {"qge document 1\n[paper]\nsize = 10 1.5\n", 3, "two whole numbers"},
        {PAPER "[paper]\n", 4, "there is a second [paper]"}, {PAPER "[picture]\n", 4, "only [paper], [page], [text]"}, {PAPER "colour = #fff\n", 4, "[paper] has no colour. Did you mean color?"},
        {PAPER "x = 4\n", 4, "[paper] has no x, only size, color and corner"}, {PAPER "color = red\n", 4, "color needs a colour, like #ff8800"}, {PAPER "size = 1 1\n", 4, "already set in this block"}, {PAPER "what is this\n", 4, "expected a name, = and a value"},
        {PAPER "\n# here\n[text]\nat = 1 1\ntext = a\n[box]\n", 6, "[text] needs a line with size = ..."}, {PAPER "[text]\nat = 1 1\nsize = 9\ntext = a\\b\n", 7, "a \\ begins \\n, a new line, or \\\\"}, {PAPER "[text]\ntext = a\\\n", 5, "a \\ begins"},
        {PAPER "[text]\ntext = a\tb\n", 5, "characters that no text may have"}, {PAPER "[text]\ntext = \xFF\n", 5, "characters"}, {PAPER "[text]\nsize = 513\n", 5, "size must be from 1 to 512"},
        {PAPER "[field]\nname =\n", 5, "name must not be empty"}, {PAPER "[field]\nname = a\nat = 1 1\nsize = 9\n[page]\n[field]\nname = a\nat = 1 1\nsize = 9\n", 9, "this field is already on the document"},
        {PAPER "[text]\nat = 101 1\nsize = 9\ntext = a\n", 4, "begins at x = 101, outside its paper, which is 100 wide"}, {PAPER "[text]\nat = 1 92\nsize = 9\ntext = a\n", 4, "ends at y = 101, outside its paper, which is 100 high"},
        {PAPER "[region]\nname = r\nat = 50 0\nsize = 51 1\n", 4, "ends at x = 101"}, {PAPER "[line]\nat = 0 0\nto = 0 101\n", 4, "ends at y = 101"}, {PAPER "[region]\nvalue = 99999999999\n", 5, "value must be from"},
        {PAPER "[region]\nvalue = 2147483648\n", 5, "value must be from"}, {PAPER "[region]\nunderline = 1\n", 5, "underline must be yes or no"}, {PAPER "[text]\nalign = center\n", 5, "align must be one of left|middle|right"}, {PAPER "[text]\nalign = \n", 5, "align must be one of"},
    };
    for (size_t i = 0; i < sizeof BAD / sizeof *BAD; i++) {
        memset(&file_set, 0, sizeof file_set);
        const bool ok = read_doc("it", BAD[i].text), right = !ok && error.line == BAD[i].line && strstr(error.message, BAD[i].says);
        if (!right) printf("  %s  %d, line %u: %s\n  wanted line %u: %s\n", BAD[i].text, ok, error.line, error.message, BAD[i].line, BAD[i].says);
        CHECK(right);
    }
    memset(&file_set, 0, sizeof file_set);
    CHECK(read_doc("it", PAPER "[region]\nvalue = -2147483648\nname = a\nat = 100 0\nsize = 1 1\n") == false && read_doc("it", PAPER) == false && strstr(error.message, "there is a document \"it\" already"));
}

// Where the sets are full. A page is a small text, so a file of 64 KiB can hold thousands.
TEST(doc_limits) {
    static char text[1 << 20];
    char name[16];
    memset(&file_set, 0, sizeof file_set);
    for (int i = 0; i < DOC_MAX; i++) snprintf(name, sizeof name, "d%d", i), CHECK(read_doc(name, PAPER));
    CHECK(!read_doc("more", PAPER) && strstr(error.message, "more than 128 documents"));
    memset(&file_set, 0, sizeof file_set);
    size_t n = (size_t)sprintf(text, PAPER);
    for (int i = 1; i <= DOC_PAGES; i++) n += (size_t)sprintf(text + n, "[page]\n");
    CHECK(read_doc("pages", text) && file_set.docs[0].page_count == DOC_PAGES);
    sprintf(text + n, "[page]\n");
    CHECK(!read_doc("more", text) && error.line == 20 && strstr(error.message, "at most 16 pages"));
    memset(&file_set, 0, sizeof file_set);
    n = (size_t)sprintf(text, PAPER);
    for (int i = 0; i < DOC_ITEM_MAX; i++) n += (size_t)sprintf(text + n, "[box]\nat = 1 1\nsize = 1 1\n");
    CHECK(read_doc("items", text) && file_set.item_count == DOC_ITEM_MAX);
    CHECK(!read_doc("more", PAPER "[box]\nat = 1 1\nsize = 1 1\n") && strstr(error.message, "more than 4096 items"));
    memset(&file_set, 0, sizeof file_set);
    n = (size_t)sprintf(text, PAPER "[text]\nat = 1 1\nsize = 9\ntext = %0*d\n", SCRIPT_LINE_MAX, 0);
    bool ok = true;
    int fit = 0;
    for (; ok; fit += ok) snprintf(name, sizeof name, "d%d", fit), ok = read_doc(name, text);
    CHECK(fit == DOC_MAX || strstr(error.message, "more than 256 KiB of text"));
    memset(&file_set, 0, sizeof file_set);
    sprintf(text, PAPER "[text]\ntext = %0*d\n", SCRIPT_LINE_MAX + 1, 0);
    CHECK(!read_doc("long", text) && strstr(error.message, "text is too long: at most 1023 bytes"));
}

// Files next to game.docs, loaded with the scripts and never half.
TEST(doc_files_come_with_the_scripts) {
    Script *s = lua_open();
    static const char game[] = GAME("slip = { w = 620, h = 300 }, tiny = { w = 9, h = 9, color = '#112233', corner = 0, pages = { { items = { { box = 0xFF, x = 0, y = 0, w = 9, h = 9 } } }, { color = 0x445566FF } } }");
    ScriptFile files[] = {{"documents/zoo.doc", PAPER, sizeof PAPER - 1}, {"main.lua", game, sizeof game - 1}, {"documents/ape.doc", PAPER "[page]\n", sizeof PAPER + 6}};
    CHECK(script_load(s, files, 3, &lua_set) && lua_set.doc_count == 4);
    static const char *const NAMES[] = {"ape", "slip", "tiny", "zoo"};
    for (int i = 0; i < 4; i++) CHECK(strcmp(lua_set.docs[i].name, NAMES[i]) == 0 && lua_set.docs[i].in_lua == (i == 1 || i == 2) && lua_set.docs[i].name >= lua_set.strings && lua_set.docs[i].name < lua_set.strings + lua_set.string_bytes);
    CHECK(lua_set.docs[2].page_count == 2 && lua_set.docs[2].color == 0x112233FF && lua_set.docs[2].page_color[1] == 0x445566FF && lua_set.items[lua_set.docs[2].first_item].color == 0xFF);

    files[2].name = "documents/slip.doc";
    CHECK(!script_load(s, files, 3, &lua_set) && strcmp(script_error(s), "documents/slip.doc:2: there is a document \"slip\" in game.docs of main.lua, too. Keep one of them") == 0 && lua_set.doc_count == 4);
    files[2] = (ScriptFile){"documents/ape.doc", PAPER "[txt]\n", sizeof PAPER + 5};
    CHECK(!script_load(s, files, 3, &lua_set) && strncmp(script_error(s), "documents/ape.doc:4: a document has only", 40) == 0);
    static const char no_docs[] = "local g = {} function g.new_state() return {} end function g.on_start(state) end function g.on_tick(state, input) end function g.on_draw(state) end return g";
    files[1] = (ScriptFile){"main.lua", no_docs, sizeof no_docs - 1};
    CHECK(script_load(s, files, 2, &lua_set) && lua_set.doc_count == 1);          // no need for game.docs then
    CHECK(!script_load(s, files + 1, 1, &lua_set) && strstr(script_error(s), "game.docs: must be a table"));

    static const struct { const char *text, *error; } bad[] = {
        {GAME("a = { w = 9, h = 9, pages = {}, items = {} }"), "document \"a\": has items and pages"}, {GAME("a = { w = 9, h = 9, pages = { 5 } }"), "document \"a\", page 1: must be a table"},
        {GAME("a = { w = 9, h = 9, pages = { {}, { text = 'x' } } }"), "document \"a\", page 2: unknown key \"text\""}, {GAME("a = { w = 9, h = 9, pages = { { items = { { box = 1, x = 1, y = 1, w = 9, h = 1 } } } } }"), "document \"a\", page 1, item 1 (box): ends at x = 10"},
        {GAME("a = { w = 9, h = 9, items = { { field = 'a', x = 1, y = 1, size = 1, underline = 1 } } }"), "underline must be true or false"}, {GAME("a = { w = 9, h = 9, items = { { text = 'a', x = 1, y = 1, size = 1, align = 'center' } } }"), "align must be one of left|middle|right"},
        {GAME("a = { w = 9, h = 9, items = { { text = 'a', x = 1, y = 1, size = 1, font = 1 } } }"), "font must be a text"}, {GAME("a = { w = 9, h = 9, items = { { line = 1, x = 1, y = 1, to_x = 1 } } }"), "item 1 (line): to_y is missing"},
        {GAME("a = { w = 9, h = 9, color = 'red' }"), "document \"a\": color needs a colour, like #ff8800"}, {GAME("a = { w = 9, h = 9, colour = 1 }"), "unknown key \"colour\". Did you mean color?"},
    };
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        const bool right = !script_load(s, &(ScriptFile){"main.lua", bad[i].text, strlen(bad[i].text)}, 1, NULL) && strstr(script_error(s), bad[i].error);
        if (!right) printf("  wanted %s\n  got %s\n", bad[i].error, script_error(s));
        CHECK(right);
    }
    script_destroy(s);
}
