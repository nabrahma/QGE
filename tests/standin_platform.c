// The file calls of src/platform/platform.h, for as long as that module does not exist. CMakeLists.txt drops this file then.
// Every request answers "pending" once, so callers cannot rely on a quick answer.
#ifndef _WIN32
#define _DEFAULT_SOURCE
#endif
#include "platform/platform.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#include <time.h>
#endif

typedef enum { STAT, READ, WRITE } Kind;
typedef struct { bool used, asked; Kind kind; char path[1100]; void *into; const void *from; size_t bytes; } Request;
static Request requests[FILE_REQUESTS];

static bool stat_file(const char *path, int64_t *bytes, uint64_t *mtime_ns) {
#ifdef _WIN32
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &data) || (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return false;
    *bytes = (int64_t)((uint64_t)data.nFileSizeHigh << 32 | data.nFileSizeLow);
    *mtime_ns = ((uint64_t)data.ftLastWriteTime.dwHighDateTime << 32 | data.ftLastWriteTime.dwLowDateTime) * 100;
#else
    struct stat data;
    if (stat(path, &data) != 0 || !S_ISREG(data.st_mode)) return false;
    *bytes = data.st_size;
    *mtime_ns = (uint64_t)data.st_mtim.tv_sec * 1000000000u + (uint64_t)data.st_mtim.tv_nsec;
#endif
    return true;
}

int64_t plat_file_size(const char *path) {
    int64_t bytes;
    uint64_t mtime_ns;
    return stat_file(path, &bytes, &mtime_ns) ? bytes : -1;
}

int64_t plat_read_file(const char *path, void *dst, size_t cap) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t bytes = fread(dst, 1, cap, f);
    fclose(f);
    return (int64_t)bytes;
}

bool plat_write_file(const char *path, const void *src, size_t bytes) {
    char temporary[1200];
    snprintf(temporary, sizeof temporary, "%s.tmp", path);
    FILE *f = fopen(temporary, "wb");
    if (!f) return false;
    bool ok = fwrite(src, 1, bytes, f) == bytes;
    ok = fclose(f) == 0 && ok;
#ifdef _WIN32
    return ok && MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING);
#else
    return ok && rename(temporary, path) == 0;
#endif
}

static int32_t request(Kind kind, const char *path, void *into, const void *from, size_t bytes) {
    if (strlen(path) >= sizeof requests[0].path) return -1;
    for (int32_t i = 0; i < FILE_REQUESTS; i++) {
        if (requests[i].used) continue;
        requests[i] = (Request){.used = true, .kind = kind, .into = into, .from = from, .bytes = bytes};
        strcpy(requests[i].path, path);
        return i;
    }
    return -1;
}
int32_t plat_file_read(const char *path, void *dst, size_t cap) { return request(READ, path, dst, NULL, cap); }
int32_t plat_file_write(const char *path, const void *src, size_t bytes) { return request(WRITE, path, NULL, src, bytes); }
int32_t plat_file_stat(const char *path) { return request(STAT, path, NULL, NULL, 0); }

FileResult plat_file_poll(int32_t i) {
    FileResult result = {.state = FILE_FREE};
    if (i < 0 || i >= FILE_REQUESTS || !requests[i].used) return result;
    Request *r = &requests[i];
    if (!r->asked) { r->asked = true; result.state = FILE_PENDING; return result; }
    r->used = false;
    bool ok = false;
    if (r->kind == STAT) ok = stat_file(r->path, &result.bytes, &result.mtime_ns);
    if (r->kind == READ) ok = (result.bytes = plat_read_file(r->path, r->into, r->bytes)) >= 0;
    if (r->kind == WRITE) ok = plat_write_file(r->path, r->from, r->bytes);
    result.state = ok ? FILE_DONE : FILE_FAILED;
    return result;
}

uint64_t plat_now_ns(void) {
#ifdef _WIN32
    LARGE_INTEGER count, per_second;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&per_second);
    return (uint64_t)((double)count.QuadPart * 1e9 / (double)per_second.QuadPart);
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
#endif
}

void plat_sleep_ns(uint64_t ns) {
#ifdef _WIN32
    Sleep((DWORD)((ns + 999999) / 1000000));
#else
    struct timespec t = {(time_t)(ns / 1000000000u), (long)(ns % 1000000000u)};
    nanosleep(&t, NULL);
#endif
}
