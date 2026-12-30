// What a program with buttons needs from the system: keys and letters, the clipboard, cursors, folders, dialogs and other
// programs. Only the editor uses it, and plat_work commands, so unlike files.c it may allocate and wait.
#ifndef _WIN32
#define _GNU_SOURCE                                  // readlink, realpath
#endif
#include "platform/internal.h"
#include <SDL3/SDL.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#undef MOD_SHIFT                                     // these two are numbers of its own there, 4 and 1, and Shift was taken for Alt
#undef MOD_ALT
#else
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

enum { PATH_BYTES = 1024, TEXT_BYTES = 8192 };

static struct {
    PlatEvent    events[PLAT_EVENTS];
    uint32_t     count;
    char         text[TEXT_BYTES];
    uint32_t     text_used;
    SDL_Cursor  *cursors[CURSOR_COUNT];
    PlatCursor   cursor;
    char        *pasted, *copied;
    SDL_Process *process;
    char        *output;                              // of the process so far
    size_t       output_bytes;
    SDL_Mutex   *answer_lock;                         // the dialog may answer from another thread
    char         answer[PATH_BYTES];
    bool         answered;
    int          width, height;                       // of the window when it is not maximised
    SDL_Window  *splash;
} D;

// ---- events ----
void events_clear(void) { D.count = D.text_used = 0; }

static const char *keep(const char *text) {
    size_t n = strlen(text) + 1;
    if (n > TEXT_BYTES - D.text_used) return "";
    char *at = D.text + D.text_used;
    memcpy(at, text, n);
    D.text_used += (uint32_t)n;
    return at;
}

// SDL gives the number pad codes of its own, and leaves it to us what Num Lock does.
static char keypad_of(SDL_Keycode key) {
    if (key >= SDLK_KP_1 && key <= SDLK_KP_9) return (char)('1' + (key - SDLK_KP_1));
    return key == SDLK_KP_0 ? '0' : key == SDLK_KP_PERIOD ? '.' : key == SDLK_KP_PLUS ? '+' : key == SDLK_KP_MINUS ? '-' : 0;
}
static uint16_t key_of_keypad(char pad, bool digits) {
    static const uint16_t OTHER[] = {0, PKEY_END, PKEY_DOWN, PKEY_PAGE_DOWN, PKEY_LEFT, 0, PKEY_RIGHT, PKEY_HOME, PKEY_UP, PKEY_PAGE_UP};
    if (digits || pad == '+' || pad == '-') return (uint16_t)pad;
    return pad == '.' ? PKEY_DELETE : OTHER[pad - '0'];
}

static uint16_t key_of(SDL_Keycode key) {
    if (key < 128) return (uint16_t)key;              // SDL's codes for characters are the characters
    if (key >= SDLK_F1 && key <= SDLK_F12) return (uint16_t)(PKEY_F1 + (key - SDLK_F1));
    switch (key) {
    case SDLK_LEFT: return PKEY_LEFT;
    case SDLK_RIGHT: return PKEY_RIGHT;
    case SDLK_UP: return PKEY_UP;
    case SDLK_DOWN: return PKEY_DOWN;
    case SDLK_HOME: return PKEY_HOME;
    case SDLK_END: return PKEY_END;
    case SDLK_PAGEUP: return PKEY_PAGE_UP;
    case SDLK_PAGEDOWN: return PKEY_PAGE_DOWN;
    case SDLK_KP_ENTER: return PKEY_ENTER;
    default: return 0;
    }
}

static uint8_t mods_of(SDL_Keymod mod) {
    return (uint8_t)((mod & SDL_KMOD_SHIFT ? MOD_SHIFT : 0) | (mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI) ? MOD_CTRL : 0) | (mod & SDL_KMOD_ALT ? MOD_ALT : 0));
}

uint8_t plat_mods(void) { return plat_window() ? mods_of(SDL_GetModState()) : 0; }

static uint8_t button_of(uint8_t button) { return button == SDL_BUTTON_LEFT ? 1 : button == SDL_BUTTON_RIGHT ? 2 : button == SDL_BUTTON_MIDDLE ? 3 : 0; }

