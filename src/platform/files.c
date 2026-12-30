// Files, read and written with the system's own calls: SDL's allocate memory on every use, and saving a game or
// looking for changed scripts happens while the game runs (PRD R3).
#ifndef _WIN32
#define _GNU_SOURCE   // syscall, st_mtim
#endif
#include "platform/internal.h"
#include "platform/pack.h"
#include <SDL3/SDL.h>
#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

enum { PATH_CAP = 1024, SUFFIX_CAP = 32, IO_MAX = 1 << 30 };
typedef struct { int64_t bytes; uint64_t mtime_ns; } FileInfo;
static bool flushes = true;                                // see plat_flush
void plat_flush(bool on) { flushes = on; }

enum { NOT_THERE = -1, NO_ROOM = -2, DAMAGED = -3 };       // what the functions below return instead of a size

// Adds one name to the sorted, '\n' separated list in dst, unless it is there already. *used counts its bytes. False when
// it does not fit.
static bool add_name(char *dst, size_t cap, size_t *used, const char *name) {
    size_t length = strlen(name);
    if (strchr(name, '\n') || cap - *used < length + 2) return false;   // with '\n' and the final zero
    size_t at = 0;
    while (at < *used) {
        size_t other = (size_t)((char *)memchr(dst + at, '\n', *used - at) - (dst + at));
        int order = memcmp(name, dst + at, length < other ? length : other);
        if (order == 0 && length == other) return true;
        if (order < 0 || (order == 0 && length < other)) break;
        at += other + 1;
    }
    memmove(dst + at + length + 1, dst + at, *used - at);
    memcpy(dst + at, name, length);
    dst[at + length] = '\n';
    *used += length + 1;
    return true;
}

// What begins with a dot belongs to a program that somebody works with, such as an editor: it is no part of a game, on the disk and in a pack.
static bool is_listed(const char *name, const char *suffix) {
    size_t n = strlen(name), s = strlen(suffix);
    return name[0] != '.' && n >= s && memcmp(name + n - s, suffix, s) == 0;
}

// ---- the system ----
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static bool wide_path(const char *path, wchar_t out[PATH_CAP]) {
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, out, PATH_CAP) > 0;
}

static bool file_info(const char *path, FileInfo *info) {
    wchar_t name[PATH_CAP];
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!wide_path(path, name) || !GetFileAttributesExW(name, GetFileExInfoStandard, &d)) return false;
    if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return false;
    uint64_t time = (uint64_t)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime;
    info->bytes = (int64_t)((uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow);
    info->mtime_ns = (time - 116444736000000000ull) * 100;            // from 100 ns since 1601 to ns since 1970
    return true;
}

// Windows fills memory where AddressSanitizer does not look, on Linux it does. So ask it, and let memset make the report.
#if defined(__has_feature)
#if __has_feature(address_sanitizer)
void *__asan_region_is_poisoned(void *from, size_t bytes);
#define see_write(to, bytes) ((void)(__asan_region_is_poisoned((to), (bytes)) && memset((to), 0, (bytes))))
#endif
#endif
#ifndef see_write
#define see_write(to, bytes) ((void)0)
#endif

static int64_t read_file(const char *path, uint8_t *dst, size_t cap) {
    wchar_t name[PATH_CAP];
    if (!wide_path(path, name)) return -1;
    HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return -1;
    size_t at = 0;
    uint8_t extra;
    for (;;) {
        DWORD want = cap - at > IO_MAX ? IO_MAX : (DWORD)(cap - at), got = 0;
        bool full = want == 0;                                         // then only see whether the file goes on
        if (!ReadFile(f, full ? &extra : dst + at, full ? 1 : want, &got, NULL) || (full && got)) { CloseHandle(f); return -1; }
        if (got == 0) break;
        see_write(dst + at, got);
        at += got;
    }
    CloseHandle(f);
    return (int64_t)at;
}

