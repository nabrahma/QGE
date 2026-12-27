// Private to src/session: what the files that draw a room share. The public part is in session.h.
#ifndef QGE_SESSION_ROOM_H
#define QGE_SESSION_ROOM_H
#include "assets/assets.h"
#include "session/session.h"

// ---- clips.c: how long the animations are ----
enum { CLIP_LENGTHS = 4096 };                                       // of all models of a project together
typedef struct { char model[ASSET_NAME], clip[THING_NAME]; float seconds; } ClipLength;
typedef struct { uint32_t count; ClipLength list[CLIP_LENGTHS]; } ClipTable;      // by model, then clip
float  clips_find(const ClipTable *t, const char *model, const char *clip);       // 0 = nobody knows
bool   clips_put(ClipTable *t, const char *model, uint32_t model_bytes, const char *clip, uint32_t clip_bytes, float seconds);   // false: it was so already, or it cannot be written down
void   clips_read(ClipTable *t, const char *text, size_t bytes);    // adds to what is there. Any bytes are safe input, and lines that make no sense are passed over
size_t clips_write(const ClipTable *t, char *out, size_t cap);      // 0 = it does not fit

// ---- art.c: the cooked models and images of the project ----
#define ART_MISSING_COLOR 0xFFF020FFu                               // a bright pink that nobody paints, red in the low byte
typedef struct {
    char     name[ASSET_NAME];                                      // without folder and ending
    Handle   handle;                                                // 0: the file is damaged or did not fit
    bool     image;
    uint32_t w, h, columns, rows;                                   // of an image; columns and rows from the name of its file
} ArtFile;
const ArtFile *art_find(const RoomArt *art, const char *name, bool image);
void           art_missing(RoomArt *art, const char *what, const char *name, const char *model);     // once in the log for each name; model "" = it is no part of one
void           art_full(RoomArt *art, const char *what);            // once in the log for each `what`: the picture has no room for more of them

bool           art_project(const char *cooked_folder, char *path, size_t cap);     // the project.qge that belongs to <project>/.qge/cooked/, with the '/' at its end

// ---- pictures.c: the same images, as session_draw shows them ----
// One picture of an image in the size that fits this many pixels, as Inst.uv. False: there is no such image, and that is in the log once.
typedef struct { uint16_t uv[4], layer; uint32_t w, h; } PictureCut;       // layer: Inst.tex. w, h: of one picture in full size, in texels
void pictures_layers(Pictures *p, uint32_t most);                   // for tests of what happens when there is no room for all
bool pictures_find(Pictures *p, const char *name, int32_t frame, int32_t columns, int32_t rows, float pixels, bool flip, PictureCut *out);      // columns 0: as the name of its file says. pixels: how wide it is drawn

// ---- room.c: sparks ----
enum { SPARK_BURSTS = 64 };                                         // at the same time; a new one takes the place of the oldest
typedef struct { ScriptSparks what; uint32_t tick, number, order, room; } Burst;  // order: among those of the same tick. room: they end with it
typedef struct { Burst bursts[SPARK_BURSTS]; uint32_t next; } Sparks;
void sparks_start(Sparks *s, const ScriptSparks *burst, uint32_t tick, uint32_t room);
void sparks_draw(List3D *l, const World *w, const Sparks *s, RoomArt *art, uint32_t tick, uint32_t room, float alpha);

// ---- trails.c: what fast things leave in the air ----
// Kept from tick to tick, for the picture only: neither saved nor hashed, and no script can ask for it. After a tick was taken back, what
// came after it is not looked at any more, and is written over.
enum { TRAILS = 32, TRAIL_TICKS = 64, TRAIL_PARTS = 4 };          // parts: a blade goes around in three ticks, so it is asked in between too
typedef struct {
    uint32_t id, room, color;
    float    seconds, width, glow;
    bool     blade, swings;                                         // swings: it turns or hangs on somebody, so between two ticks it goes round
    uint32_t tick[TRAIL_TICKS];                                     // of each place, or UINT32_MAX
    float    at[TRAIL_TICKS * TRAIL_PARTS][3], to[TRAIL_TICKS * TRAIL_PARTS][3];
} Trail;
typedef struct { Trail list[TRAILS]; } Trails;
void trails_note(Trails *t, const World *w, RoomArt *art, uint32_t tick, uint32_t room);           // after every tick
void trails_draw(List3D *l, const Trails *t, uint32_t tick, uint32_t room, float alpha);

// ---- session.c, for tests ----
void session_save_seal(void *save, size_t len);                     // makes the marks of a changed save right again
#endif