void events_add(const SDL_Event *e, float density) {
    PlatEvent out = {.mods = mods_of(SDL_GetModState())};
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        out.kind = e->key.down ? EVENT_KEY : EVENT_KEY_UP;
        out.keypad = keypad_of(e->key.key);
        out.key = out.keypad ? key_of_keypad(out.keypad, (e->key.mod & SDL_KMOD_NUM) != 0) : key_of(e->key.key);
        out.mods = mods_of(e->key.mod);
        out.repeat = e->key.repeat;
        if (!out.key && !out.keypad) return;
        break;
    case SDL_EVENT_TEXT_INPUT:
        out.kind = EVENT_TEXT;
        out.text = keep(e->text.text);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        out.kind = e->button.down ? EVENT_BUTTON : EVENT_BUTTON_UP;
        out.button = button_of(e->button.button);
        out.clicks = e->button.clicks;
        out.x = e->button.x * density;
        out.y = e->button.y * density;
        if (!out.button) return;
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        out.kind = EVENT_WHEEL;
        out.x = e->wheel.x;
        out.y = e->wheel.y;
        break;
    case SDL_EVENT_DROP_FILE:
        out.kind = EVENT_FILE;
        out.text = keep(e->drop.data);
        out.x = e->drop.x * density;
        out.y = e->drop.y * density;
        break;
    default: return;
    }
    if (D.count < PLAT_EVENTS) D.events[D.count++] = out;
}

uint32_t plat_events(const PlatEvent **events) {
    *events = D.events;
    return D.count;
}

// ---- the window ----
float plat_ui_scale(void) {
    float scale = plat_window() ? SDL_GetWindowDisplayScale(plat_window()) : 1;
    return scale > 0 ? scale : 1;
}

void plat_set_title(const char *title) {
    if (plat_window()) SDL_SetWindowTitle(plat_window(), title);
}