static bool write_new_file(const char *path, const uint8_t *src, size_t bytes, uint32_t rights) {
    (void)rights;
    wchar_t name[PATH_CAP];
    if (!wide_path(path, name)) return false;
    HANDLE f = CreateFileW(name, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    for (size_t at = 0; ok && at < bytes;) {
        DWORD put = 0;
        ok = WriteFile(f, src + at, bytes - at > IO_MAX ? IO_MAX : (DWORD)(bytes - at), &put, NULL) && put > 0;
        at += put;
    }
    ok = ok && (!flushes || FlushFileBuffers(f));
    return CloseHandle(f) && ok;
}

// The lock lies far behind the end of the file, so everybody can read who has it.
static void *open_lock(const char *path) {
    wchar_t name[PATH_CAP];
    if (!wide_path(path, name)) return NULL;
    HANDLE f = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    return f == INVALID_HANDLE_VALUE ? NULL : f;
}
static bool take_lock(void *lock, bool *taken) {           // false: that cannot be done here
    OVERLAPPED at = {.Offset = 1u << 30};
    *taken = LockFileEx(lock, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &at);
    return *taken || GetLastError() == ERROR_LOCK_VIOLATION || GetLastError() == ERROR_IO_PENDING;
}
static void write_lock(void *lock, const char *text) {
    DWORD put;
    WriteFile(lock, text, (DWORD)strlen(text), &put, NULL);
    SetEndOfFile(lock);
}
static void close_lock(void *lock) { CloseHandle(lock); }
static uint32_t process_number(void) { return GetCurrentProcessId(); }

// A virus scanner may hold a new file for a moment, and a program that copies the saves elsewhere holds the old one for as long as that takes.
// patient: nobody waits for this, so it can go on for two seconds. Else a frame may, and 20 tries are enough.
static bool replace_file(const char *from, const char *to, bool patient) {
    wchar_t a[PATH_CAP], b[PATH_CAP];
    if (!wide_path(from, a) || !wide_path(to, b)) return false;
    const ULONGLONG start = GetTickCount64();
    for (int tries = 0; tries < 20 || (patient && GetTickCount64() - start < 2000); tries++) {
        if (MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING)) return true;
        DWORD error = GetLastError();
        if (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION) return false;
        const DWORD is = GetFileAttributesW(b);
        if (is != INVALID_FILE_ATTRIBUTES && is & FILE_ATTRIBUTE_DIRECTORY) return false;           // a folder has that name, and no patience helps
        Sleep(10);
    }
    return false;
}

static bool file_behind(const char *path, char out[PATH_CAP], uint32_t *rights) {       // MoveFileExW refuses a file that may only be read
    *rights = 0;
    return (size_t)snprintf(out, PATH_CAP, "%s", path) < PATH_CAP;
}

static void delete_file(const char *path) {
    wchar_t name[PATH_CAP];
    if (wide_path(path, name)) DeleteFileW(name);
}

static int64_t list_files(const char *folder, const char *suffix, char *dst, size_t cap) {
    char pattern[PATH_CAP];
    wchar_t name[PATH_CAP];
    int n = snprintf(pattern, sizeof pattern, "%s/*", folder);
    if (cap == 0 || n < 0 || n >= PATH_CAP || !wide_path(pattern, name)) return -1;
    WIN32_FIND_DATAW found;
    HANDLE search = FindFirstFileW(name, &found);
    if (search == INVALID_HANDLE_VALUE) return -1;
    size_t used = 0;
    bool ok = true;
    do {
        char utf8[4 * MAX_PATH];
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        ok = WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, utf8, sizeof utf8, NULL, NULL) > 0
             && (!is_listed(utf8, suffix) || add_name(dst, cap, &used, utf8));
    } while (ok && FindNextFileW(search, &found));
    ok = ok && GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(search);
    if (!ok) return NO_ROOM;
    dst[used] = 0;
    return (int64_t)used;
}

