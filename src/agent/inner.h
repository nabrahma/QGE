// What the files of src/agent share. Not for other modules.
#ifndef QGE_AGENT_INNER_H
#define QGE_AGENT_INNER_H
#include "agent/agent.h"
#include "art/art.h"
#include "assets/assets.h"
#include "session/app.h"
#include "session/session.h"

enum { AGENT_PATH = 1024, AGENT_WORD = 64 };
enum { SEEDS_MAX = 1000 };                                 // games of one `play --seeds`
enum { TICKS_MAX = 1000000 };                              // more than four hours; a replay of so many still fits

// ---- agent.c: the command line and one way to print ----
typedef struct {
    const char *command, *folder;                          // folder without a '/' at its end; "" when the command has none
    const char *given[2];                                  // words that are no options: the folder, the name for `api`
    uint32_t    given_count;
    const char *words, *language;                          // --words of play, --language of shot: "de"
    const char *input, *bot, *out, *path, *template, *target, *show, *only, *clip;     // NULL = not given. target: --to of export. only: of art, clip: of look
    uint32_t    at, diff, ticks;                           // NOT_GIVEN = not given
    uint32_t    from, to, step;                            // --sheet; step NOT_GIVEN = as many pictures as fit
    int32_t     crop[4];                                   // canvas units; width 0 = everything
    uint32_t    width, height;                             // of a picture
    uint64_t    seed;
    uint32_t    seeds;                                     // --seeds: so many games, each with other random numbers. 0 = not given
    bool        sheet, all, cpu, times, changes, again, compare;                       // of art: --again, --check
    ScriptSet   sets[SCRIPT_SETS];                         // --set, in this order
    uint32_t    set_count;
} Options;
#define NOT_GIVEN UINT32_MAX

#define PRINTS(at, first) __attribute__((format(printf, at, first)))
void print_start(bool all);                                // nothing was said and nothing is wrong yet. all: no limits
void print_help_only(void);                                // no mistakes will come, so their lines are free too
void print_all(void);                                      // as with --all
void say(const char *format, ...) PRINTS(1, 2);            // one line that is good to know. After LINES_MAX of them they are only counted
void print_reserve(void);                                  // one of those lines is for say_surely
void say_surely(const char *format, ...) PRINTS(1, 2);     // a line that somebody asked for, so it is never only counted. print_reserve comes first
void mistake(const char *format, ...) PRINTS(1, 2);        // "ERROR ...": always printed, and the command cannot end with OK any more
void warning(const char *format, ...) PRINTS(1, 2);        // "WARNING ...", printed at the end, behind all mistakes
void print_rest(void);                                     // the warnings that wait, and how many lines were left out. The last line does it by itself
uint32_t mistakes(void);                                   // so far
int  end_ok(const char *format, ...) PRINTS(1, 2);         // the last line and the exit code 0. A programmer's mistake when there was a mistake before
int  end_fail(const char *format, ...) PRINTS(1, 2);       // and 1
int  wrong_use(const char *format, ...) PRINTS(1, 2);      // "ERROR ...", "FAIL ...", 2
bool parse_whole(const char *text, size_t bytes, int64_t min, int64_t max, int64_t *out);           // digits only, all of them
void agent_capture(char *dst, size_t cap);                 // tests: what is printed goes here; NULL = to stdout again

// How many letters one has to change, add or take away to get from one word to the other. Longer words than AGENT_WORD are far away.
uint32_t word_distance(const char *a, size_t a_bytes, const char *b, size_t b_bytes);
typedef struct { const char *word; size_t bytes; char best[AGENT_WORD]; uint32_t distance; } Nearest;
void nearest_start(Nearest *n, const char *word, size_t bytes);
void nearest_try(Nearest *n, const char *candidate, size_t bytes);
const char *nearest_found(const Nearest *n);               // NULL when nothing is close

typedef struct { char text[AGENT_PATH]; } Path;
Path path_join(const char *a, const char *b, const char *c);                              // "" when it does not fit
bool may_write(const char *file, const char *ending, const char *what);                // --out: the ending is right, and no file of somebody else would be lost. Or says why not, with what: "a picture"
Path path_out(const char *file);                           // --out: makes its folder when there is none
const char *path_name(const char *path);                   // what stands after the last '/'
bool folder_is_project(const Options *o);                  // or says what is wrong