void plat_fit_window(void) {
    int w = 0, h = 0;
    SDL_Rect room;
    if (!plat_window() || !SDL_GetWindowSize(plat_window(), &w, &h) || !SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(plat_window()), &room)) return;
    if (w < 1 || h < 1 || room.w < 1 || room.h < 1 || (w <= room.w && h <= room.h)) return;
    const float across = (float)room.w / (float)w, down = (float)room.h / (float)h, part = (across < down ? across : down) * 0.92f;          // the rest is for its title and borders
    SDL_SetWindowSize(plat_window(), (int)((float)w * part), (int)((float)h * part));
    SDL_SetWindowPosition(plat_window(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}
void plat_place_window(int width, int height, bool maximised) {
    SDL_Window *window = plat_window();
    if (!window) return;
    if (width > 0 && height > 0) {
        SDL_SetWindowSize(window, width, height);
        SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        D.width = width, D.height = height;
    }
    if (maximised) SDL_MaximizeWindow(window);
    SDL_ShowWindow(window);
}

bool plat_window_place(int *width, int *height) {
    SDL_Window *window = plat_window();
    bool maximised = window && (SDL_GetWindowFlags(window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED));
    if (window && !maximised) SDL_GetWindowSize(window, &D.width, &D.height);
    *width = D.width, *height = D.height;
    return maximised;
}

void plat_set_icon(const uint8_t *rgba, int side) {
    SDL_Surface *icon = plat_window() ? SDL_CreateSurfaceFrom(side, side, SDL_PIXELFORMAT_RGBA32, (void *)(uintptr_t)rgba, side * 4) : NULL;
    if (icon) SDL_SetWindowIcon(plat_window(), icon);
    SDL_DestroySurface(icon);
}

void plat_fullscreen(bool on) {
    if (plat_window()) SDL_SetWindowFullscreen(plat_window(), on);              // the mode of the desktop: no other resolution, and Alt+Tab is quick
}
bool plat_is_fullscreen(void) { return plat_window() && SDL_GetWindowFlags(plat_window()) & SDL_WINDOW_FULLSCREEN; }

void plat_to_front(void) {
    if (!plat_window()) return;
    if (SDL_GetWindowFlags(plat_window()) & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(plat_window());
    SDL_RaiseWindow(plat_window());
}
void plat_let_front(void) {
#ifdef _WIN32
    AllowSetForegroundWindow(ASFW_ANY);
#endif
}

// ---- the splash ----
bool plat_splash_open(int width, int height, int *w, int *h) {
    if (plat_is_null() || D.splash) return false;
    const float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()), units = scale > 0 ? scale : 1;
    D.splash = SDL_CreateWindow("", (int)((float)width * units), (int)((float)height * units), SDL_WINDOW_BORDERLESS | SDL_WINDOW_HIDDEN);
    SDL_Surface *surface = D.splash ? SDL_GetWindowSurface(D.splash) : NULL;
    if (!surface) { plat_splash_close(); return false; }
    *w = surface->w, *h = surface->h;
    return true;
}
void plat_splash_show(const uint8_t *rgba) {
    SDL_Surface *surface = D.splash ? SDL_GetWindowSurface(D.splash) : NULL;
    if (!surface || !SDL_ConvertPixels(surface->w, surface->h, SDL_PIXELFORMAT_RGBA32, rgba, surface->w * 4, surface->format, surface->pixels, surface->pitch)) return;
    SDL_ShowWindow(D.splash);
    SDL_UpdateWindowSurface(D.splash);
    SDL_PumpEvents();                                      // or some systems show it only when somebody asks for events the next time
    SDL_UpdateWindowSurface(D.splash);
}
void plat_splash_close(void) {
    if (D.splash) SDL_DestroyWindow(D.splash);
    D.splash = NULL;
}

void plat_smallest_window(int width, int height) {
    if (plat_window()) SDL_SetWindowMinimumSize(plat_window(), width, height);
}

void plat_wait(uint32_t ms) {
    if (plat_window()) SDL_WaitEventTimeout(NULL, (Sint32)ms);
}

void plat_text_input(bool on) {
    SDL_Window *window = plat_window();
    if (!window || SDL_TextInputActive(window) == on) return;
    if (on) SDL_StartTextInput(window);
    else SDL_StopTextInput(window);
}

void plat_cursor(PlatCursor cursor) {
    static const SDL_SystemCursor SHAPES[CURSOR_COUNT] = {SDL_SYSTEM_CURSOR_DEFAULT, SDL_SYSTEM_CURSOR_TEXT, SDL_SYSTEM_CURSOR_POINTER,
                                                          SDL_SYSTEM_CURSOR_EW_RESIZE, SDL_SYSTEM_CURSOR_NS_RESIZE, SDL_SYSTEM_CURSOR_MOVE};
    if (!plat_window() || (cursor == D.cursor && D.cursors[cursor])) return;
    if (!D.cursors[cursor]) D.cursors[cursor] = SDL_CreateSystemCursor(SHAPES[cursor]);
    if (D.cursors[cursor]) SDL_SetCursor(D.cursors[cursor]);
    D.cursor = cursor;
}

// Without a window, as in the tests, or while another program holds the clipboard, a copy still works inside this one.
bool plat_copy_text(const char *text) {
    char *old = D.copied;                                  // text may lie in it
    D.copied = SDL_SetClipboardText(text) ? NULL : SDL_strdup(text);
    SDL_free(old);
    return !D.copied || plat_fail("the clipboard", SDL_GetError());
}

const char *plat_paste_text(void) {
    if (D.copied) return D.copied;
    SDL_free(D.pasted);
    D.pasted = SDL_GetClipboardText();
    return D.pasted ? D.pasted : "";
}

char **plat_arguments(int argc, char **argv) {
#ifdef _WIN32
    static char text[8192], *args[17];
    int count = 0;
    size_t used = 0;
    wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!wide || count != argc || count > 16) return argv;                      // memory that lives as long as the program
    for (int i = 0; i < count; i++) {
        int n = WideCharToMultiByte(CP_UTF8, 0, wide[i], -1, text + used, (int)(sizeof text - used), NULL, NULL);
        if (n <= 0) return argv;
        args[i] = text + used;
        used += (size_t)n;
    }
    return args;
#else
    (void)argc;
    return argv;
#endif
}

const char *plat_exe_path(void) {
    static char path[PATH_BYTES];
#ifdef _WIN32
    wchar_t wide[PATH_BYTES];
    DWORD n = GetModuleFileNameW(NULL, wide, PATH_BYTES);
    if (n == 0 || n >= PATH_BYTES || !WideCharToMultiByte(CP_UTF8, 0, wide, -1, path, PATH_BYTES, NULL, NULL)) path[0] = 0;
    for (char *c = path; *c; c++)
        if (*c == '\\') *c = '/';
#else
    static const char GONE[] = " (deleted)";          // the kernel's remark when the build has replaced this program
    ssize_t n = readlink("/proc/self/exe", path, sizeof path - 1);
    path[n > 0 ? n : 0] = 0;
    size_t length = strlen(path), gone = sizeof GONE - 1;
    if (length > gone && strcmp(path + length - gone, GONE) == 0) path[length - gone] = 0;
#endif
    return path;
}

