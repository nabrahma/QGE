// How long the animations of a project are: clips.txt. The rules wait for the end of a clip, so its length is part of the game and
// must be the same on a machine that never saw the model. That is why it is a text next to the scripts and not asked from a model.
#include "session/room.h"
#include <string.h>

static const char FIRST[] = "# Written by QGE: how many seconds each animation lasts, for the rules. Keep this file together with the scripts.\n";

static int order(const ClipLength *a, const char *model, const char *clip) {
    const int by_model = strcmp(a->model, model);
    return by_model ? by_model : strcmp(a->clip, clip);
}
static uint32_t place(const ClipTable *t, const char *model, const char *clip) {     // of the first one that is not before it
    uint32_t low = 0, high = t->count;
    while (low < high) {
        const uint32_t middle = (low + high) / 2;
        if (order(&t->list[middle], model, clip) < 0) low = middle + 1;
        else high = middle;
    }
    return low;
}

float clips_find(const ClipTable *t, const char *model, const char *clip) {
    const uint32_t at = place(t, model, clip);
    return at < t->count && order(&t->list[at], model, clip) == 0 ? t->list[at].seconds : 0;
}

// A name that comes back from the file as it went in: text_line cuts spaces at the ends and stops at '='.
static bool writable(const char *name, uint32_t bytes, uint32_t cap, bool section) {
    if (bytes == 0 || bytes >= cap || (!section && (name[0] == '#' || name[0] == '[')) || name[0] == ' ' || name[bytes - 1] == ' ') return false;
    for (uint32_t i = 0; i < bytes; i++)
        if ((uint8_t)name[i] < 32 || (!section && name[i] == '=')) return false;
    return true;
}

bool clips_put(ClipTable *t, const char *model, uint32_t model_bytes, const char *clip, uint32_t clip_bytes, float seconds) {
    if (!writable(model, model_bytes, ASSET_NAME, true) || !writable(clip, clip_bytes, THING_NAME, false) || !(seconds > 0 && seconds <= 3600)) return false;
    ClipLength c = {.seconds = seconds};
    memcpy(c.model, model, model_bytes);
    memcpy(c.clip, clip, clip_bytes);
    const uint32_t at = place(t, c.model, c.clip);
    if (at < t->count && order(&t->list[at], c.model, c.clip) == 0) {
        if (t->list[at].seconds == seconds) return false;
        t->list[at].seconds = seconds;
        return true;
    }
    if (t->count == CLIP_LENGTHS) return false;
    memmove(&t->list[at + 1], &t->list[at], (t->count - at) * sizeof *t->list);
    t->list[at] = c;
    t->count++;
    return true;
}

void clips_read(ClipTable *t, const char *text, size_t bytes) {
    const char *at = text, *end = text + bytes, *model = NULL;
    uint32_t model_bytes = 0;
    for (TextLine line = {0}; text_line(&at, end, &line);) {
        if (line.section) model = line.key, model_bytes = line.key_bytes;
        float seconds;
        const char *value = line.value;
        if (!line.section && model && line.key && value && text_number(&value, line.value + line.value_bytes, &seconds)) clips_put(t, model, model_bytes, line.key, line.key_bytes, seconds);
    }
}

size_t clips_write(const ClipTable *t, char *out, size_t cap) {
    size_t used = 0;
#define PUT(from, bytes) do { const size_t n_ = (bytes); if (n_ >= cap - used) return 0; memcpy(out + used, from, n_); used += n_; } while (0)
    PUT(FIRST, sizeof FIRST - 1);
    for (uint32_t i = 0; i < t->count; i++) {
        const ClipLength *c = &t->list[i];
        char number[48];
        text_put_number(number, sizeof number, c->seconds);
        if (i == 0 || strcmp(c->model, c[-1].model) != 0) {
            PUT("\n[", 2);
            PUT(c->model, strlen(c->model));
            PUT("]\n", 2);
        }
        PUT(c->clip, strlen(c->clip));
        PUT(" = ", 3);
        PUT(number, strlen(number));
        PUT("\n", 1);
    }
#undef PUT
    out[used] = 0;
    return used;
}