// ---- input.c: an input script, line by line, and the hand that follows it ----
// "30 click 960 540": in tick 30, the thirtieth from the start. A bot says the same without the number.
enum { INPUT_BYTES = 1024 * 1024, INPUT_LINES = 16384, WHY_BYTES = 256 };
typedef enum { ACT_NONE, ACT_MOUSE, ACT_CLICK, ACT_DRAG, ACT_BUTTON, ACT_WHEEL, ACT_KEY, ACT_MOVE, ACT_AIM, ACT_EXPECT, ACT_SET, ACT_END } Act;
typedef enum { HOW_TAP, HOW_DOWN, HOW_UP } How;            // tap: down for this one tick
typedef enum { EXPECT_VALUE, EXPECT_COUNT, EXPECT_DRAWN, EXPECT_NOT_DRAWN } ExpectKind;
typedef enum { OP_EQUAL, OP_NOT_EQUAL, OP_LESS, OP_LESS_EQUAL, OP_MORE, OP_MORE_EQUAL, OP_HAS } ExpectOp;
typedef struct {
    ExpectKind  kind;
    ExpectOp    op;
    const char *all, *path, *value;                        // all: the whole expectation, as it was written; value: with its quotes
    uint32_t    all_bytes, path_bytes, value_bytes;
} Expect;
typedef struct {
    uint32_t tick, line;                                   // line: in the file, from 1
    Act      act;
    How      how;
    uint16_t button, key;                                  // one bit of InputFrame
    int32_t  x, y, to_x, to_y, amount;                     // canvas units; ticks of a drag, or steps of the wheel
    float    ground[2];                                    // of move and aim: x and y in the room, or x and z in one seen from the side
    bool     room;                                         // this can only be done in a room
    const char *words;                                     // as they were written, without the tick; points into the text
    uint32_t words_bytes;
    Expect   expect;                                       // points into the text
    ScriptSet set;                                         // as well
} InputLine;
typedef struct { const char *at, *end; uint32_t line, tick; } InputReader;                              // start: the text, 0, 0
bool input_next(InputReader *r, InputLine *out, char why[WHY_BYTES]);                  // false at the end. A line that is wrong is ACT_NONE, and `why` says why
bool input_words(const char *at, const char *end, InputLine *out, char why[WHY_BYTES]);   // the part after the tick: "click 960 540"
uint32_t input_last_tick(const InputLine *l);              // when everything that this line starts is over

typedef struct {
    int32_t  x, y;                                         // 1/16 canvas units
    uint16_t buttons, keys, tapped_buttons, tapped_keys;   // held; and down in this tick only
    uint16_t buttons_before, keys_before;                  // what was down in the last tick
    int32_t  wheel;
    int32_t  drag_x, drag_y, drag_to_x, drag_to_y;
    uint32_t drag_start, drag_ticks;                       // 0 ticks: no drag
    bool     tapped_before;                                // in the last tick
    float    way[2], aim[2];                               // on the ground of a room: where it walks, and the point it aims at
    bool     aims;                                         // else the mouse stays where it is on the picture
} Hand;
void       hand_start(Hand *h);
bool       hand_do(Hand *h, const InputLine *l, uint32_t tick, char why[WHY_BYTES]);   // false: this cannot be done now
InputFrame hand_frame(Hand *h, const World *w, uint32_t tick);                         // after all lines of this tick, once per tick. w: the room, NULL without one

// ---- look.c: everything the game remembers, as lines of "path = value" ----
enum { LOOK_LINES = 65536, LOOK_BYTES = 8 * 1024 * 1024 };
typedef struct {
    uint32_t path, value;                                  // where they start in `text`. Tables have a line too
    uint32_t children, thing;                              // thing: the id, when this line is a thing of the room
    bool     table, quiet;                                 // quiet: part of a thing that hardly ever changes, such as its colour
    bool     scenery;                                      // a thing without a kind: a wall, a floor
    bool     first;                                        // a field of the thing itself, not of a table in it
} LookLine;
typedef struct Look {
    char        *text;
    LookLine    *lines;
    uint32_t     count;
    size_t       used;
    bool         cut;                                      // something is missing at the end
    struct Look *kinds;                                    // what things find in the table of their kind: for each a line with a `thing`, no path and its name, and then ".hp" and so on
} Look;
bool look_open(Look *l, Arena *a);
void look_at(Look *l, Session *s, char *scratch, size_t scratch_bytes);                // state, and the desk with its papers
LookLine *look_add(Look *l, const char *path, const char *format, ...) PRINTS(3, 4);   // NULL when it is full, and `cut` is set
char *look_at_fields(Look *l, char *text, size_t depth_of_top, const char *top, uint32_t top_line);    // lines of script_look
const LookLine *look_find(const Look *l, const char *path);                            // NULL: it has no line
bool is_name(const char *text);                                                        // as in Lua: state.score, but state["my key"]
bool look_value(Look *l, const World *w, const char *path, char *out, size_t cap, uint64_t *whole);     // whole: a hash of all of it, or NULL. "3", "\"hall\"", "a table of 5" or "nil" of one name as `expect` takes it. False: nobody has this name now, so nil
bool path_below(const char *path, const char *top);                                    // the same, or something in it
typedef struct { char text[176]; } Short;
Short look_short(const char *value);                       // for a message: at most 150 bytes of a text, and then ...
bool look_expect(Look *l, Session *s, const Expect *e, char *got, size_t cap);         // is it true? If not, `got` says what is there instead