// The whole program as it lies on the disk, until it ends.
static const void *map_program(size_t *bytes) {
    wchar_t name[PATH_CAP];
    DWORD n = GetModuleFileNameW(NULL, name, PATH_CAP);
    if (n == 0 || n >= PATH_CAP) return NULL;
    HANDLE f = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER size;
    HANDLE mapping = GetFileSizeEx(f, &size) ? CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL) : NULL;
    const void *view = mapping ? MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (mapping) CloseHandle(mapping);                     // the view keeps what it needs
    CloseHandle(f);
    *bytes = view ? (size_t)size.QuadPart : 0;
    return view;
}
#else
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

typedef struct { uint64_t inode; int64_t offset; uint16_t bytes; uint8_t type; char name[]; } FolderEntry;   // man 2 getdents64
_Static_assert(offsetof(FolderEntry, name) == 19, "as the kernel writes it");

static bool file_info(const char *path, FileInfo *info) {
    struct stat s;
    if (stat(path, &s) != 0 || !S_ISREG(s.st_mode)) return false;
    info->bytes = s.st_size;
    info->mtime_ns = (uint64_t)s.st_mtim.tv_sec * 1000000000 + (uint64_t)s.st_mtim.tv_nsec;
    return true;
}

static int64_t read_file(const char *path, uint8_t *dst, size_t cap) {
    int f = open(path, O_RDONLY | O_CLOEXEC);
    if (f < 0) return -1;
    size_t at = 0;
    uint8_t extra;
    for (;;) {
        size_t want = cap - at > IO_MAX ? IO_MAX : cap - at;
        ssize_t got = want ? read(f, dst + at, want) : read(f, &extra, 1);   // full: only see whether the file goes on
        if (got < 0 && errno == EINTR) continue;
        if (got < 0 || (want == 0 && got > 0)) { close(f); return -1; }
        if (got == 0) break;
        at += (size_t)got;
    }
    close(f);
    return (int64_t)at;
}

static bool write_new_file(const char *path, const uint8_t *src, size_t bytes, uint32_t rights) {
    int f = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (f < 0) return false;
    bool ok = true;
    for (size_t at = 0; ok && at < bytes;) {
        ssize_t put = write(f, src + at, bytes - at > IO_MAX ? IO_MAX : bytes - at);
        if (put < 0 && errno == EINTR) continue;
        ok = put > 0;
        if (ok) at += (size_t)put;
    }
    if (rights && fchmod(f, rights) != 0) errno = 0;                   // on a stick with the file system of Windows there are none
    ok = ok && (!flushes || fsync(f) == 0);                                          // or a power cut could leave an empty file
    return close(f) == 0 && ok;
}

static void *open_lock(const char *path) { return (void *)(intptr_t)(open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644) + 1); }
static int lock_file(const void *lock) { return (int)(intptr_t)lock - 1; }
static bool take_lock(void *lock, bool *taken) {           // false: that cannot be done here
    *taken = flock(lock_file(lock), LOCK_EX | LOCK_NB) == 0;
    return *taken || errno == EWOULDBLOCK || errno == EINTR;
}
static void write_lock(void *lock, const char *text) {
    if (ftruncate(lock_file(lock), 0) == 0 && write(lock_file(lock), text, strlen(text)) < 0) return;                    // then nobody can read who it is
}
static void close_lock(void *lock) { close(lock_file(lock)); }
static uint32_t process_number(void) { return (uint32_t)getpid(); }

static bool replace_file(const char *from, const char *to, bool patient) {         // here nobody can hold a file against this
    (void)patient;
    return rename(from, to) == 0;
}
static void delete_file(const char *path) { unlink(path); }