const char *plat_documents_folder(void) {
    static char folder[PATH_BYTES];
    const char *found = plat_is_null() ? NULL : SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    if (!found) found = plat_is_null() ? NULL : SDL_GetUserFolder(SDL_FOLDER_HOME);
    if (!found || (size_t)snprintf(folder, sizeof folder, "%s", found) >= sizeof folder) folder[0] = 0;
    for (char *c = folder; *c; c++)
        if (*c == '\\') *c = '/';
    size_t n = strlen(folder);
    if (n && n + 1 < sizeof folder && folder[n - 1] != '/') folder[n] = '/', folder[n + 1] = 0;
    return folder;
}

void *plat_library_open(const char *path) {
    void *library = SDL_LoadObject(path);
    if (!library) plat_fail(path, SDL_GetError());
    return library;
}
void *plat_library_function(void *library, const char *name) {
    const SDL_FunctionPointer function = SDL_LoadFunction(library, name);
    void *out;
    _Static_assert(sizeof out == sizeof function, "as on every system QGE runs on");
    memcpy(&out, &function, sizeof out);
    return out;
}
void plat_library_close(void *library) { SDL_UnloadObject(library); }

// "file:///home/Zoe/Game%20" and so on. '#', '?' and '%' mean something in such an address, and a game may be called "Lamp #9" or "100%". The other letters stay as they are.
bool folder_url(const char *folder, char *out, size_t cap) {
    size_t n = (size_t)snprintf(out, cap, "file:///");
    for (const char *c = folder[0] == '/' ? folder + 1 : folder; *c; c++) {
        if (n + 4 > cap) return false;
        if (*c == '#' || *c == '%' || *c == '?') n += (size_t)snprintf(out + n, cap - n, "%%%02X", (unsigned)*c);
        else out[n++] = *c, out[n] = 0;
    }
    return true;
}

void plat_show_in_folder(const char *path) {
    if (plat_is_null()) return;
    char url[3 * PATH_BYTES + 16], folder[PATH_BYTES];
    snprintf(folder, sizeof folder, "%s", path);
    if (!plat_is_folder(path)) {                           // a file. To open it would start it, when it is a program
#ifdef _WIN32
        wchar_t wide[PATH_BYTES], words[PATH_BYTES + 16];
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, PATH_BYTES) > 0) {
            for (wchar_t *c = wide; *c; c++)
                if (*c == L'/') *c = L'\\';
            swprintf_s(words, PATH_BYTES + 16, L"/select,\"%ls\"", wide);
            ShellExecuteW(NULL, NULL, L"explorer.exe", words, NULL, SW_SHOWNORMAL);
        }
        return;
#else
        char *slash = strrchr(folder, '/');
        if (slash) slash[1] = 0;
#endif
    }
    if (folder_url(folder, url, sizeof url)) SDL_OpenURL(url);
}

// ---- the console ----
#ifdef _WIN32
static bool own_console(void) {
    DWORD ids[2];
    return GetConsoleProcessList(ids, 2) < 2;         // 1: only this program is on it. 0: there is none
}

// What this program says goes into a file or to another program, which would wait for ever while a box waits for a person.
static bool somebody_reads(void) {
    HANDLE out = GetStdHandle(STD_ERROR_HANDLE);
    const DWORD type = out && out != INVALID_HANDLE_VALUE ? GetFileType(out) : FILE_TYPE_UNKNOWN;
    return type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE;
}
#endif

// Somebody started it with a double click and would see nothing at all: neither a console nor another program reads what it says.
static bool wants_box(void) {
#ifdef _WIN32
    return own_console() && !somebody_reads();
#else
    const char *driver = getenv("SDL_VIDEO_DRIVER"), *x = getenv("DISPLAY"), *wayland = getenv("WAYLAND_DISPLAY");
    return ((x && *x) || (wayland && *wayland)) && !(driver && *driver) && !isatty(STDERR_FILENO);
#endif
}

void plat_leave_console(void) {
#ifdef _WIN32
    if (own_console()) FreeConsole();
#endif
}

// SDL's own box on X11 breaks no line, and what is wider than the screen nobody can read. A word that is longer than a line, such as a path, stays whole.
void box_lines(const char *text, char *out, size_t cap) {
    size_t n = 0, space = 0;                               // space: where this line can be broken, 0 = nowhere
    int letters = 0;
    for (const char *c = text; *c && n + 1 < cap; c++) {
        out[n] = *c;
        if (*c == '\n') letters = 0, space = 0;
        else if (((uint8_t)*c & 0xC0) != 0x80) letters++;
        if (*c == ' ') space = n;
        n++;
        if (letters <= BOX_LETTERS || !space) continue;
        out[space] = '\n';
        letters = 0;
        for (size_t i = space + 1; i < n; i++) letters += ((uint8_t)out[i] & 0xC0) != 0x80;
        space = 0;
    }
    out[n] = 0;
}