// ---- room.c: the same for the things of a room ----
void room_path(const World *w, uint32_t id, char *out, size_t cap);                    // room.Zoe, room.imp[17]
void room_plain_path(const World *w, char *path, size_t cap);                          // room.hero[1].hp becomes room.Zoe.hp
bool room_default(const World *w, const char *path, char *out, size_t cap);            // a property that has no line, because it is as it always was
void look_at_kinds(Look *l, char *described);              // l->kinds, from what script_look says after "kinds"
const LookLine *room_of_kind(const Look *l, const World *w, uint32_t id, const char *field);             // ".hp" of this thing, when its kind has it and the thing itself has not. A line of l->kinds
const LookLine *room_next_of_kind(const Look *l, const World *w, uint32_t id, const LookLine *last, const char **field);                 // all of them, one after the other. last: NULL for the first
uint32_t room_thing(const World *w, const char *path, const char **field);             // the thing that room.Zoe.hp is about, and ".hp". 0: none
uint32_t say_of_kind(const Look *l, const World *w, uint32_t id, const char *top);     // what it has from its kind, below `top`, one line each
bool room_first_value(const World *w, const char *property, char *out, size_t cap);   // the same for any thing
void look_at_room(Look *l, const Session *s, char *described);
void room_hand(const World *w, Hand *h, InputFrame *f);    // the way and the point on the ground become a stick and a place of the mouse, with the camera of now
void say_thing(const Look *l, uint32_t at, const char *after);                         // the line `at`, with everything in it
uint32_t say_things(const Look *l, const char *top);
void ask_for(const World *w, const char *top);             // what --path says: everything below it, and with room.hero every hero, also the one called Zoe
bool asked_for(const char *path);

