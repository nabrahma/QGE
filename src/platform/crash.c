// What ended the program, for the people who made the game: when it crashes, a few lines go to the end of the log. A crash is no place to be clever:
// nothing here allocates, locks or asks SDL, and a second mistake in here ends the program as the first one would have.
//
// The addresses count from the start of the program in memory, so they are the same on every computer:
//   Linux:   addr2line -fie build/bare/qge 0x1a2b3c
//   Windows: llvm-symbolizer --obj=build/bare/qge.exe --relative-address 0x1a2b3c      (with qge.pdb beside it)
// with the files of that build of QGE. plat_build_id says which one it was.
#ifndef _WIN32
#define _GNU_SOURCE                                        // dladdr, dl_iterate_phdr
#endif
#include "platform/internal.h"
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <link.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#endif

enum { FRAMES = 48, PATH_CAP = 1024 };
static struct {
    bool        watches;
    const char *text;                                      // of the log, and what of it is not in the file yet
    const size_t *gone, *bytes;
    char        build[24], log[PATH_CAP];
    _Atomic bool over, moves;                              // it has crashed; the file thread is putting a new file in the place of the log
#ifdef _WIN32
    wchar_t     path[PATH_CAP];
#else
    char        path[PATH_CAP];
    _Alignas(16) char stack[64 * 1024];                    // for the handler, when the crash is that there is no more stack
#endif
} crash;

// The file thread may be writing the same log just now, and what it put in its place a moment later would take the last lines away. Each of the two says
// first what it is about to do and then looks at the other one, so at least one of them knows.
bool crash_may_move(const char *path) {
    if (strcmp(path, crash.log) != 0) return true;
    atomic_store(&crash.moves, true);
    if (!atomic_load(&crash.over)) return true;
    atomic_store(&crash.moves, false);
    return false;
}
void crash_moved(void) { atomic_store(&crash.moves, false); }
static void wait_a_moment(void) {
#ifdef _WIN32
    Sleep(1);
#else
    nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
#endif
}
static void own_the_log(void) {                            // not for ever: it may be the file thread itself that fell over
    atomic_store(&crash.over, true);
    for (int i = 0; i < 1000 && atomic_load(&crash.moves); i++) wait_a_moment();
}

typedef struct { char text[4096]; size_t used; } Lines;
static void add(Lines *l, const char *text) { while (*text && l->used < sizeof l->text) l->text[l->used++] = *text++; }
static void add_hex(Lines *l, uint64_t n) {
    char digits[17];
    int at = 16;
    digits[16] = 0;
    do digits[--at] = "0123456789abcdef"[n & 15]; while ((n >>= 4) != 0);
    add(l, "0x"), add(l, digits + at);
}
static void add_frame(Lines *l, uint64_t address, uint64_t base, const char *file, bool own) {      // "qge+0x12", or the name of a library
    const char *name = file ? file : "?";
    for (const char *c = name; *c; c++) if (*c == '/' || *c == '\\') name = c + 1;
    add(l, " "), add(l, own ? "qge" : name), add(l, "+"), add_hex(l, address - base);
}

