// The files of the saved games: save.qgs, save-2.qgs and save-3.qgs, each with the one of the last time beside it, save.qgs.before.
// Nothing here ever writes over a save or throws one away but save_erase, and that only on the player's word.
#include "ship/inner.h"
#include <stdio.h>
#include <string.h>

bool save_path(char out[SAVE_PATH], const char *folder, int place) {
    const int n = place == 0 ? snprintf(out, SAVE_PATH, "%ssave.qgs", folder) : snprintf(out, SAVE_PATH, "%ssave-%d.qgs", folder, place + 1);
    return place >= 0 && place < SAVE_PLACES && n > 0 && n < SAVE_PATH;
}
bool save_before(char out[SAVE_PATH], const char *path) { return (size_t)snprintf(out, SAVE_PATH, "%s.before", path) < SAVE_PATH; }

uint64_t save_pause_ns = 50000000;
// A program that looks for viruses, or copies files elsewhere, may hold it for a moment.
int64_t save_read(const char *path, void *dst, size_t cap, int tries) {
    const int64_t size = plat_file_size(path);
    if (size < 0) return SAVE_NONE;
    if (size > (int64_t)cap) return SAVE_DAMAGED;          // no version ever wrote one like this
    for (int i = 0; i < tries; i++) {
        if (i) plat_sleep_ns(save_pause_ns);
        const int64_t bytes = plat_read_file(path, dst, cap);
        if (bytes >= 0) return bytes;
    }
    return SAVE_BUSY;
}

// It stays on the disk under a name of its own, for whoever wants to look at it. False: it cannot be moved.
bool save_put_aside(const char *path) {
    char aside[SAVE_PATH + 16];
    for (int i = 1; i < 100; i++) {
        snprintf(aside, sizeof aside, i == 1 ? "%s.damaged" : "%s.damaged%d", path, i);
        if (plat_file_size(aside) < 0) return plat_rename(path, aside);
    }
    return false;
}

void save_look(SavedGame *out, const char *folder, int place, void *buffer, size_t cap) {
    char path[2][SAVE_PATH];
    *out = (SavedGame){0};
    if (!save_path(path[0], folder, place) || !save_before(path[1], path[0])) return;
    for (int i = 0; i < 2 && !out->readable; i++) {        // the one before counts when the last one is damaged, for it is what would be loaded
        const int64_t bytes = save_read(path[i], buffer, cap, 1);
        SaveInfo info;
        if (bytes == SAVE_NONE) continue;
        out->there = true;
        if (bytes == SAVE_BUSY) return;                    // nobody knows what it is, so nobody says that it is another one
        uint64_t when;
        if (bytes < 0 || !session_save_info(buffer, (size_t)bytes, &info) || plat_file_time(path[i], &when) < 0) continue;
        out->readable = true;
        out->ticks = info.ticks;
        plat_day_text(when, out->day);
    }
}

int save_newest(const char *folder) {
    uint64_t best = 0, when;
    int place = 0;
    char path[SAVE_PATH];
    for (int i = 0; i < SAVE_PLACES; i++)
        if (save_path(path, folder, i) && plat_file_time(path, &when) >= 0 && when > best) best = when, place = i;
    return place;
}

static bool gone(const char *path) {
    for (int i = 0; i < 10 && plat_file_size(path) >= 0; i++) {
        if (i) plat_sleep_ns(save_pause_ns);
        plat_delete(path);
    }
    return plat_file_size(path) < 0;
}
// First the one before: when the power goes off in the middle, the game is still there as a whole, and not back from the week before.
bool save_erase(const char *folder, int place) {
    char path[SAVE_PATH], before[SAVE_PATH], half[SAVE_PATH + 8];
    if (!save_path(path, folder, place) || !save_before(before, path)) return false;
    snprintf(half, sizeof half, "%s.tmp", path);           // of a save that was cut off
    return gone(before) && gone(path) && (gone(half), true);
}
