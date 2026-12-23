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

bool files_start(void);                              // the file thread
void files_stop(void);                               // finishes what was asked for first, so no save is lost

// The device that calls audio_mix. silent: miniaudio's own null device, a real thread without a sound card.
bool     speakers_open(bool silent);
void     speakers_close(void);
uint32_t speakers_allocations(void);                 // heap calls miniaudio made so far
#endif