void plat_stop_message(const char *title, const char *text) {
    plat_log(title);
    plat_log(text);
    if (!wants_box()) return;
#ifndef _WIN32
    static char lines[4096];
    box_lines(text, lines, sizeof lines);
    text = lines;
#endif
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, title, text, plat_window());
}

// Not printf: Windows would write \r\n into pipes, and a console there reads the letters of an old code page.
void plat_print(const char *text, size_t bytes) {
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode, done;
    if (!out || out == INVALID_HANDLE_VALUE) return;                            // a program without a console, and nobody listens
    if (GetConsoleMode(out, &mode)) {
        wchar_t wide[1024];
        while (bytes) {
            size_t n = bytes < 1024 ? bytes : 1024;
            while (n < bytes && n > 1 && ((uint8_t)text[n] & 0xC0) == 0x80) n--;                     // not in the middle of a letter
            int count = MultiByteToWideChar(CP_UTF8, 0, text, (int)n, wide, 1024);
            WriteConsoleW(out, wide, (DWORD)count, &done, NULL);
            text += n;
            bytes -= n;
        }
        return;
    }
    while (bytes && WriteFile(out, text, (DWORD)(bytes < 1 << 30 ? bytes : 1 << 30), &done, NULL) && done) {
        text += done;
        bytes -= done;
    }
#else
    fwrite(text, 1, bytes, stdout);
    fflush(stdout);
#endif
}

// ---- folders ----
bool plat_make_folder(const char *path) { return SDL_CreateDirectory(path) || plat_fail(path, SDL_GetError()); }

static bool is_disk_folder(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}
bool plat_is_folder(const char *path) {
    char disk[PATH_BYTES], name[256];
    uint32_t at = 0;
    bool is_folder;
    return (files_on_disk(path, disk) && is_disk_folder(disk)) || files_packed_child(path, &at, name, &is_folder);
}

bool plat_full_path(const char *path, char *dst, size_t cap) {
    char full[PATH_BYTES];
#ifdef _WIN32
    wchar_t wide[PATH_BYTES], whole[PATH_BYTES];
    DWORD n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, PATH_BYTES) > 0 ? GetFullPathNameW(wide, PATH_BYTES, whole, NULL) : 0;
    if (n == 0 || n >= PATH_BYTES || !WideCharToMultiByte(CP_UTF8, 0, whole, -1, full, sizeof full, NULL, NULL)) return plat_fail(path, "this is not a path");
    if (full[0] >= 'a' && full[0] <= 'z' && full[1] == ':') full[0] = (char)(full[0] - 32);
    for (char *c = full; *c; c++)
        if (*c == '\\') *c = '/';
#else
    char *real = realpath(path, NULL), here[PATH_BYTES];
    const bool below = !real && path[0] != '/' && getcwd(here, sizeof here);                 // a new file, meant from here
    bool ok = snprintf(full, sizeof full, "%s%s%s", below ? here : "", below ? "/" : "", real ? real : path) < (int)sizeof full;
    free(real);
    if (!ok) return plat_fail(path, "the path is too long");
#endif
    size_t bytes = strlen(full);
    if (bytes >= cap) return plat_fail(path, "the path is too long");
    memcpy(dst, full, bytes + 1);
    return true;
}

static bool exists(const char *path) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type != SDL_PATHTYPE_NONE;
}

