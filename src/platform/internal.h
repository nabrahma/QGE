// What the files of this module share. Not for other modules.
#ifndef QGE_PLATFORM_INTERNAL_H
#define QGE_PLATFORM_INTERNAL_H
#include "platform/platform.h"

bool plat_fail(const char *what, const char *why);   // text for plat_error; main thread only; returns false
bool plat_is_null(void);                             // the null backend, or none yet

union SDL_Event;
void events_clear(void);                             // desktop.c: a new poll begins
void events_add(const union SDL_Event *e, float density);
void desktop_stop(void);
void hear_the_end(void);                              // desktop.c: from now on session_ends() is true when Windows shuts down
bool session_ends(void);                             // once

// What a stick reports, -32768 to 32767, as InputFrame has it. rest: how far from the middle it may be while nobody touches it,
// as XInput advises for the two sticks. True: it is pushed beyond half, so somebody means it.
#define STICK_REST_LEFT (7849 / 32767.0f)
#define STICK_REST_RIGHT (8689 / 32767.0f)
bool pad_stick(int x, int y, float rest, int8_t *out_x, int8_t *out_y);

void box_lines(const char *text, char *out, size_t cap);                                  // desktop.c: the same text in lines of at most BOX_LETTERS, broken at spaces
enum { BOX_LETTERS = 76 };
bool folder_url(const char *folder, char *out, size_t cap);                              // desktop.c: as the program that shows folders wants it
bool files_start(void);                              // the file thread
void files_stop(void);                               // finishes what was asked for first, so no save is lost
bool files_on_disk(const char *path, char disk[1024]);   // where a path leads on the disk: pack:/name is next to the program
// What is packed into the program below this folder, one after the other: *at starts with 0. A folder may come many times.
bool files_packed_child(const char *folder, uint32_t *at, char name[256], bool *is_folder);
// crash.c: true: the file thread may put a new file in the place of `path`, and then says crash_moved. False: the program has just crashed, and this is its log.
bool crash_may_move(const char *path);
void crash_moved(void);
bool files_use_pack(const void *bytes, size_t size); // for tests: instead of the files packed into this program; NULL = those again

// echo.c, for the audio thread: the echo of a room, for two ears in whole numbers.
void echo_clear(void);
void echo_set(float amount, float seconds);
void echo_mix(int32_t *sum, const int32_t *sent, uint32_t frames);

// The device that calls audio_mix. silent: miniaudio's own null device, a real thread without a sound card.
// false: there is none now. It is looked for again all the time, until speakers_close, and one that stops is, too.
bool     speakers_open(bool silent);
void     speakers_close(void);                       // waits for the audio thread
typedef enum { SPEAKERS_NO_NEWS, SPEAKERS_LOST, SPEAKERS_THERE } SpeakersNews;
SpeakersNews speakers_news(void);                    // LOST: nobody calls audio_mix any more. THERE: somebody will, after the answer
void     speakers_answer(void);                      // main thread, to LOST and THERE: it has the mixer now, or has let go of it
void     speakers_pull(bool out);                    // for tests: as if somebody pulled the plug, or put it back
void     audio_look(void);                           // audio.c, once per frame: what became of the speakers
uint32_t speakers_allocations(void);                 // heap calls miniaudio made so far
bool     audio_init_silent(void);                    // for tests: audio_init with that null device
#endif