// rename() asks nobody whether the file that goes may be written, and puts a new one where a link was. So: the file that is meant, and
// what may be done with it. False: it is for reading only.
static bool file_behind(const char *path, char out[PATH_CAP], uint32_t *rights) {
    struct stat s;
    char real[PATH_MAX];
    *rights = 0;
    const bool link = lstat(path, &s) == 0 && S_ISLNK(s.st_mode) && realpath(path, real) != NULL;                    // to nothing: then the file comes in its place
    if ((size_t)snprintf(out, PATH_CAP, "%s", link ? real : path) >= PATH_CAP) return false;
    if (stat(out, &s) != 0) return true;
    *rights = s.st_mode & 07777;
    return (s.st_mode & 0222) != 0 && faccessat(AT_FDCWD, out, W_OK, AT_EACCESS) == 0;
}

static int64_t list_files(const char *folder, const char *suffix, char *dst, size_t cap) {
    int f = cap ? open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC) : -1;
    if (f < 0) return -1;
    _Alignas(FolderEntry) char entries[4096];                          // opendir would allocate
    size_t used = 0;
    long got = 0;
    bool ok = true;
    while (ok && (got = syscall(SYS_getdents64, f, entries, sizeof entries)) > 0) {
        for (long at = 0; ok && at < got;) {
            const FolderEntry *e = (const FolderEntry *)(entries + at);
            struct stat s;
            at += e->bytes;
            if (!is_listed(e->name, suffix) || fstatat(f, e->name, &s, 0) != 0 || !S_ISREG(s.st_mode)) continue;
            ok = add_name(dst, cap, &used, e->name);
        }
    }
    close(f);
    if (!ok || got < 0) return NO_ROOM;
    dst[used] = 0;
    return (int64_t)used;
}

// The whole program as it lies on the disk, until it ends. The link also leads to a program that was replaced since.
static const void *map_program(size_t *bytes) {
    int f = open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
    if (f < 0) return NULL;
    struct stat s;
    void *view = fstat(f, &s) == 0 ? mmap(NULL, (size_t)s.st_size, PROT_READ, MAP_PRIVATE, f, 0) : MAP_FAILED;
    close(f);
    if (view == MAP_FAILED) return NULL;
    *bytes = (size_t)s.st_size;
    return view;
}
#endif

// ---- the files behind the program ----
// A path below the program's own folder leads to the disk, or if nothing is there into the pack at the end of the program
// (pack.h). pack:/name is short for the same place. The pack never changes while the program runs, so the watcher for
// live reload sees a file that nobody touches, until somebody puts one next to the program.
static struct {
    SDL_InitState once;
    Pack   pack, first;                                    // first: the program's own, while a test uses another one
    char   folder[PATH_CAP];
    size_t folder_bytes;
    bool   sealed;                                         // a finished game: what is in the pack is never looked for on the disk, for that is a folder of the player's
    char   wrong[PATH_CAP];                                // "" = the pack is as it was made
} own;

static void look_for_game(void) { own.sealed = pack_find(&own.pack, PACK_GAME) >= 0; }

static void find_own_files(void) {                         // from whichever thread comes first
    if (!SDL_ShouldInit(&own.once)) return;
    size_t bytes = 0;
    const void *program = map_program(&bytes);
    const char *why = program ? pack_open(&own.pack, program, bytes) : NULL;
    if (why) {
        snprintf(own.wrong, sizeof own.wrong, "ERROR %s: %s. Get a new copy of this program", plat_exe_path(), why);
        plat_log(own.wrong);
    }
    own.first = own.pack;
    snprintf(own.folder, sizeof own.folder, "%s", plat_exe_folder());
    own.folder_bytes = strlen(own.folder);
    look_for_game();
    SDL_SetInitialized(&own.once, true);
}