#ifdef _WIN32
bool plat_remove(const char *path) {
    wchar_t wide[PATH_BYTES + 1];
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, PATH_BYTES);
    if (n <= 0) return plat_fail(path, "this is not a path");
    if (!exists(path)) return plat_fail(path, "it is not there");
    for (int i = 0; i < n; i++)
        if (wide[i] == L'/') wide[i] = L'\\';
    wide[n] = 0;                                      // the list of names ends with two zeros
    SHFILEOPSTRUCTW job = {.wFunc = FO_DELETE, .pFrom = wide, .fFlags = (FILEOP_FLAGS)((plat_is_null() ? 0 : FOF_ALLOWUNDO | FOF_WANTNUKEWARNING) | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI)};
    int error = SHFileOperationW(&job);
    return (error == 0 && !job.fAnyOperationsAborted) || plat_fail(path, "it could not be moved to the recycle bin");
}
#else
static SDL_EnumerationResult SDLCALL remove_one(void *ctx, const char *folder, const char *name);
bool plat_remove(const char *path) {
    struct stat s;
    if (lstat(path, &s) != 0) return plat_fail(path, "it is not there");
    if (S_ISDIR(s.st_mode)) SDL_EnumerateDirectory(path, remove_one, NULL);       // a link to a folder is only a link
    return SDL_RemovePath(path) || plat_fail(path, SDL_GetError());
}
static SDL_EnumerationResult SDLCALL remove_one(void *ctx, const char *folder, const char *name) {
    char path[PATH_BYTES];
    (void)ctx;
    if ((size_t)snprintf(path, sizeof path, "%s%s", folder, name) < sizeof path) plat_remove(path);
    return SDL_ENUM_CONTINUE;
}
#endif

bool plat_delete(const char *path) { return SDL_RemovePath(path) || plat_fail(path, SDL_GetError()); }

bool plat_same_path(const char *a, const char *b) {
#ifdef _WIN32
    return SDL_strcasecmp(a, b) == 0;
#else
    return strcmp(a, b) == 0;
#endif
}

bool plat_has_recycle_bin(void) {
#ifdef _WIN32
    return !plat_is_null();
#else
    return false;
#endif
}

void plat_time_text(char out[20]) {
    SDL_Time now = 0;
    SDL_DateTime t = {0};
    if (SDL_GetCurrentTime(&now)) SDL_TimeToDateTime(now, &t, true);
    snprintf(out, 20, "%04u-%02u-%02u %02u.%02u.%02u", (unsigned)t.year % 10000, (unsigned)t.month % 100, (unsigned)t.day % 100, (unsigned)t.hour % 100, (unsigned)t.minute % 100, (unsigned)t.second % 100);
}

void plat_day_text(uint64_t mtime_ns, char out[11]) {
    SDL_DateTime t = {0};
    SDL_TimeToDateTime((SDL_Time)mtime_ns, &t, true);
    snprintf(out, 11, "%04u-%02u-%02u", (unsigned)t.year % 10000, (unsigned)t.month % 100, (unsigned)t.day % 100);
}

bool plat_rename(const char *from, const char *to) {
    if (exists(to) && !plat_same_path(from, to)) return plat_fail(to, "there is already something with this name");
    return SDL_RenamePath(from, to) || plat_fail(from, SDL_GetError());
}

bool plat_copy_file(const char *from, const char *to) {
    char disk[PATH_BYTES];
    if (!files_on_disk(from, disk) || !exists(disk)) {    // then it may be packed into the program
        int64_t bytes = plat_file_size(from);
        void *content = bytes < 0 ? NULL : SDL_malloc((size_t)bytes + 1);
        bool ok = content && plat_read_file(from, content, (size_t)bytes) == bytes && plat_write_file(to, content, (size_t)bytes);
        SDL_free(content);
        return ok;
    }
    return SDL_CopyFile(disk, to) || plat_fail(to, SDL_GetError());
}

typedef struct { char *dst; size_t cap, used; bool full; } Listing;

// Folders first, then by name without looking at capitals.
static void list_name(Listing *l, const char *name, bool is_folder, bool may_be_there) {
    size_t n = strlen(name);
    if (l->cap - l->used < n + 3) {
        l->full = true;
        return;
    }
    if (may_be_there) {
        for (const char *line = l->dst, *end; line < l->dst + l->used; line = end + 1) {
            end = strchr(line, '\n');
            if ((size_t)(end - line) == n + is_folder && memcmp(line, name, n) == 0) return;
        }
    }
    size_t at = 0;
    while (at < l->used) {
        const char *other = l->dst + at, *end = strchr(other, '\n');
        bool other_folder = end[-1] == '/';
        size_t length = (size_t)(end - other) - other_folder;
        int order = is_folder != other_folder ? (is_folder ? -1 : 1) : SDL_strncasecmp(name, other, length);
        if (order == 0) order = n > length ? 1 : -1;
        if (order < 0) break;
        at += length + other_folder + 1;
    }
    size_t room = n + is_folder + 1;
    memmove(l->dst + at + room, l->dst + at, l->used - at);
    memcpy(l->dst + at, name, n);
    if (is_folder) l->dst[at + n] = '/';
    l->dst[at + room - 1] = '\n';
    l->used += room;
    l->dst[l->used] = 0;
}

