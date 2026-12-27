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
        CHECK(b->head && b->api && b->help[strlen(b->help) - 1] == '.' && b->needed <= b->table.count && b->carries < b->table.count && b->table.count <= 16);
        CHECK((b->lua != NULL) == (k <= DOC_PICTURE));
        prop_defaults(&b->table, &part);
        for (uint32_t i = 0; i < b->table.count; i++) {
            const Prop *p = &b->table.props[i];
            char why[WORLD_WHY];
            CHECK(prop_find(&b->table, p->name, (uint32_t)strlen(p->name)) == (int32_t)i && p->group[0] && p->help[strlen(p->help) - 1] == '.');
            CHECK((size_t)p->at + p->bytes <= sizeof part && (p->kind != PROP_PAIR || p->bytes == 8));
            CHECK(p->kind == PROP_COLOR || p->kind == PROP_TEXT || p->kind == PROP_ASSET || (p->low < p->high && p->step > 0));
            CHECK(p->kind != PROP_CHOICE || p->def[0] == 0);       // the help says so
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
    memset(&file_set, 0, sizeof file_set);
    CHECK(read_doc("passport", "qge document 1\n[paper]\nsize = 620 300\npicture = cover\n[page]\n[page]\npicture = faces/inside\n[picture]\nname = photo\nat = 40 60\nsize = 120 150\npicture = nobody\n"
                  "frame = 3\nflip = yes\ncolor = #ffffff80\ncorner = 6\n[picture]\nat = 0 0\nsize = 10 10\npicture = arms\n[picture]\nname = later\nat = 0 0\nsize = 10 10\n") && file_set.pictures);
    d = &file_set.docs[0], i = file_set.items;
    CHECK(strcmp(d->picture, "cover") == 0 && !d->page_picture[0] && strcmp(d->page_picture[1], "faces/inside") == 0 && d->item_count == 3);
    CHECK(i[0].kind == DOC_PICTURE && i[0].page == 1 && strcmp(i[0].text, "photo") == 0 && strcmp(i[0].picture, "nobody") == 0 && i[0].x == 40 && i[0].w == 120 && i[0].h == 150 && i[0].frame == 3 && i[0].flip && i[0].corner == 6 && i[0].color == 0xFFFFFF80);
    CHECK(!i[1].text[0] && strcmp(i[1].picture, "arms") == 0 && i[1].color == 0xFFFFFFFF && strcmp(i[2].text, "later") == 0 && !i[2].picture[0]);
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
        const int first = (int)pcg32_below(&r, DOC_PICTURE + 1);
        const int kinds[] = {DOC_PAPER, first, (int)pcg32_below(&r, DOC_PICTURE + 1)};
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
                static const char *const IMAGES[] = {"zoe", "faces/zoe", "../zoe", "", "a b"};
                if (p->kind == PROP_ASSET) v.text = IMAGES[pcg32_below(&r, 5)], v.bytes = (uint32_t)strlen(v.text);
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
            same = strcmp(a.text, b.text) == 0 && strcmp(a.picture, b.picture) == 0;
            a.text = b.text = a.picture = b.picture = NULL;
            same &= memcmp(&a, &b, sizeof a) == 0;
        }
        // Lua has other names for the numbers, and sees at once that x is outside of the paper.
        if (!as_file && !as_lua) same = strstr(script_error(s), error.message) || (strstr(script_error(s), " must be from ") && (strstr(error.message, " must be from ") || strstr(error.message, "begins at") || strstr(error.message, "ends at") || strstr(error.message, "a name inside the project")));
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
        {PAPER "[paper]\n", 4, "there is a second [paper]"}, {PAPER "[photo]\n", 4, "only [paper], [page], [text]"}, {PAPER "colour = #fff\n", 4, "[paper] has no colour. Did you mean color?"},
        {PAPER "x = 4\n", 4, "[paper] has no x, only size, color, corner and picture"}, {PAPER "color = red\n", 4, "color needs a colour, like #ff8800"}, {PAPER "size = 1 1\n", 4, "already set in this block"}, {PAPER "what is this\n", 4, "expected a name, = and a value"},
        {PAPER "\n# here\n[text]\nat = 1 1\ntext = a\n[box]\n", 6, "[text] needs a line with size = ..."}, {PAPER "[text]\nat = 1 1\nsize = 9\ntext = a\\b\n", 7, "a \\ begins \\n, a new line, or \\\\"}, {PAPER "[text]\ntext = a\\\n", 5, "a \\ begins"},
        {PAPER "[text]\ntext = a\tb\n", 5, "characters that no text may have"}, {PAPER "[text]\ntext = \xFF\n", 5, "characters"}, {PAPER "[text]\nsize = 513\n", 5, "size must be from 1 to 512"},
        {PAPER "[field]\nname =\n", 5, "name must not be empty"}, {PAPER "[field]\nname = a\nat = 1 1\nsize = 9\n[page]\n[field]\nname = a\nat = 1 1\nsize = 9\n", 9, "this field is already on the document"},
        {PAPER "[text]\nat = 101 1\nsize = 9\ntext = a\n", 4, "begins at x = 101, outside its paper, which is 100 wide"}, {PAPER "[text]\nat = 1 92\nsize = 9\ntext = a\n", 4, "ends at y = 101, outside its paper, which is 100 high"},
        {PAPER "[region]\nname = r\nat = 50 0\nsize = 51 1\n", 4, "ends at x = 101"}, {PAPER "[line]\nat = 0 0\nto = 0 101\n", 4, "ends at y = 101"}, {PAPER "[region]\nvalue = 99999999999\n", 5, "value must be from"},
        {PAPER "[region]\nvalue = 2147483648\n", 5, "value must be from"}, {PAPER "[region]\nunderline = 1\n", 5, "underline must be yes or no"}, {PAPER "[text]\nalign = center\n", 5, "align must be one of left|middle|right"}, {PAPER "[text]\nalign = \n", 5, "align must be one of"},
        {PAPER "[picture]\nat = 1 1\nsize = 9 9\n", 4, "a picture needs picture = and the name of an image, or a name of its own"}, {PAPER "[picture]\npicture = ../secret\n", 5, "picture must be a name inside the project"},
        {PAPER "[picture]\nname = a\nat = 1 1\nsize = 9 9\n[page]\n[picture]\nname = a\nat = 1 1\nsize = 9 9\n", 9, "there is a picture with this name on the document already"},
        {PAPER "[picture]\npicture = a\nat = 90 1\nsize = 11 9\n", 4, "ends at x = 101"},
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