bool files_use_pack(const void *bytes, size_t size) {
    find_own_files();
    own.pack = own.first;
    const bool ok = !bytes || !pack_open(&own.pack, bytes, size);
    look_for_game();
    return ok;
}
bool plat_has_game(void) {
    find_own_files();
    return own.sealed;
}
bool plat_is_whole(void) {
    return plat_file_size("pack:/assets/fonts/noto-sans.blob") > 0 && !own.wrong[0] && (!own.sealed || pack_whole(&own.pack));       // better now than in the middle of a game
}

typedef struct {
    char        text[PATH_CAP], name[PACK_NAME];
    const char *disk;                                      // where it is on the disk, if it is there
    const char *packed;                                    // its name in the pack; NULL = this can only be on the disk
} Place;

static bool locate(const char *path, Place *p) {
    find_own_files();
    const char *rest = strncmp(path, own.folder, own.folder_bytes) == 0 ? path + own.folder_bytes : NULL;
    p->disk = path;
    p->packed = NULL;
    if (strncmp(path, "pack:/", 6) == 0) {
        rest = path + 6;
        p->disk = p->text;
        if ((size_t)snprintf(p->text, sizeof p->text, "%s%s", own.folder, rest) >= sizeof p->text) return false;
    }
    if (!rest || own.pack.count == 0) return true;
    size_t used = 0;
    while (*rest) {                                        // "shaders//desk.vert.spv" is fine, a way out of the folder is not
        size_t n = strcspn(rest, "/\\");
        if (n == 2 && memcmp(rest, "..", 2) == 0) return true;
        if (n > 0 && !(n == 1 && *rest == '.')) {
            if (used + n + 2 > sizeof p->name) return true;
            if (used) p->name[used++] = '/';
            memcpy(p->name + used, rest, n);
            used += n;
        }
        rest += n + (rest[n] != 0);
    }
    p->name[used] = 0;
    p->packed = p->name;
    return true;
}
static int32_t only_packed(const Place *p) {               // its number in the pack, or -1 when the disk has it or nobody
    FileInfo info;
    return p->packed && (own.sealed || !file_info(p->disk, &info)) ? pack_find(&own.pack, p->packed) : -1;
}

static bool find_info(const char *path, FileInfo *info) {
    Place p;
    if (!locate(path, &p)) return false;
    const int32_t i = only_packed(&p);
    if (i < 0) return file_info(p.disk, info);
    *info = (FileInfo){.bytes = pack_entry(&own.pack, (uint32_t)i).bytes};
    return true;
}

static int64_t find_and_read(const char *path, void *dst, size_t cap) {
    Place p;
    if (!locate(path, &p)) return NOT_THERE;
    int32_t i = only_packed(&p);
    if (i < 0) return read_file(p.disk, dst, cap);
    PackEntry e = pack_entry(&own.pack, (uint32_t)i);
    if (e.bytes > cap) return NO_ROOM;
    return pack_read(&own.pack, (uint32_t)i, dst) ? (int64_t)e.bytes : DAMAGED;
}

bool files_packed_child(const char *folder, uint32_t *at, char name[PACK_NAME], bool *is_folder) {
    Place p;
    if (!locate(folder, &p) || !p.packed) return false;
    size_t n = strlen(p.name);
    if (n && n + 2 <= sizeof p.name) memcpy(p.name + n++, "/", 2);
    uint32_t i = pack_first(&own.pack, p.name) + *at;
    if (i >= own.pack.count || strncmp(pack_name(&own.pack, i), p.name, n) != 0) return false;
    const char *rest = pack_name(&own.pack, i) + n;
    size_t length = strcspn(rest, "/");
    memcpy(name, rest, length);
    name[length] = 0;
    *is_folder = rest[length] == '/';
    ++*at;
    return true;
}
bool files_on_disk(const char *path, char disk[PATH_CAP]) {
    Place p;
    return locate(path, &p) && (size_t)snprintf(disk, PATH_CAP, "%s", p.disk) < PATH_CAP;
}

