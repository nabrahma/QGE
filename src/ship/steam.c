// Steam: its achievements, and its overlay, which opens over the game and takes the keys. When the library that Valve gives to those who sell there lies next to the game: steam_api64.dll, or
// libsteam_api.so. QGE carries no line of it, for it may not be passed on, and without it the game is the same but for this. The names of
// its functions are those of steam_api_flat.h. Written after Valve's pages, and tried with a stand-in, not with Steam itself.
#include "ship/inner.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
static const char LIBRARY[] = "steam_api64.dll";
#define STEAM_CALL __cdecl
#else
static const char LIBRARY[] = "libsteam_api.so";
#define STEAM_CALL
#endif
static const uint64_t AGAIN_NS = 1000000000;
typedef struct { int32_t user, kind; const uint8_t *data; int32_t bytes, zero; } SteamNews;            // CallbackMsg_t
enum { OVERLAY = 331 };                                    // GameOverlayActivated_t: its first byte says whether it is open

static struct {
    void  *library, *stats;
    int    (STEAM_CALL *init)(char why[1024]);             // 0 = it works
    bool   (STEAM_CALL *old_init)(void);
    void   (STEAM_CALL *run)(void), (STEAM_CALL *shutdown)(void);
    // Its news, taken one by one: the other way wants a class of C++. Libraries before version 1.48 have none of these, and then the overlay opens without a word.
    void   (STEAM_CALL *by_hand)(void), (STEAM_CALL *look)(int32_t pipe), (STEAM_CALL *let_go)(int32_t pipe);
    int32_t (STEAM_CALL *pipe_of)(void);
    bool   (STEAM_CALL *next)(int32_t pipe, void *news);               // a SteamNews
    int32_t pipe;                                          // 0 = the old way
    void  *(STEAM_CALL *stats_of)(void);
    bool   (STEAM_CALL *request)(void *stats);             // only libraries before version 1.61 have it, and want it
    bool   (STEAM_CALL *get)(void *stats, const char *id, bool *done), (STEAM_CALL *set)(void *stats, const char *id), (STEAM_CALL *store)(void *stats);
    bool   knows[ACHIEVEMENTS];                            // Steam has this one
    uint64_t tried_ns;
} steam;

static bool find(const char *name, void *function) {       // C has no cast from a pointer to data to one to a function, but the bytes are the same
    void *at = plat_library_function(steam.library, name);
    memcpy(function, &at, sizeof at);
    return at != NULL;
}

void steam_open(const char *folder) {
    char path[1024], why[1024] = "";
    memset(&steam, 0, sizeof steam);
    if ((size_t)snprintf(path, sizeof path, "%s%s", folder, LIBRARY) >= sizeof path || plat_file_size(path) < 0) return;       // the usual case
    if (!(steam.library = plat_library_open(path))) { plat_log(plat_error()); return; }
    // The number goes up when Valve changes what is behind it. What is asked for here has been the same for ten years.
    char name[64];
    for (int version = 15; version >= 11 && !steam.stats_of; version--) {
        snprintf(name, sizeof name, "SteamAPI_SteamUserStats_v%03d", version);
        find(name, &steam.stats_of);
    }
    const bool starts = find("SteamAPI_InitFlat", &steam.init) || find("SteamAPI_Init", &steam.old_init);
    find("SteamAPI_ISteamUserStats_RequestCurrentStats", &steam.request);
    const bool achieves = steam.stats_of && find("SteamAPI_ISteamUserStats_GetAchievement", &steam.get) && find("SteamAPI_ISteamUserStats_SetAchievement", &steam.set) && find("SteamAPI_ISteamUserStats_StoreStats", &steam.store);
    if (!starts || !find("SteamAPI_RunCallbacks", &steam.run) || !find("SteamAPI_Shutdown", &steam.shutdown)) {
        plat_log("the library of Steam is not one that QGE knows, so the game goes on without Steam");
        plat_library_close(steam.library);
        memset(&steam, 0, sizeof steam);
        return;
    }
    if (steam.init ? steam.init(why) != 0 : !steam.old_init()) {              // Steam does not run, or does not know this game
        char text[1200];
        why[sizeof why - 1] = 0;
        snprintf(text, sizeof text, "Steam: %s. The game goes on without it", why[0] ? why : "it does not run");
        plat_log(text);
        plat_library_close(steam.library);
        memset(&steam, 0, sizeof steam);
        return;
    }
    steam.stats = achieves ? steam.stats_of() : NULL;
    if (steam.stats && steam.request) steam.request(steam.stats);
    if (find("SteamAPI_ManualDispatch_Init", &steam.by_hand) && find("SteamAPI_ManualDispatch_RunFrame", &steam.look) && find("SteamAPI_ManualDispatch_GetNextCallback", &steam.next)
        && find("SteamAPI_ManualDispatch_FreeLastCallback", &steam.let_go) && find("SteamAPI_GetHSteamPipe", &steam.pipe_of)) {
        steam.by_hand();
        steam.pipe = steam.pipe_of();
    }
    plat_log(achieves ? "Steam is there" : "Steam is there, but its library knows no achievements that QGE knows");
}

// Once a second it is told what it does not have yet, until it takes it: right after the start it may not know its own list. What it has and
// this computer does not comes from another one.
bool steam_frame(Awards *a, uint64_t now_ns) {
    bool opened = false;
    if (!steam.library) return false;
    if (steam.pipe) {
        steam.look(steam.pipe);
        for (SteamNews news = {0}; steam.next(steam.pipe, &news); steam.let_go(steam.pipe))
            if (news.kind == OVERLAY && news.data && news.bytes > 0) opened = news.data[0] != 0;
    } else steam.run();
    if (!steam.stats || (steam.tried_ns && now_ns - steam.tried_ns < AGAIN_NS)) return opened;
    steam.tried_ns = now_ns ? now_ns : 1;
    bool news = false;
    for (uint32_t i = 0; i < a->count; i++) {
        bool done = false;
        if (steam.knows[i] || !steam.get(steam.stats, a->list[i].id, &done)) continue;
        if (done) steam.knows[i] = true, awards_add(a, i);
        else if (a->done[i] && steam.set(steam.stats, a->list[i].id)) news = true;
    }
    if (news) steam.store(steam.stats);                    // in the next second it is asked whether it has them
    return opened;
}

void steam_close(void) {
    if (!steam.library) return;
    steam.shutdown();
    plat_library_close(steam.library);
    memset(&steam, 0, sizeof steam);
}
