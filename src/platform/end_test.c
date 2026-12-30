// Windows shuts down: the program hears it as if somebody had closed the window, and Windows waits until it has saved.
#include "platform/platform.h"
#include "base/test.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static BOOL CALLBACK tell(HWND window, LPARAM message) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId()) SendNotifyMessageW(window, (UINT)message, message == WM_ENDSESSION, 0);        // as Windows does, but nobody waits
    return TRUE;
}
static bool hears_quit(uint32_t ms) {
    for (const uint64_t start = plat_now_ns(); plat_now_ns() - start < ms * 1000000u; plat_sleep_ns(2000000))
        if (plat_poll().quit) return true;
    return false;
}

TEST(platform_hears_that_windows_shuts_down) {
    if (!plat_init(PLAT_SDL3, "test", 64, 64, true)) { printf("  skipped: %s\n", plat_error()); return; }
    HWND last = NULL;
    for (int i = 0; i < 500 && !(last = FindWindowExW(NULL, last, L"QGE end", NULL)); i++) plat_sleep_ns(2000000);
    CHECK(last != NULL && !hears_quit(20));
    EnumWindows(tell, WM_QUERYENDSESSION);
    CHECK(!hears_quit(50));                                // another program may still say no
    EnumWindows(tell, WM_ENDSESSION);
    CHECK(hears_quit(2000) && !hears_quit(20));            // once
    plat_shutdown();
}
#endif