static int64_t find_and_list(const char *folder, const char *suffix, char *dst, size_t cap) {
    Place p;
    if (cap == 0 || !locate(folder, &p)) return NOT_THERE;
    int64_t bytes = own.sealed && strncmp(folder, "pack:/", 6) == 0 ? NOT_THERE : list_files(p.disk, suffix, dst, cap);
    if (!p.packed || bytes == NO_ROOM) return bytes;
    size_t used = bytes < 0 ? 0 : (size_t)bytes;
    char name[PACK_NAME];
    bool is_folder;
    uint32_t at = 0;
    while (files_packed_child(folder, &at, name, &is_folder))
        if (!is_folder && is_listed(name, suffix) && !add_name(dst, cap, &used, name)) return NO_ROOM;
    if (bytes < 0 && at == 0) return NOT_THERE;
    dst[used] = 0;
    return (int64_t)used;
}

// The old file stays whole until the new one is complete on the disk.
static bool write_file(const char *path, const void *src, size_t bytes, bool patient) {
    char temporary[PATH_CAP], file[PATH_CAP];
    uint32_t rights;
    if (!file_behind(path, file, &rights)) return false;
    int n = snprintf(temporary, sizeof temporary, "%s.tmp", file);
    if (n < 0 || n >= PATH_CAP) return false;
    bool ok = write_new_file(temporary, src, bytes, rights);
    if (ok && crash_may_move(path)) {
        ok = replace_file(temporary, file, patient);
        crash_moved();
    } else ok = false;
    if (!ok) delete_file(temporary);
    return ok;
}

// ---- loading time ----
int64_t plat_read_file(const char *path, void *dst, size_t cap) {
    int64_t bytes = find_and_read(path, dst, cap);
    if (bytes >= 0) return bytes;
    plat_fail(bytes == DAMAGED ? "damaged inside this program, get a new copy of it" : "cannot read, or too big for its buffer", path);
    return -1;
}
int64_t plat_file_size(const char *path) {
    FileInfo info;
    if (find_info(path, &info)) return info.bytes;
    plat_fail("no such file", path);
    return -1;
}
int64_t plat_file_time(const char *path, uint64_t *mtime_ns) {
    FileInfo info = {0};
    const bool there = find_info(path, &info);
    *mtime_ns = info.mtime_ns;
    return there ? info.bytes : -1;
}
bool plat_write_file(const char *path, const void *src, size_t bytes) {
    return write_file(path, src, bytes, false) || plat_fail("cannot write", path);
}

void *plat_lock(const char *path, const char *who, uint32_t wait_ms, char *holder, size_t cap) {
    enum { STEP_MS = 20 };
    char text[128];
    bool taken = false;
    holder[0] = 0;
    void *lock = open_lock(path);
    if (!lock) return NULL;
    for (const uint64_t start = SDL_GetTicksNS();;) {
        if (!take_lock(lock, &taken)) { close_lock(lock); return NULL; }
        if (taken) break;
        if (SDL_GetTicksNS() - start >= (uint64_t)wait_ms * 1000000) {
            const int64_t bytes = read_file(path, (uint8_t *)holder, cap - 1);
            holder[bytes > 0 ? bytes : 0] = 0;
            if (!holder[0]) snprintf(holder, cap, "another program");
            close_lock(lock);
            return NULL;
        }
        SDL_Delay(STEP_MS);
    }
    snprintf(text, sizeof text, "%s, process %u", who, process_number());
    write_lock(lock, text);
    return lock;
}
void plat_unlock(void *lock) {
    if (lock) close_lock(lock);
}
int64_t plat_list_files(const char *folder, const char *suffix, char *dst, size_t cap) {
    int64_t bytes = find_and_list(folder, suffix, dst, cap);
    if (bytes >= 0) return bytes;
    plat_fail("cannot list, or too many names", folder);
    return -1;
}