static SDL_EnumerationResult SDLCALL list_one(void *ctx, const char *folder, const char *name) {
    Listing *l = ctx;
    char path[PATH_BYTES];
    if ((size_t)snprintf(path, sizeof path, "%s%s", folder, name) < sizeof path) list_name(l, name, is_disk_folder(path), false);
    return l->full ? SDL_ENUM_SUCCESS : SDL_ENUM_CONTINUE;
}

int64_t plat_list_folder(const char *folder, char *dst, size_t cap) {
    Listing l = {dst, cap, 0, false};
    if (!cap) return -1;
    dst[0] = 0;
    char disk[PATH_BYTES], name[256];
    bool found = files_on_disk(folder, disk) && SDL_EnumerateDirectory(disk, list_one, &l), is_folder;
    for (uint32_t at = 0; !l.full && files_packed_child(folder, &at, name, &is_folder); found = true) list_name(&l, name, is_folder, true);
    if (!found || l.full) {
        plat_fail(folder, l.full ? "there is too much in it" : SDL_GetError());
        return -1;
    }
    return (int64_t)l.used;
}

// ---- the system's folder dialog ----
static void SDLCALL folder_chosen(void *ctx, const char *const *files, int filter) {
    (void)ctx, (void)filter;
    if (!files || !files[0]) return;
    SDL_LockMutex(D.answer_lock);
    snprintf(D.answer, sizeof D.answer, "%s", files[0]);
    for (char *c = D.answer; *c; c++)
        if (*c == '\\') *c = '/';
    D.answered = true;
    SDL_UnlockMutex(D.answer_lock);
}

void plat_ask_folder(void) {
    if (plat_is_null()) return;                       // nobody is there to answer
    if (!D.answer_lock) D.answer_lock = SDL_CreateMutex();
    if (D.answer_lock) SDL_ShowOpenFolderDialog(folder_chosen, NULL, plat_window(), NULL, false);
}

bool plat_folder_answer(char *dst, size_t cap) {
    if (!D.answer_lock) return false;
    SDL_LockMutex(D.answer_lock);
    bool answered = D.answered && strlen(D.answer) < cap;
    if (answered) memcpy(dst, D.answer, strlen(D.answer) + 1);
    D.answered = false;
    SDL_UnlockMutex(D.answer_lock);
    return answered;
}

// ---- other programs ----
bool plat_open_program(const char *path) {
    char folder[1024];
    const char *slash = strrchr(path, '/');
    const size_t n = slash ? (size_t)(slash - path) + 1 : 0;
    if (n >= sizeof folder) return plat_fail(path, "the path is too long");
    memcpy(folder, path, n);
    folder[n] = 0;
    const char *const args[] = {path, NULL};
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)(uintptr_t)args);
    if (n) SDL_SetStringProperty(p, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, folder);
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    SDL_Process *process = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    if (!process) return plat_fail(path, SDL_GetError());
    SDL_DestroyProcess(process);
    return true;
}

bool plat_run(const char *const *args) {
    if (D.process) return plat_fail(args[0], "another program is still running");
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)(uintptr_t)args);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
    D.process = SDL_CreateProcessWithProperties(p);
    SDL_DestroyProperties(p);
    SDL_free(D.output);
    D.output = NULL;
    D.output_bytes = 0;
    return D.process || plat_fail(args[0], SDL_GetError());
}

static void read_output(void) {
    SDL_IOStream *out = SDL_GetProcessOutput(D.process);
    char part[4096];
    for (size_t n; out && (n = SDL_ReadIO(out, part, sizeof part)) > 0;) {
        char *grown = SDL_realloc(D.output, D.output_bytes + n + 1);
        if (!grown) return;
        D.output = grown;
        memcpy(D.output + D.output_bytes, part, n);
        D.output_bytes += n;
        D.output[D.output_bytes] = 0;
    }
}

RunState plat_run_poll(int *exit_code, char *output, size_t cap) {
    if (!D.process) return RUN_NONE;
    int code = 0;
    read_output();
    const bool over = SDL_WaitProcess(D.process, false, &code);
    if (over) read_output();
    if (output && cap) {                              // the end of the output says what went wrong
        size_t n = D.output_bytes < cap ? D.output_bytes : cap - 1;
        if (n) memcpy(output, D.output + D.output_bytes - n, n);
        output[n] = 0;
    }
    if (!over) return RUN_BUSY;
    if (exit_code) *exit_code = code;
    SDL_DestroyProcess(D.process);
    D.process = NULL;
    return RUN_DONE;
}