#ifdef _WIN32
static uint64_t own_base(uint64_t *size, uint32_t *stamp) {
    const uint8_t *base = (const uint8_t *)GetModuleHandleW(NULL);
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)(const void *)base;
    const IMAGE_NT_HEADERS *nt = (const IMAGE_NT_HEADERS *)(const void *)(base + dos->e_lfanew);
    *size = nt->OptionalHeader.SizeOfImage;
    *stamp = nt->FileHeader.TimeDateStamp;                 // /Brepro makes it a hash of the program
    return (uint64_t)(uintptr_t)base;
}
static void write_lines(const Lines *l) {
    own_the_log();
    HANDLE f = CreateFileW(crash.path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD done;
    const size_t gone = *crash.gone, bytes = *crash.bytes;
    if (bytes > gone) WriteFile(f, crash.text + gone, (DWORD)(bytes - gone), &done, NULL);
    WriteFile(f, l->text, (DWORD)l->used, &done, NULL);
    FlushFileBuffers(f);
    CloseHandle(f);
}
static void add_address(Lines *l, uint64_t address) {
    uint64_t size;
    uint32_t stamp;
    const uint64_t base = own_base(&size, &stamp);
    HMODULE module = NULL;
    wchar_t wide[MAX_PATH] = L"";
    char name[MAX_PATH] = "?";
    if (address >= base && address - base < size) { add_frame(l, address, base, NULL, true); return; }
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(uintptr_t)address, &module) && module && GetModuleFileNameW(module, wide, MAX_PATH)) {
        int i = 0;
        for (; wide[i] && i < MAX_PATH - 1; i++) name[i] = wide[i] < 128 ? (char)wide[i] : '?';
        name[i] = 0;
    }
    add_frame(l, address, (uint64_t)(uintptr_t)module, name, false);
}
static void report(const char *what, uint64_t code, CONTEXT *context) {
    static Lines l;
    if (!crash.watches) return;
    crash.watches = false;                                 // once
    add(&l, "crashed: "), add(&l, what), add(&l, " ("), add_hex(&l, code), add(&l, "), build "), add(&l, crash.build), add(&l, "\n   ");
    for (int i = 0; i < FRAMES && (context->Rip || !i); i++) {     // the way back, as the system finds it for exceptions. 0 at first: somebody called a function that is not there, and who that was lies on the stack
        DWORD64 base;
        add_address(&l, context->Rip);
        RUNTIME_FUNCTION *function = RtlLookupFunctionEntry(context->Rip, &base, NULL);
        if (function) {
            void *data;
            DWORD64 frame;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, context->Rip, function, context, &data, &frame, NULL);
        } else {                                           // a function that calls nobody: only the way back lies on the stack
            if (i) break;
            context->Rip = *(const DWORD64 *)(uintptr_t)context->Rsp;
            context->Rsp += 8;
        }
    }
    add(&l, "\n");
    write_lines(&l);
}
static LPTOP_LEVEL_EXCEPTION_FILTER next_filter;           // of whoever wanted to know it before us: engine_tests prints a report of its own
static LONG WINAPI on_exception(EXCEPTION_POINTERS *e) {
    static CONTEXT context;
    const DWORD code = e->ExceptionRecord->ExceptionCode;
    context = *e->ContextRecord;
    report(code == EXCEPTION_ACCESS_VIOLATION ? "it touched memory that is not there" : code == EXCEPTION_STACK_OVERFLOW ? "there is no more stack" : code == EXCEPTION_INT_DIVIDE_BY_ZERO ? "a division by zero" : "an exception", code, &context);
    return next_filter ? next_filter(e) : EXCEPTION_CONTINUE_SEARCH;      // Windows ends it, as without us
}
static void on_abort(int unused) {                         // an assert, or a library that gave up
    static CONTEXT context;
    (void)unused;
    RtlCaptureContext(&context);
    report("it stopped itself", SIGABRT, &context);
}
void plat_watch_crashes(const char *path, const char *text, const size_t *gone, const size_t *bytes) {
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, crash.path, PATH_CAP) <= 0 || strlen(path) >= sizeof crash.log) return;
    memcpy(crash.log, path, strlen(path) + 1);
    crash.text = text, crash.gone = gone, crash.bytes = bytes;
    plat_build_id();
    if (!crash.watches) {
        ULONG room = 64 * 1024;                            // left for the handler when the stack is full
        SetThreadStackGuarantee(&room);
        next_filter = SetUnhandledExceptionFilter(on_exception);
        if (next_filter == on_exception) next_filter = NULL;
        signal(SIGABRT, on_abort);
    }
    crash.watches = true;
}
const char *plat_build_id(void) {
    uint64_t size;
    uint32_t stamp;
    if (!crash.build[0]) own_base(&size, &stamp), snprintf(crash.build, sizeof crash.build, "%08x", stamp);
    return crash.build;
}
void plat_system_text(char *out, size_t cap) {
    typedef LONG(WINAPI * GetVersionFunction)(OSVERSIONINFOW *);
    OSVERSIONINFOW v = {.dwOSVersionInfoSize = sizeof v};
    SYSTEM_INFO info;
    MEMORYSTATUSEX memory = {.dwLength = sizeof memory};
    const HMODULE nt = GetModuleHandleW(L"ntdll.dll");     // GetVersionEx says Windows 8 to everybody who does not name the newer ones in the manifest
    FARPROC at = nt ? GetProcAddress(nt, "RtlGetVersion") : NULL;
    GetVersionFunction get;
    memcpy(&get, &at, sizeof get);
    if (get) get(&v);
    GetNativeSystemInfo(&info);
    GlobalMemoryStatusEx(&memory);
    snprintf(out, cap, "Windows %lu.%lu.%lu, %lu cores, %llu GB", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, info.dwNumberOfProcessors, (unsigned long long)((memory.ullTotalPhys + (1ull << 29)) >> 30));
}
#else
static uint64_t own_base, own_end;                         // of the program in memory
static int look_at_program(struct dl_phdr_info *info, size_t size, void *unused) {      // the first one is the program itself
    (void)size, (void)unused;
    own_base = info->dlpi_addr;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *p = &info->dlpi_phdr[i];
        if (p->p_type == PT_LOAD && info->dlpi_addr + p->p_vaddr + p->p_memsz > own_end) own_end = info->dlpi_addr + p->p_vaddr + p->p_memsz;
        if (p->p_type != PT_NOTE || crash.build[0]) continue;
        for (size_t at = 0; at + sizeof(ElfW(Nhdr)) <= p->p_memsz;) {
            const uint8_t *note = (const uint8_t *)(uintptr_t)(info->dlpi_addr + p->p_vaddr + at);
            ElfW(Nhdr) head;
            memcpy(&head, note, sizeof head);
            const size_t name = (head.n_namesz + 3u) & ~3u, data = (head.n_descsz + 3u) & ~3u;
            if (head.n_type == NT_GNU_BUILD_ID && head.n_namesz == 4 && memcmp(note + sizeof head, "GNU", 4) == 0)
                for (size_t k = 0; k < head.n_descsz && k < 8; k++) snprintf(crash.build + 2 * k, 3, "%02x", note[sizeof head + name + k]);
            at += sizeof head + name + data;
        }
    }
    return 1;
}
const char *plat_build_id(void) {
    if (!own_end) dl_iterate_phdr(look_at_program, NULL);
    return crash.build[0] ? crash.build : "unknown";
}