// ---- walk.c: a game, tick by tick, in the hands of a script, a bot, a recording, or nobody ----
enum { WHOLE_TICKS = 3600 };                               // a minute: so many ticks `play` draws, and saves and loads. With --all every one
enum { FRAMES_KEPT = TICKS_MAX, PARTS_KEPT = 64, BOT_LINES = 64, TEST_NAMES = 64 * 1024 };
typedef enum { HANDS_NOBODY, HANDS_SCRIPT, HANDS_BOT, HANDS_REPLAY } Hands;
typedef enum { FOR_CHECK, FOR_PLAY, FOR_STATE, FOR_SHOT } WalkFor;                      // who looks at the game after each tick
typedef struct { uint64_t seed; const void *save; size_t save_bytes; uint32_t first; } WalkPart;       // how the game was started: save NULL = new. first: how many ticks were before it
typedef struct {
    const Options *o;
    WalkFor       purpose;
    App           app;
    bool          loaded;                                  // only `check` goes on without it
    void         *block;
    Arena         arena;                                   // everything that a command needs besides the game; one `Look` is always there
    Look          look, before;                            // before: only for `state --diff`
    char         *scratch;                                 // SCRATCH_BYTES, for one moment

    Hands         hands;
    char          name[AGENT_PATH];                        // of the script, the bot or the replay, as the person can find it
    InputLine    *lines;                                   // of the script, or what the bot said for this tick
    uint32_t      line_count, first_line, next_line;       // those of the running tick are first_line to next_line
    const uint8_t *replay;
    size_t        replay_bytes;
    Script       *bot;
    Hand          hand;
    ScriptSet     sets[SCRIPT_SETS];                       // of the script, and after them those of --set
    uint32_t      set_count;

    uint32_t      tick, last;                              // ticks that are done, and how many there will be
    bool          has_shown;                               // --show: the game that was just played has one of the names
    uint64_t      seed, part_seed;                         // part_seed: of the segment that a recording is in
    bool          must_reach;                              // a bot that ends before `last` is a mistake
    bool          enough;                                  // whoever looks has seen what it wanted
    char          missing[2048];                           // "model 'tree'\nimage 'leaf'\n": the scene files name them, and it was said with their line
    bool          finished;                                // the bot said end
    bool          helps;                                   // this file of tests/ returns a table: bots require it, and there is nothing to play
    bool          running, quiet;                          // for qge.log: the game has started; nobody wants to read it
    InputFrame    frame;                                   // of this tick
    InputFrame   *frames;                                  // of the first `kept` ticks, for survives_reload
    uint32_t      kept, part_count;
    bool          parts_full;                              // what came after them was not kept
    WalkPart      parts[PARTS_KEPT];                       // one, or as many as a recording has segments

    ReplayWriter  writer;                                  // play only
    uint32_t     *times;                                   // --times: how many ticks took so many hundredths of a millisecond, of all games of this command; NULL otherwise
    uint64_t      timed;                                   // how many ticks that are
    uint32_t      slowest_tick;
    float         slowest;                                 // milliseconds
    char          slowest_name[AGENT_PATH];                // in which game
    uint32_t      expected, missed;                        // expectations looked at, and those that were wrong
} Walk;
enum { SCRATCH_BYTES = 4 * 1024 * 1024, TIMES = 10001 };    // the last of `times` is for all that took longer than 100 ms

Walk *walk_open(const Options *o, WalkFor purpose);        // NULL: the game does not load, and it is said why
bool  walk_fits(const Options *o);                         // false: more scenes, models or images than the engine takes, and it is said
bool  walk_graphics(Walk *w, bool draw);                   // draw false: everything but the pictures. Before anything is stepped
bool  walk_hands(Walk *w, const char *input, const char *bot);                         // both NULL: nobody. False: it is said why
bool  walk_test(Walk *w, const char *name);                // the same for a file in tests/: a .play is a script, a .lua is a bot. False without a word: w->helps
int64_t walk_tests(const Options *o, char names[TEST_NAMES]);                          // all of them, one per line, scripts first. The bytes; 0: none; less: they do not fit, and it is said
bool  walk_to(Walk *w, uint32_t tick);                     // go no farther than this. False when the script is over by then. NOT_GIVEN: to its end, and without one 60 ticks
bool  walk_tries_all(const Walk *w);                       // every tick so far was drawn, saved and loaded. False: only WHOLE_TICKS of them
bool  walk_run(Walk *w);                                   // from the start to `last`. False: a mistake was found, and it is said
void  walk_close(Walk *w);
bool  is_wide(const char *file, const char *text, size_t bytes);                       // UTF-16, as PowerShell writes it when nobody says how. Then that is said as a mistake
void  say_game_error(const char *text);                    // as a mistake, with the repair when it is known
bool  survives_reload(Walk *w, char why[WHY_BYTES]);       // plays the `kept` ticks again, saved, reloaded and loaded now and then. The last thing one can do with a walk

bool  bot_open(Walk *w, const char *file, const char *text, size_t bytes);             // bot.c
bool  bot_ask(Walk *w, uint32_t tick);                     // fills w->lines
void  bot_close(Walk *w);                                  // before its memory is used for something else. Also without a bot

bool  play_visit(Walk *w);                                 // after every tick, and once before the first. False ends the walk
bool  state_visit(Walk *w);
bool  shot_visit(Walk *w);

// ---- png.c ----
size_t png_room(uint32_t w, uint32_t h);                   // the most bytes that a picture can need
size_t png_write(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *out);           // without its alpha; the same bytes everywhere
bool   png_is_ours(const uint8_t *file, size_t bytes);     // written by png_write
size_t png_image_room(uint32_t w, uint32_t h);
size_t png_image(const uint8_t *rgba, uint32_t w, uint32_t h, uint8_t *out);           // with its alpha, and with nothing but the picture in the file