// A paper keeps what the game wrote under 16 bits made of the name. Two names that have the same would overwrite each other.
TEST(doc_names_that_look_the_same) {
    static uint16_t first[65536];
    static const char *const KIND[] = {"field", "picture"};
    char text[300], a[16], b[16] = "";
    for (int kind = 0; kind < 2; kind++) {
        memset(first, 0, sizeof first);
        for (uint32_t i = 1; i < 65535 && !b[0]; i++) {
            snprintf(a, sizeof a, "n%u", i);
            const uint16_t key = doc_key(kind ? DOC_PICTURE : DOC_FIELD, a);
            if (first[key]) snprintf(b, sizeof b, "n%u", first[key]);
            else first[key] = (uint16_t)i;
        }
        CHECK(b[0] && strcmp(a, b) != 0);
        snprintf(text, sizeof text, PAPER "[%s]\nname = %s\nat = 1 1\nsize = %s\n[%s]\nname = %s\nat = 1 20\nsize = %s\n", KIND[kind], b, kind ? "9 9" : "9", KIND[kind], a, kind ? "9 9" : "9");
        memset(&file_set, 0, sizeof file_set);
        CHECK(!read_doc("it", text) && error.line == 8 && strstr(error.message, "QGE cannot tell the name") && strstr(error.message, a) && strstr(error.message, b));
        b[0] = 0;
    }
    memset(&file_set, 0, sizeof file_set);                 // a field and a picture may have the same name, and a text says what it likes
    CHECK(read_doc("it", PAPER "[field]\nname = zoe\nat = 1 1\nsize = 9\n[picture]\nname = zoe\nat = 1 20\nsize = 9 9\n[text]\ntext = zoe\nat = 1 40\nsize = 9\n[text]\ntext = zoe\nat = 1 60\nsize = 9\n"));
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

// ---- changing files ----
static char changed[1 << 16], why[WORLD_WHY];
static bool gives(const char *text, const DocChange *c, const char *wanted) {
    const size_t n = doc_write(text, strlen(text), c, changed, sizeof changed - 1, why);
    changed[n] = 0;
    if (n && strcmp(changed, wanted) == 0) return true;
    printf("  wanted:\n%s\n  got:\n%s\n  %s\n", wanted, changed, n ? "" : why);
    return false;
}
static bool refuses(const char *text, const DocChange *c, size_t cap, const char *says) {
    if (doc_write(text, strlen(text), c, changed, cap, why) == 0 && strstr(why, says)) return true;
    printf("  wanted: %s\n  got: %s\n", says, why);
    return false;
}
static uint64_t bit_of(DocBlockKind kind, const char *name) { return 1ull << prop_find(&DOC_BLOCK[kind].table, name, (uint32_t)strlen(name)); }

#define HEAD "# a slip\r\nqge document 1\r\n\r\n[paper]\r\n size=620   300 \r\n"
#define ONE "\r\n# the name\r\n[text]\r\nsize = 28\r\nat = 40 40   \r\ntext = Name\r\n# below, not above\r\n"
#define TWO "\r\n[page]\r\n"
#define THREE "\r\n[box]\r\nat = 1 1\r\nsize = 5 5\r\ncolor = #ABCDEF"
TEST(doc_changes_leave_the_rest_alone) {
    DocPart part;
    memset(&part, 0, sizeof part);
    part.at[0] = 40, part.at[1] = 41, part.letters = 28, part.size[0] = 620, part.size[1] = 300, part.width = 200, part.color = 0xABCDEFFF, part.align = ALIGN_RIGHT;
    strcpy(part.text, "Two\nlines \\ of it");
    const uint64_t at = bit_of(DOC_TEXT, "at"), size = bit_of(DOC_TEXT, "size"), text = bit_of(DOC_TEXT, "text"), width = bit_of(DOC_TEXT, "width"), align = bit_of(DOC_TEXT, "align");
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_SET, .block = 1, .part = &part, .given = at | size}, HEAD "\r\n# the name\r\n[text]\r\nsize = 28\r\nat = 40 41   \r\ntext = Name\r\n# below, not above\r\n" TWO THREE));
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_SET, .block = 1, .part = &part, .given = text | width | align},
                HEAD "\r\n# the name\r\n[text]\r\nsize = 28\r\nat = 40 40   \r\ntext = Two\\nlines \\\\ of it\r\nwidth = 200\r\nalign = right\r\n# below, not above\r\n" TWO THREE));
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_SET, .block = 0, .part = &part, .given = 1}, HEAD ONE TWO THREE));                                      // the same numbers: the spaces stay
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_SET, .block = 3, .part = &part, .given = 4}, HEAD ONE TWO THREE));                                      // and the capital letters
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_SET, .block = 3, .part = &part, .given = 8 | 16}, HEAD ONE TWO THREE "\r\ncorner = 0\r\nedge = 0"));      // no end of a line at the end of the file, before and after
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_SET, .block = 3, .dropped = 4}, HEAD ONE TWO "\r\n[box]\r\nat = 1 1\r\nsize = 5 5\r\n"));
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_REMOVE, .block = 1}, HEAD TWO THREE) && gives(HEAD ONE TWO THREE, &(DocChange){DOC_REMOVE, .block = 2, .count = 2}, HEAD ONE));
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_MOVE, .block = 3, .to = 1}, HEAD THREE "\r\n" ONE TWO) && gives(HEAD ONE TWO THREE, &(DocChange){DOC_MOVE, .block = 1, .to = 4}, HEAD TWO THREE "\r\n" ONE));
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_MOVE, .block = 1, .count = 2, .to = 2}, HEAD ONE TWO THREE));
    CHECK(gives(HEAD ONE TWO THREE, &(DocChange){DOC_ADD, .kind = DOC_LINE, .to = 4, .part = &part, .given = 8}, HEAD ONE TWO THREE "\r\n\r\n[line]\r\nat = 40 41\r\nto = 0 0\r\ncolor = #abcdef\r\n"));
    CHECK(gives(PAPER, &(DocChange){DOC_ADD, .kind = DOC_PAGE, .to = 1, .part = &part}, PAPER "\n[page]\n") && gives(PAPER "\n\n# the end\n", &(DocChange){DOC_ADD, .kind = DOC_TEXT, .to = 1, .part = &part},
          PAPER "\n[text]\nat = 40 41\nsize = 28\ntext = Two\\nlines \\\\ of it\n\n\n# the end\n"));

    CHECK(refuses(PAPER, &(DocChange){DOC_REMOVE, .block = 0}, 999, "[paper] comes first") && refuses(PAPER "[page]\n", &(DocChange){DOC_MOVE, .block = 1, .to = 0}, 999, "[paper] comes first"));
    CHECK(refuses(PAPER, &(DocChange){DOC_ADD, .kind = DOC_PAPER, .to = 1, .part = &part}, 999, "[paper] comes first") && refuses(PAPER, &(DocChange){DOC_ADD, .kind = DOC_PAGE, .to = 0, .part = &part}, 999, "[paper] comes first"));
    CHECK(refuses(PAPER, &(DocChange){DOC_SET, .block = 1}, 999, "not so many parts") && refuses(PAPER "[page]\n", &(DocChange){DOC_REMOVE, .block = 1, .count = 2}, 999, "not so many parts") && refuses(PAPER, &(DocChange){DOC_ADD, .kind = DOC_PAGE, .to = 2, .part = &part}, 999, "not so many parts"));
    CHECK(refuses(PAPER, &(DocChange){DOC_SET, .block = 0, .dropped = 1}, 999, "[paper] needs size") && refuses(PAPER, &(DocChange){DOC_SET, .block = 0, .part = &part, .given = 1}, sizeof PAPER - 2, "too large"));
    memset(part.text, '\n', SCRIPT_LINE_MAX);
    CHECK(refuses(PAPER ONE, &(DocChange){DOC_SET, .block = 1, .part = &part, .given = text}, sizeof changed, "text is too long"));
    CHECK(refuses(PAPER "[field]\nname = a\n", &(DocChange){DOC_SET, .block = 1, .part = &part, .given = 1}, 999, "name must not be empty") && refuses(PAPER "[?]\n", &(DocChange){DOC_SET, .block = 1, .part = &part, .given = 1}, 999, "a document has only"));

    DocBlockKind kind, kinds[3];
    uint64_t given;
    CHECK(doc_blocks(HEAD ONE TWO THREE, strlen(HEAD ONE TWO THREE), kinds, 3) == 4 && kinds[0] == DOC_PAPER && kinds[1] == DOC_TEXT && kinds[2] == DOC_PAGE);
    CHECK(doc_block(HEAD ONE TWO THREE, strlen(HEAD ONE TWO THREE), 1, &kind, &part, &given, &error) && kind == DOC_TEXT && given == (at | size | text) && error.line == 8 && strcmp(part.text, "Name") == 0 && part.color == 0x2B2621FF);
    CHECK(!doc_block(PAPER "[text]\nat = 1\n", strlen(PAPER "[text]\nat = 1\n"), 1, &kind, &part, &given, &error) && error.line == 5 && !doc_block(PAPER, sizeof PAPER - 1, 1, &kind, &part, &given, &error) && strstr(error.message, "not so many"));
}

