// The engine_tests program. The tests are in src/<module>/<module>_test.c.
#include "platform/platform.h"
#define TEST_MAIN
#define TEST_BLOCKS plat_blocks()
#include "base/test.h"
#include <setjmp.h>
#include <signal.h>

// Where a test crashed: Windows says nothing but a number. The sanitizers have a better report of their own.
#ifdef _WIN32
#if !__has_feature(address_sanitizer)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dbghelp.h>
#pragma comment(lib, "dbghelp")

static LONG WINAPI on_crash(EXCEPTION_POINTERS *e) {
    const HANDLE self = GetCurrentProcess();
    CONTEXT c = *e->ContextRecord;
    const EXCEPTION_RECORD *r = e->ExceptionRecord;
    printf("CRASH %08lX at %p, address %p, thread %lu\n", r->ExceptionCode, r->ExceptionAddress, r->NumberParameters > 1 ? (void *)r->ExceptionInformation[1] : NULL, GetCurrentThreadId());
    SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME);
    SymInitialize(self, NULL, TRUE);
    STACKFRAME64 f = {.AddrPC = {.Offset = c.Rip, .Mode = AddrModeFlat}, .AddrFrame = {.Offset = c.Rbp, .Mode = AddrModeFlat}, .AddrStack = {.Offset = c.Rsp, .Mode = AddrModeFlat}};
    for (int i = 0; i < 40 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, self, GetCurrentThread(), &f, &c, NULL, SymFunctionTableAccess64, SymGetModuleBase64, NULL) && f.AddrPC.Offset; i++) {
        union { SYMBOL_INFO info; char room[sizeof(SYMBOL_INFO) + 256]; } name = {.info = {.SizeOfStruct = sizeof(SYMBOL_INFO), .MaxNameLen = 255}};
        IMAGEHLP_MODULE64 module = {.SizeOfStruct = sizeof module};
        IMAGEHLP_LINE64 line = {.SizeOfStruct = sizeof line};
        DWORD64 into = 0;
        DWORD column = 0;
        const bool named = SymFromAddr(self, f.AddrPC.Offset, &into, &name.info), placed = SymGetLineFromAddr64(self, f.AddrPC.Offset, &column, &line);
        SymGetModuleInfo64(self, f.AddrPC.Offset, &module);
        printf("  %s!%s+0x%llx", module.ModuleName, named ? name.info.Name : "?", named ? into : f.AddrPC.Offset - module.BaseOfImage);
        if (placed) printf("  %s:%lu", line.FileName, line.LineNumber);
        printf("\n");
    }
    fflush(stdout);
    return EXCEPTION_CONTINUE_SEARCH;
}
__attribute__((constructor)) static void hear_crashes(void) { SetUnhandledExceptionFilter(on_crash); }
#endif
#endif

static jmp_buf after_abort;
static void on_abort(int signal_number) {
    (void)signal_number;
    longjmp(after_abort, 1);
}

bool test_asserts(void (*mistake)(void)) {
    void (*before)(int) = signal(SIGABRT, on_abort);
    bool caught = setjmp(after_abort) != 0;
    if (!caught) mistake();
    signal(SIGABRT, before);
    return caught;
}