static bool copy_folder(char out[PATH_CAP], const char *from) {   // with '/' on every system, also at the end
    size_t n = from ? strlen(from) : 0;
    if (n == 0 || n + 2 > PATH_CAP) return false;
    for (size_t i = 0; i <= n; i++) out[i] = from[i] == '\\' ? '/' : from[i];
    if (out[n - 1] != '/') memcpy(out + n, "/", 2);
    return true;
}
const char *plat_exe_folder(void) {
    static char folder[PATH_CAP];
    if (copy_folder(folder, SDL_GetBasePath())) return folder;
    plat_fail("where is this program?", SDL_GetError());
    return "./";
}
// With a file named qge_portable next to the program, everything it writes stays next to it too.
static bool portable_folder(char out[PATH_CAP]) {
    char path[PATH_CAP];
    FileInfo info;
    if ((size_t)snprintf(path, sizeof path, "%sqge_portable", plat_exe_folder()) >= sizeof path || !file_info(path, &info)) return false;
    return (size_t)snprintf(out, PATH_CAP, "%sqge_data/", plat_exe_folder()) < PATH_CAP && SDL_CreateDirectory(out);
}
static const char *save_maker = "Quietide Games", *save_title = "QGE";
void plat_name_save_folder(const char *maker, const char *title) { save_maker = maker, save_title = title; }
const char *plat_save_folder(void) {
    static char folder[PATH_CAP];
    if (!plat_is_null() && portable_folder(folder)) return folder;
    char *found = plat_is_null() ? NULL : SDL_GetPrefPath(save_maker, save_title);
    bool ok = copy_folder(folder, found);
    SDL_free(found);
    return ok ? folder : plat_exe_folder();
}

// ---- the file thread ----
// The main thread fills a request, puts its number in `order` and signals. The thread does them one after the
// other and sets the state. No lock: neither side can ever wait for the other to let go of one.
typedef enum { DO_READ, DO_WRITE, DO_STAT, DO_LIST } FileJob;
typedef struct {
    _Atomic uint32_t state;                 // FileState; whoever does not own the request may only read this
    uint32_t         generation;            // so an old request number never means a new request
    FileJob          job;
    char             path[PATH_CAP], suffix[SUFFIX_CAP];
    void            *dst;
    const void      *src;
    size_t           size;
    FileResult       result;
} FileRequest;

static struct {
    SDL_Thread      *thread;
    SDL_Semaphore   *work;
    _Atomic uint32_t asked;                 // requests so far; written by the main thread only
    _Atomic uint8_t  order[FILE_REQUESTS];  // never overtakes itself: a request is freed after it left the queue
    FileRequest      requests[FILE_REQUESTS];
} files;

static bool do_request(FileRequest *r) {
    FileInfo info = {0};
    switch (r->job) {
    case DO_READ: r->result.bytes = find_and_read(r->path, r->dst, r->size); return r->result.bytes >= 0;
    case DO_LIST: r->result.bytes = find_and_list(r->path, r->suffix, r->dst, r->size); return r->result.bytes >= 0;
    case DO_WRITE: r->result.bytes = (int64_t)r->size; return write_file(r->path, r->src, r->size, true);
    case DO_STAT: break;
    }
    if (!find_info(r->path, &info)) return false;
    r->result.bytes = info.bytes;
    r->result.mtime_ns = info.mtime_ns;
    return true;
}

static int SDLCALL file_thread(void *unused) {
    (void)unused;
    for (uint32_t done = 0;; done++) {
        SDL_WaitSemaphore(files.work);
        if (done == atomic_load_explicit(&files.asked, memory_order_acquire)) return 0;   // files_stop, and nothing is left
        FileRequest *r = &files.requests[atomic_load_explicit(&files.order[done % FILE_REQUESTS], memory_order_relaxed)];
        r->result = (FileResult){0};
        r->result.state = do_request(r) ? FILE_DONE : FILE_FAILED;
        if (r->result.state == FILE_FAILED) r->result.bytes = -1;
        atomic_store_explicit(&r->state, r->result.state, memory_order_release);
    }
}