// A file as different people write it, and a list of what is in it. After every change of one the other one says the same, and
// each remark is still there and stands where it stood.
enum { MODEL = 24 };
static struct { DocBlockKind kind; DocPart part; uint64_t given; int remark; } model[MODEL];
static uint32_t model_count;
static void random_part(Pcg32 *r, DocBlockKind kind, DocPart *part) {
    static const char *const WORDS[] = {"a", "Zo\xC3\xAB = 7", "two\nlines", "#1", "[page]", "C:\\new", "\\n"};
    doc_part_start(part, kind);
    for (uint32_t i = 0; i < DOC_BLOCK[kind].table.count; i++) {
        const Prop *p = &DOC_BLOCK[kind].table.props[i];
        PropValue v = {0};
        for (int k = 0; k < 2; k++) v.n[k] = p->low + (float)pcg32_below(r, p->high < 700 ? (uint32_t)(p->high - p->low) + 1 : 700);
        if (p->kind == PROP_COLOR) v.n[0] = pcg32_next(r);
        if (p->kind == PROP_TEXT) v.text = WORDS[pcg32_below(r, p->at == offsetof(DocPart, text) ? 7 : 2)], v.bytes = (uint32_t)strlen(v.text);
        prop_store(p, part, &v);
    }
}
static uint64_t random_bits(Pcg32 *r, DocBlockKind kind) { return pcg32_next(r) & ((1u << DOC_BLOCK[kind].table.count) - 1); }
static void take_part(DocPart *to, const DocPart *from, DocBlockKind kind, uint64_t bits) {
    for (uint32_t i = 0; i < DOC_BLOCK[kind].table.count; i++) {
        const Prop *p = &DOC_BLOCK[kind].table.props[i];
        if (bits >> i & 1) memcpy((char *)to + p->at, (const char *)from + p->at, p->bytes);
    }
}
static void move_model(uint32_t from, uint32_t count, uint32_t to) {
    static uint8_t spare[sizeof model];
    const size_t one = sizeof model[0];
    memcpy(spare, &model[from], count * one);
    memmove(&model[from], &model[from + count], (model_count - from - count) * one);
    if (to > from) to -= count;
    memmove(&model[to + count], &model[to], (model_count - count - to) * one);
    memcpy(&model[to], spare, count * one);
}
static bool model_agrees(const char *text, size_t bytes) {
    static DocBlockKind kinds[MODEL];
    if (doc_blocks(text, bytes, kinds, MODEL) != model_count) return false;
    size_t remark_at = 0;
    for (uint32_t i = 0; i < model_count; i++) {
        DocBlockKind kind;
        static DocPart part;
        uint64_t given;
        char remark[32];
        if (!doc_block(text, bytes, i, &kind, &part, &given, &error) || kind != model[i].kind || kinds[i] != kind || given != model[i].given || memcmp(&part, &model[i].part, sizeof part) != 0) return false;
        if (!model[i].remark) continue;
        snprintf(remark, sizeof remark, "# no %d!", model[i].remark);
        const char *found = strstr(text + remark_at, remark), *head = found ? strchr(found, '[') : NULL;
        if (!head || !text_is(head + 1, (uint32_t)strlen(DOC_BLOCK[kind].head), DOC_BLOCK[kind].head)) return false;          // right above its block, and in the same order
        remark_at = (size_t)(found - text) + 1;
    }
    return true;
}
TEST(doc_changes_and_a_list_agree) {
    static char text[1 << 16];
    Pcg32 r;
    pcg32_seed(&r, 13, 7);
    int refused = 0, readable = 0;
    for (int round = 0; round < 60; round++) {
        const char *nl = pcg32_below(&r, 2) ? "\r\n" : "\n";
        const bool mark = pcg32_below(&r, 2);
        size_t n = (size_t)sprintf(text, "%s%sqge document 1%s%s[paper]%ssize = 8000 8000", mark ? "\xEF\xBB\xBF" : "", pcg32_below(&r, 2) ? "\n" : "", nl, nl, nl);
        if (pcg32_below(&r, 2)) n += (size_t)sprintf(text + n, "%s", nl);
        model_count = 1;
        model[0].kind = DOC_PAPER, model[0].given = 1, model[0].remark = 0;
        doc_part_start(&model[0].part, DOC_PAPER);
        model[0].part.size[0] = model[0].part.size[1] = 8000;
        int remarks = 0;
        for (int step = 0; step < 120; step++) {
            DocPart part;
            DocChange c = {.what = (DocChangeKind)pcg32_below(&r, 4), .part = &part};
            if (step < 12) c.what = DOC_ADD;
            c.block = pcg32_below(&r, model_count), c.count = 1 + pcg32_below(&r, 3), c.to = pcg32_below(&r, model_count + 1), c.kind = (DocBlockKind)pcg32_below(&r, DOC_BLOCKS);
            const DocBlockKind kind = c.what == DOC_ADD ? c.kind : model[c.block].kind;
            random_part(&r, kind, &part);
            c.given = random_bits(&r, kind);
            c.dropped = random_bits(&r, kind);
            c.dropped &= random_bits(&r, kind);
            const uint64_t needed = (1u << DOC_BLOCK[kind].needed) - 1;
            const bool fits = c.what == DOC_ADD ? model_count < MODEL : c.what == DOC_SET || c.count <= model_count - c.block;
            if (!fits) continue;
            const bool may = c.what == DOC_SET ? !(c.dropped & needed) : c.what == DOC_ADD ? c.to > 0 && kind != DOC_PAPER : c.block > 0 && (c.what == DOC_REMOVE || c.to > 0);
            const size_t m = doc_write(text, n, &c, changed, sizeof changed - 64, why);
            CHECK((m > 0) == may);
            if (!m) { refused++; continue; }
            // What is the same at the beginning and at the end was not touched: for one block that is all the rest.
            size_t front = 0, back = 0;
            while (front < n && front < m && text[front] == changed[front]) front++;
            while (back < n - front && back < m - front && text[n - 1 - back] == changed[m - 1 - back]) back++;
            if (c.what == DOC_ADD) CHECK(front + back == n);
            if (c.what == DOC_REMOVE) CHECK(front + back == m);
            memcpy(text, changed, n = m);
            text[n] = 0;
            if (c.what == DOC_SET) {
                static DocPart usual;
                doc_part_start(&usual, kind);
                take_part(&model[c.block].part, &part, kind, c.given & ~c.dropped);
                take_part(&model[c.block].part, &usual, kind, c.dropped);
                model[c.block].given = (model[c.block].given | c.given) & ~c.dropped;
            } else if (c.what == DOC_REMOVE) {
                move_model(c.block, c.count, model_count);
                model_count -= c.count;
            } else if (c.what == DOC_MOVE) {
                if (c.to < c.block || c.to > c.block + c.count) move_model(c.block, c.count, c.to);
            } else {
                model_count++;
                move_model(model_count - 1, 1, c.to);
                model[c.to].kind = kind, model[c.to].given = c.given | needed, model[c.to].remark = 0;
                doc_part_start(&model[c.to].part, kind);
                take_part(&model[c.to].part, &part, kind, model[c.to].given);
                if (pcg32_below(&r, 2)) {                          // somebody writes a remark above it
                    char *head = text, remark[64];
                    static DocPart ignored;
                    DocBlockKind also_ignored;
                    uint64_t bits;
                    doc_block(text, n, c.to, &also_ignored, &ignored, &bits, &error);
                    for (uint32_t line = 1; line < error.line; line++) head = strchr(head, '\n') + 1;
                    model[c.to].remark = ++remarks;
                    const size_t more = (size_t)sprintf(remark, "# no %d!%s", remarks, nl), at = (size_t)(head - text);
                    memmove(head + more, head, n - at + 1);
                    memcpy(head, remark, more);
                    n += more;
                }
            }
            if (!model_agrees(text, n)) { printf("  round %d, step %d, change %d of %u to %u\n%s\n", round, step, c.what, c.block, c.to, text); CHECK(false); return; }
        }
        memset(&file_set, 0, sizeof file_set);
        readable += doc_read(&file_set, "it", text, n, &error);
    }
    printf("  %d changes refused, %d documents of 60 are right as a whole\n", refused, readable);
}