void desktop_stop(void) {
    if (D.process) SDL_DestroyProcess(D.process);     // it goes on by itself
    for (int i = 0; i < CURSOR_COUNT; i++)
        if (D.cursors[i]) SDL_DestroyCursor(D.cursors[i]);
    SDL_free(D.pasted);
    SDL_free(D.copied);
    SDL_free(D.output);
    plat_splash_close();
    if (D.answer_lock) SDL_DestroyMutex(D.answer_lock);
    SDL_zero(D);
}

// ---- when the computer shuts down ----
// Windows tells every window that it ends, and ends the program as soon as all have answered. SDL's window answers at once and tells
// nobody. This one shows nothing and answers last: the program has heard in.quit by then, saved and left. On Linux SDL hears the signal.
#ifdef _WIN32
static atomic_bool ends;
static LRESULT CALLBACK last_window(HWND window, UINT message, WPARAM a, LPARAM b) {
    if (message == WM_QUERYENDSESSION) return TRUE;                                       // another program may still say no
    if (message != WM_ENDSESSION) return DefWindowProcW(window, message, a, b);
    if (a) atomic_store(&ends, true), Sleep(4500);                                        // after 5 s Windows waits no longer
    return 0;
}
static DWORD WINAPI wait_for_the_end(void *unused) {
    (void)unused;
    const WNDCLASSW kind = {.lpfnWndProc = last_window, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"QGE end"};
    RegisterClassW(&kind);
    const HWND window = CreateWindowExW(WS_EX_TOOLWINDOW, kind.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, kind.hInstance, NULL);
    MSG message;
    while (window && GetMessageW(&message, NULL, 0, 0) > 0) DispatchMessageW(&message);
    return 0;
}
void hear_the_end(void) {
    static bool heard;                                                                    // one for the whole program, however often it opens a window
    if (heard) return;
    heard = true;
    const HANDLE thread = CreateThread(NULL, 64 * 1024, wait_for_the_end, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (thread) CloseHandle(thread);
}
bool session_ends(void) { return atomic_exchange(&ends, false); }
#else
void hear_the_end(void) {}
bool session_ends(void) { return false; }
#endif

// ---- how busy the processor is ----
#ifdef _WIN32
static uint64_t units(FILETIME t) { return (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime; }
PlatWork plat_work(void) {
    FILETIME idle, kernel, user, born, died, own_kernel, own_user;
    if (!GetSystemTimes(&idle, &kernel, &user) || !GetProcessTimes(GetCurrentProcess(), &born, &died, &own_kernel, &own_user)) return (PlatWork){0};
    return (PlatWork){.all = units(kernel) + units(user), .idle = units(idle), .own = units(own_kernel) + units(own_user)};       // the time of the kernel contains that of nobody
}
#else
PlatWork plat_work(void) {
    unsigned long long n[8] = {0};                            // user, nice, system, idle, waiting for a disk, and three more, in ticks of the system
    FILE *file = fopen("/proc/stat", "r");
    const int got = file ? fscanf(file, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &n[0], &n[1], &n[2], &n[3], &n[4], &n[5], &n[6], &n[7]) : 0;
    if (file) fclose(file);
    struct rusage own;
    const long second = sysconf(_SC_CLK_TCK);
    if (got != 8 || second <= 0 || getrusage(RUSAGE_SELF, &own) != 0) return (PlatWork){0};
    PlatWork w = {.own = (uint64_t)(own.ru_utime.tv_sec + own.ru_stime.tv_sec) * 1000000 + (uint64_t)(own.ru_utime.tv_usec + own.ru_stime.tv_usec)};
    for (int i = 0; i < 8; i++) w.all += n[i] * 1000000 / (uint64_t)second;
    w.idle = (n[3] + n[4]) * 1000000 / (uint64_t)second;
    return w;
}
#endif
float plat_work_of_others(PlatWork before) {
    const PlatWork now = plat_work();
    if (now.all <= before.all || now.idle < before.idle || now.own < before.own) return 0;
    const uint64_t all = now.all - before.all, known = now.idle - before.idle + now.own - before.own;
    return known >= all ? 0 : (float)(all - known) / (float)all;
}
