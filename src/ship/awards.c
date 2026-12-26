// Which achievements the player has: one id in each line of achievements.txt, next to the saved game. No part of a save, so a new game
// keeps them. An id that this version does not know stays in the file, for another version may.
#include "ship/inner.h"
#include <stdio.h>
#include <string.h>

void awards_open(Awards *a, const char *path, const Achievement *list, uint32_t count) {
    memset(a, 0, sizeof *a);
    a->request = -1;
    a->list = list, a->count = count;
    snprintf(a->path, sizeof a->path, "%s", path);
    const int64_t bytes = plat_file_size(path) < 0 ? 0 : plat_read_file(path, a->text, sizeof a->text - 1);
    a->bytes = bytes > 0 ? (size_t)bytes : 0;
    if (memchr(a->text, 0, a->bytes)) a->bytes = strlen(a->text);         // no text at all: what is before the first zero counts
    if (a->bytes && a->text[a->bytes - 1] != '\n') a->text[a->bytes++] = '\n';        // somebody cut it off, or wrote it himself
    a->text[a->bytes < sizeof a->text ? a->bytes : sizeof a->text - 1] = 0;
    for (const char *at = a->text, *end; (end = strchr(at, '\n')) != NULL; at = end + 1) {
        size_t n = (size_t)(end - at);
        if (n && at[n - 1] == '\r') n--;
        for (uint32_t i = 0; i < count; i++) if (strlen(list[i].id) == n && memcmp(list[i].id, at, n) == 0) a->done[i] = true;
    }
}

bool awards_add(Awards *a, uint32_t i) {                  // true: it is new
    if (i >= a->count || a->done[i]) return false;
    a->done[i] = true;
    const size_t n = strlen(a->list[i].id);
    if (a->bytes + n + 1 < sizeof a->text) {               // it holds a hundred of the longest twice; what somebody else filled it with is not ours to throw away
        memcpy(a->text + a->bytes, a->list[i].id, n);
        a->text[a->bytes + n] = '\n';
        a->bytes += n + 1;
        a->changed = true;
    }
    return true;
}

uint32_t awards_count(const Awards *a) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < a->count; i++) n += a->done[i];
    return n;
}

void awards_keep(Awards *a) {                              // every frame. Nothing is touched while there is nothing new
    if (a->request >= 0 && plat_file_poll(a->request).state != FILE_PENDING) a->request = -1;
    if (!a->changed || a->request >= 0) return;
    memcpy(a->going, a->text, a->bytes);
    a->request = plat_file_write(a->path, a->going, a->bytes);
    a->changed = a->request < 0;
}
void awards_close(Awards *a) {                             // the file thread has nothing to do any more
    if (a->changed) plat_write_file(a->path, a->text, a->bytes);
    a->changed = false;
}
