// A stand-in for the library of Steam, with the functions of steam_api_flat.h that src/ship/steam.c asks for, written after Valve's pages.
// It knows two achievements, one of them the player has already, and needs three seconds before it knows its own list. The test asks it
// what it was told. No line of Valve's is in it.
#include <stdbool.h>
#include <string.h>

#ifdef _WIN32
#define SAYS __declspec(dllexport)
#else
#define SAYS __attribute__((visibility("default")))
#endif

static int stats, runs, stores, ends, ready_after = 3, asked;
static bool has[2] = {false, true}, waits[2];
static int which(const char *id) { return strcmp(id, "FIRST_FIRE") == 0 ? 0 : strcmp(id, "OLD_FRIEND") == 0 ? 1 : -1; }

SAYS int  SteamAPI_InitFlat(char *why) { return why[0] = 0, 0; }
SAYS void SteamAPI_Shutdown(void) { ends++; }
SAYS void SteamAPI_RunCallbacks(void) { runs++; }
SAYS void *SteamAPI_SteamUserStats_v013(void) { return &stats; }
SAYS bool SteamAPI_ISteamUserStats_GetAchievement(void *self, const char *id, bool *done) {
    const int i = which(id);
    if (self != &stats || (i == 0 && asked++ < ready_after) || i < 0) return false;
    return *done = has[i], true;
}
SAYS bool SteamAPI_ISteamUserStats_SetAchievement(void *self, const char *id) {
    const int i = which(id);
    return self == &stats && i >= 0 && (waits[i] = true);
}
SAYS bool SteamAPI_ISteamUserStats_StoreStats(void *self) {
    for (int i = 0; i < 2; i++) has[i] |= waits[i];
    return self == &stats && ++stores;
}
// ---- its news, one by one ----
typedef struct { int user, kind; const unsigned char *data; int bytes; } News;
static unsigned char overlay[12];
static int by_hand, news, held;
SAYS void SteamAPI_ManualDispatch_Init(void) { by_hand = 1; }
SAYS int  SteamAPI_GetHSteamPipe(void) { return 7; }
SAYS void SteamAPI_ManualDispatch_RunFrame(int pipe) { runs += by_hand && pipe == 7; }
SAYS bool SteamAPI_ManualDispatch_GetNextCallback(int pipe, void *news_of) {
    News *out = news_of;
    if (pipe != 7 || !news || held) return false;          // whoever does not let go of one gets no other
    const bool other = news == 2;                          // one that nobody asked for comes first
    out->user = 1, out->kind = other ? 304 : 331, out->data = overlay, out->bytes = other ? 0 : (int)sizeof overlay;
    held = 1;
    return true;
}
SAYS void SteamAPI_ManualDispatch_FreeLastCallback(int pipe) { if (pipe == 7 && held) held = 0, news--; }
SAYS void fake_steam_overlay(bool open) { overlay[0] = open, news = 2; }

SAYS void fake_steam_told(int out[4]) { out[0] = has[0], out[1] = runs, out[2] = stores, out[3] = ends; }
