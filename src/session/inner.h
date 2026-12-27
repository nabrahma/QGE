// Private to src/session: what session.c, view.c, actions.c and sounds.c share.
#ifndef QGE_SESSION_INNER_H
#define QGE_SESSION_INNER_H
#include "session/room.h"
#include "text/text.h"

enum { SOUND_QUEUE = 32, DRAW_COMMANDS = 1024, DRAW_TEXT_BYTES = 8192, SESSION_ERROR_BYTES = 512 };

// Scripts write 0xRRGGBBAA, instances keep red in the low byte.
static inline uint32_t script_color(uint32_t rgba) { return rgba >> 24 | (rgba >> 8 & 0xFF00) | (rgba << 8 & 0xFF0000) | rgba << 24; }

typedef enum { DRAWS_RECT, DRAWS_TEXT, DRAWS_IMAGE } Draws;
typedef struct {                        // one qge.draw_text, qge.draw_rect or qge.draw_image
    Draws    what;
    int32_t  x, y, w, h, size, text;    // text: an offset, of the text or the name of the image
    uint32_t color;
    int32_t  align;                     // ALIGN_..., of a text: what of it is at x
    float    written;                   // of a text: 0 to 1, how much of it is there already
    int32_t  wrap;                      // of a text: lines that are longer break. 0 = never
    int32_t  frame, columns, rows;      // of an image, as in ScriptImage
    uint16_t angle;
    bool     flip;
} DrawCommand;

const TextRun *drawn_text(const DrawCommand *c, const char *text, float *x);                 // session.c: laid out as it is seen, and where it goes. NULL: it does not fit into the cache of src/text

typedef struct {                        // the actions of a room, ACTION_... bits. Four bytes of every save
    uint8_t held;                       // in the last tick
    uint8_t went_down, went_up;         // since the kinds ran last: more than one tick when the room is frozen
    uint8_t zero;
} Actions;
Camera3D drawn_camera(const Session *s, float alpha, uint32_t width, uint32_t height);      // view.c: room_camera, with as much of a shake as the player wants
void steer_input(const InputFrame *in, ScriptInput *out);                                  // for every game
void room_input(const World *w, const InputFrame *in, Actions *a, ScriptInput *out);        // actions.c; for on_tick of main.lua
void room_input_for_kinds(Actions *a, bool frozen, ScriptInput *in);                        // then the same for the kinds
bool actions_ok(const Actions *a);      // read from a file

typedef struct {                        // one qge.play, or a sound of the desk
    uint32_t name;
    float    volume, side, pitch, vary, echo;                     // volume and side as they are heard, see host_play
} Heard;

typedef struct {                        // in front of a player: see slips.c. No part of the state
    uint32_t    said[64], said_count;   // hashes of the mistakes that the log has already
    uint32_t    room, bad[32], bad_count;                         // what of the hand was dropped in this room: the next time once is enough
    uint32_t    hand, tries;            // what the hand did in this tick, 0 = nothing; and how often a tick with something of the hand has failed in a row
    const char *did;                    // "click"
    bool        drops;                  // so often that it is dropped now
    uint32_t    lost;                   // ticks that failed in this room, as session_failures counts them
    bool        hurt;                   // see session_hurt
} Slips;
void slips_forget(Session *s);          // a new game, or a saved one
void slips_say(Session *s, const char *text);                                              // into the log, each text once
void slips_hand(Session *s, bool *stamped, const ScriptStamp *stamp, Press *ended);        // after desk_input
void slips_failed(Session *s);          // after the tick was undone
void slips_good(Session *s);

struct Session {
    DeskState   desk;
    DeskState   good;                   // before the running tick, for undo
    DeskState   loading;
    Paper       before[MAX_PAPERS];     // one tick ago, so drawing can go smoothly from there to now
    uint32_t    before_count;
    DocSet      docs;
    Script     *script;
    void      (*log)(const char *text);
    const char *why;                    // why the desk refused the last call from a script
    Heard       sounds[SOUND_QUEUE];    // since somebody took them
    uint32_t    sound_count, sounds_before;                 // sounds_before: that many are not from the running tick
    uint32_t    known_sounds[MAX_SOUNDS], known_count;      // names, see session_set_sounds
    bool        knows_sounds;
    DrawCommand commands[DRAW_COMMANDS];
    char        command_text[DRAW_TEXT_BYTES];
    uint32_t    command_count, command_bytes, under_count;  // under_count: so many of them lie under the papers
    bool        has_scripts, paused;
    bool        for_player;             // see session_for_player
    uint32_t    failures;
    Slips       slips;
    Pictures   *pictures;               // see session_set_pictures
    bool        asked_pictures;         // a script used one of the functions, whatever its text looked like
    Words      *words;                  // see session_set_words
    float       still;                  // how much of a shake is not drawn, 0 to 1
    bool        unstarted;              // on_start failed: the next good reload starts again, with the same seed
    bool        said_too_much;          // on_draw drew more than fits, and the log says so once per reload
    bool        said_no_ink;            // the same for more prints of stamps than fit
    uint64_t    seed;
    char        first[ASSET_NAME];      // the room of session_start_in, "" = the one in main.lua. For the next good reload, too
    // Which achievements were earned since the game was started, and which of them nobody has heard of yet: no part of the state, but undone with their tick.
    uint32_t    earned[(ACHIEVEMENTS + 31) / 32], good_earned[(ACHIEVEMENTS + 31) / 32], told[(ACHIEVEMENTS + 31) / 32];
    const char *notice;                 // NULL = none
    const char *load_note;              // see session_load_note; NULL = nothing was loaded yet
    char        error[SESSION_ERROR_BYTES];

    // The room. All of it stands still in a game without one.
    bool        has_room;
    World       world, good_world;      // good_world: before the running tick
    World       kinds[2];               // for the script
    Actions     actions, good_actions;  // good_actions: before the running tick
    WorldWork  *work;
    struct { char name[ASSET_NAME]; uint32_t at, bytes; } scenes[SESSION_SCENES];     // texts in scene_text, one behind the other
    uint32_t    scene_count, scene_bytes;
    char        scene_text[SESSION_SCENE_BYTES];
    ClipTable   clips;
    Sparks      sparks;                 // for the picture only: neither saved nor hashed, and no script can ask for them
    Trails      trails;                 // the same
    RoomArt    *art;                    // for where a blade in a hand is. NULL: nobody draws
    struct { PlatView view; int width, height; float alpha; } picture;                // the one that session_draw makes now, for host_to_screen and host_view
    bool        pad;                    // the last tick heard a gamepad. For the names of keys in a picture only
};
#endif