// ---- style.c: style.txt, the rules that all pictures and models of the game keep ----
enum { STYLE_RULES = 64 };
typedef struct {
    bool     models;                                       // [models ...], else [images ...]
    char     of[64];                                       // which ones: "hero*"
    uint32_t line;
    bool     palette, hard;                                // colors = palette, edges = hard
    uint32_t colors, w, h, triangles;                      // the most; the size of one picture. 0 = not said
    float    low, high;                                    // height: pixels of an image, metres of a model. high 0 = not said
} StyleRule;
typedef struct {
    bool       there;
    ArtPalette palette;
    float      pixels, light[3];                           // pixels for a metre
    char       outline[ART_NAME];
    StyleRule  rules[STYLE_RULES];
    uint32_t   rule_count;
} Style;
bool style_parse(const char *text, size_t bytes, Style *out);                          // of a style.txt. False: every mistake was said
bool style_read(const char *folder, Style *out);           // false: something in it is wrong, and it is said. Without a file nothing is, and `there` is false
void style_check(const char *folder, const Style *s);      // what was cooked
void style_check_room(const Style *s, const World *w, const char *folder);             // how large the pixels of its images are

// ---- draw.c and view.c ----
bool cook_files(const char *from, const char *to, bool plain, const char *shown);      // qge cook, whose mistakes are said with `shown` in front. False when there were some
typedef struct { void *file; const void *content; const uint8_t *pixels; size_t bytes; } Blob;                                 // content: behind the header. pixels: of an image
bool blob_read(const char *path, BlobType type, Blob *out);                            // checked. False: it is not there, or no such thing
void blob_free(Blob *b);
void *read_all(const char *path, size_t *bytes);           // a whole file, for free(). NULL: it is not there, or empty
// Which files commands wrote themselves and may therefore replace: hero@4x1.png, models/hero.glb.
void made_open(const char *folder);
void made_save(const char *folder);
bool made_ours(const char *file, const void *content, size_t bytes);                   // it is as a command left it
void made_note(const char *file, const void *content, size_t bytes);
void made_forget(const char *file);

const char *play_busy(float others, uint64_t ns);         // what --times adds when other programs used so much of the processor for so long; "" = nothing
int play_command(const Options *o);                        // play.c
bool words_open(Walk *w);                                  // words.c, for play --words: from here on the game is heard. False: it is said why
bool words_close(Walk *w);                                 // writes what it said into languages/<code>.txt
uint32_t check_words(Walk *w);                             // every file of languages/. How many there are. The font has to be loaded
int state_command(const Options *o);                       // look.c
int check_command(const Options *o);                       // check.c
const char *art_name_end(const char *at, const char *end, bool image);                // where the name ends in the name of a file: hero@4x2.png is hero, hero.sketch.png is hero.sketch
bool check_game(const Options *o, char *said_last, size_t cap);                        // all of it but the last line, which is in said_last
int export_command(const Options *o);                      // export.c
int shot_command(const Options *o);                        // shot.c

// ---- scan.c: mistakes in Lua files that only show when their line runs, or never ----
typedef enum { SCAN_ALL, SCAN_LOCALS } ScanFor;            // SCAN_LOCALS: only variables that are changed outside of `state`
typedef struct { const char *docs, *kinds, *scenes, *sounds, *stamps, *images, *models; } Known;          // names, as "\npaper\ncard\n". NULL: nobody knows them, so nobody can be wrong
bool is_document(const ScriptFile *file);                  // of documents/, not Lua. The next two leave those out
bool scan_files(const ScriptFile *files, uint32_t count, const Known *known, ScanFor what, Arena *a);  // says each as a mistake or a warning. False: no memory. SCAN_ALL needs the api
void scan_assigned(const ScriptFile *files, uint32_t count, const char *field, char *out, size_t cap);
bool api_load(void);                                       // help.c: from kit/api/ in the program
void api_use(const char *text);                            // or from this text, which stays
typedef enum { FIELD_THERE, FIELD_UNKNOWN, FIELD_NO_TABLE } FieldAnswer;
FieldAnswer api_field(const char *table, const char *name, size_t bytes, char *fields, size_t cap);    // is it in this table of kit/api/*.lua? `fields`: what is

int help_command(const Options *o);                        // help.c
int api_command(const Options *o);
int art_command(const Options *o);                         // draw.c
int view_command(const Options *o);                        // view.c: qge look
int blender_command(const Options *o);                     // blender.c
int new_command(const Options *o);
int add_command(const Options *o);                         // project.c
const char *help_of(const char *command);                  // one line about it; NULL when there is no such command
#endif