bool files_start(void) {
    memset(&files, 0, sizeof files);
    find_own_files();                                      // while loading, not when the first file is read
    files.work = SDL_CreateSemaphore(0);
    files.thread = files.work ? SDL_CreateThread(file_thread, "qge files", NULL) : NULL;
    return files.thread || plat_fail("no file thread", SDL_GetError());
}

void files_stop(void) {
    if (files.thread) {
        SDL_SignalSemaphore(files.work);
        SDL_WaitThread(files.thread, NULL);
    }
    if (files.work) SDL_DestroySemaphore(files.work);
    files.thread = NULL;
    files.work = NULL;
}

static int32_t ask(FileRequest want, const char *path, const char *suffix) {
    size_t path_bytes = strlen(path) + 1, suffix_bytes = strlen(suffix) + 1;
    if (!files.thread || path_bytes > PATH_CAP || suffix_bytes > SUFFIX_CAP) return -1;
    for (uint32_t i = 0; i < FILE_REQUESTS; i++) {
        FileRequest *r = &files.requests[i];
        if (atomic_load_explicit(&r->state, memory_order_relaxed) != FILE_FREE) continue;
        r->job = want.job;
        r->dst = want.dst;
        r->src = want.src;
        r->size = want.size;
        memcpy(r->path, path, path_bytes);
        memcpy(r->suffix, suffix, suffix_bytes);
        uint32_t asked = atomic_load_explicit(&files.asked, memory_order_relaxed);
        atomic_store_explicit(&r->state, FILE_PENDING, memory_order_relaxed);
        atomic_store_explicit(&files.order[asked % FILE_REQUESTS], (uint8_t)i, memory_order_relaxed);
        atomic_store_explicit(&files.asked, asked + 1, memory_order_release);   // hands the request over
        SDL_SignalSemaphore(files.work);
        return (int32_t)(r->generation * FILE_REQUESTS + i);
    }
    return -1;
}

int32_t plat_file_read(const char *path, void *dst, size_t cap) { return ask((FileRequest){.job = DO_READ, .dst = dst, .size = cap}, path, ""); }
int32_t plat_file_write(const char *path, const void *src, size_t bytes) { return ask((FileRequest){.job = DO_WRITE, .src = src, .size = bytes}, path, ""); }
int32_t plat_file_stat(const char *path) { return ask((FileRequest){.job = DO_STAT}, path, ""); }
int32_t plat_file_list(const char *folder, const char *suffix, char *dst, size_t cap) {
    return ask((FileRequest){.job = DO_LIST, .dst = dst, .size = cap}, folder, suffix);
}

static void set_free(FileRequest *r) {
    r->generation = (r->generation + 1) % (INT32_MAX / FILE_REQUESTS);
    atomic_store_explicit(&r->state, FILE_FREE, memory_order_relaxed);
}

FileResult plat_file_poll(int32_t request) {
    const FileResult nothing = {.state = FILE_FREE};
    if (request < 0) return nothing;
    FileRequest *r = &files.requests[(uint32_t)request % FILE_REQUESTS];
    if (r->generation != (uint32_t)request / FILE_REQUESTS) return nothing;
    uint32_t state = atomic_load_explicit(&r->state, memory_order_acquire);
    if (state == FILE_FREE) return nothing;
    if (state == FILE_PENDING) return (FileResult){.state = FILE_PENDING};
    FileResult result = r->result;
    set_free(r);
    return result;
}

void plat_file_finish(void) {
    for (uint32_t i = 0; files.thread && i < FILE_REQUESTS; i++) {
        FileRequest *r = &files.requests[i];
        uint32_t state;
        while ((state = atomic_load_explicit(&r->state, memory_order_acquire)) == FILE_PENDING) SDL_DelayNS(200000);
        if (state != FILE_FREE) set_free(r);
    }
}