// The help of kit/api/papers.lua is made from the tables. After changing one:
//   ./build/engine_tests --filter=doc_api_is_the_table --write=1
TEST(doc_api_is_the_table) {
    static char made[32 * 1024], text[128 * 1024];
    FILE *f = fopen("kit/api/papers.lua", "rb");
    const size_t all = f ? fread(text, 1, sizeof text - 1, f) : 0;
    if (f) fclose(f);
    char *from = strstr(text, "-- made by the program"), *to = strstr(text, "-- end of the made part");
    CHECK(all && from && to && from < to);
    if (!all || !from || !to) return;
    from = strchr(from, '\n') + 1;
    const size_t bytes = script_api_documents(made, sizeof made);
    CHECK(bytes > 0 && script_api_documents(made, bytes) == 0 && script_api_documents(made, 0) == 0 && script_api_documents(made, sizeof made) == bytes);
    const bool same = bytes == (size_t)(to - from) && memcmp(from, made, bytes) == 0;
    if (!same && test_option("write", 0)) {
        f = fopen("kit/api/papers.lua", "wb");
        CHECK(f && fwrite(text, 1, (size_t)(from - text), f) == (size_t)(from - text) && fwrite(made, 1, bytes, f) == bytes && fwrite(to, 1, strlen(to), f) == strlen(to));
        if (f) fclose(f);
        printf("  kit/api/papers.lua is written\n");
    } else {
        if (!same) printf("  kit/api/papers.lua is not what src/script/doc_file.c says. Run ./build/engine_tests --filter=doc_api_is_the_table --write=1\n");
        CHECK(same);
    }
}
