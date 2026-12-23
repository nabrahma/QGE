// Private to assets.
#ifndef QGE_ASSETS_WATCH_H
#define QGE_ASSETS_WATCH_H
#include "assets/assets.h"
int32_t watcher_add_loaded(Watcher *w, const char *path, const void *content, size_t bytes);   // when it has just been read
bool    watcher_idle(const Watcher *w);   // for tests: this sweep is over and nothing is being read
#endif