static void write_all(int f, const char *text, size_t bytes) {
    for (ssize_t n; bytes && (n = write(f, text, bytes)) > 0; bytes -= (size_t)n) text += n;
}
static void on_signal(int which) {
    static Lines l;
    static void *frames[FRAMES];
    if (crash.watches) {
        crash.watches = false;                             // once, also when two threads fall over at the same time
        const int count = backtrace(frames, FRAMES);
        const char *what = which == SIGSEGV || which == SIGBUS ? "it touched memory that is not there, or there is no more stack" : which == SIGFPE ? "a calculation that cannot be done" : which == SIGABRT ? "it stopped itself" : "something that is no program";
        add(&l, "crashed: "), add(&l, what), add(&l, " (signal "), add_hex(&l, (uint64_t)which), add(&l, "), build "), add(&l, crash.build), add(&l, "\n   ");
        for (int i = 0; i < count; i++) {
            const uint64_t address = (uint64_t)(uintptr_t)frames[i];
            Dl_info info = {0};
            if (address >= own_base && address < own_end) add_frame(&l, address, own_base, NULL, true);
            else if (dladdr(frames[i], &info)) add_frame(&l, address, (uint64_t)(uintptr_t)info.dli_fbase, info.dli_fname, false);
            else add(&l, " ?");
        }
        add(&l, "\n");
        own_the_log();
        const int f = open(crash.path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        if (f >= 0) {
            const size_t gone = *crash.gone, bytes = *crash.bytes;
            if (bytes > gone) write_all(f, crash.text + gone, bytes - gone);
            write_all(f, l.text, l.used);
            fsync(f);
            close(f);
        }
    }
    raise(which);                                          // the system's own end now, with its exit code and its core: SA_RESETHAND has put it back
}
void plat_watch_crashes(const char *path, const char *text, const size_t *gone, const size_t *bytes) {
    static const int SIGNALS[] = {SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT};
    if ((size_t)snprintf(crash.path, sizeof crash.path, "%s", path) >= sizeof crash.path) return;
    memcpy(crash.log, crash.path, sizeof crash.log);
    crash.text = text, crash.gone = gone, crash.bytes = bytes;
    plat_build_id();
    void *first[1];
    backtrace(first, 1);                                   // the first call loads a library, and that allocates
    crash.watches = true;
    sigaltstack(&(stack_t){.ss_sp = crash.stack, .ss_size = sizeof crash.stack}, NULL);
    struct sigaction action = {.sa_handler = on_signal, .sa_flags = (int)(SA_ONSTACK | SA_RESETHAND)};
    sigemptyset(&action.sa_mask);
    for (size_t i = 0; i < sizeof SIGNALS / sizeof *SIGNALS; i++) sigaction(SIGNALS[i], &action, NULL);
}

void plat_system_text(char *out, size_t cap) {
    char text[2048], name[128] = "";
    struct utsname u = {0};
    uname(&u);
    const int f = open("/etc/os-release", O_RDONLY | O_CLOEXEC);             // PRETTY_NAME="SteamOS Holo"
    const ssize_t n = f >= 0 ? read(f, text, sizeof text - 1) : 0;
    if (f >= 0) close(f);
    text[n > 0 ? n : 0] = 0;
    const char *at = strstr(text, "PRETTY_NAME=");
    if (at) sscanf(at, "PRETTY_NAME=%*[\"']%127[^\"'\n]", name);
    const long long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGESIZE);
    snprintf(out, cap, "%s, %s %s, %ld cores, %lld GB", name[0] ? name : "Linux", u.sysname, u.release, sysconf(_SC_NPROCESSORS_ONLN), (pages * page + (1ll << 29)) >> 30);
}
#endif
