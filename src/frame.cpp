#include <windows.h>
#include "frame.h"
#include "settings.h"
#include "window.h"

namespace {
// Number of the frame slot we are in: increases "fps" times per second.
unsigned long long FrameSlot(unsigned fps) {
    static LARGE_INTEGER frequency = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f; }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<unsigned long long>(now.QuadPart) * fps / frequency.QuadPart;
}
}

bool PumpMessagesOnly() {
    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) {
            PostQuitMessage(int(msg.wParam));   // leave it for the game's own loop
            return false;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return *reinterpret_cast<int*>(0x5935B8) == 0;   // set by Alt+F4 / window close
}

int __cdecl PumpAndLimit() {
    // zero-length mouse move, as in the original: keeps the screensaver away
    POINT cursor;
    if (GetCursorPos(&cursor)) SetCursorPos(cursor.x, cursor.y);
    mouse_event(MOUSEEVENTF_MOVE, 0, 0, 0, 0);

    MSG msg;
    while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) return 1;
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    UpdateMouse();

    static const unsigned kRates[] = {30, 60, 120};
    const unsigned fps = kRates[g_extra.framerate < 3 ? g_extra.framerate : 1];
    static unsigned long long previous = 0;
    static unsigned previousFps = 0;
    if (fps != previousFps) { previous = 0; previousFps = fps; }
    unsigned long long slot;
    while ((slot = FrameSlot(fps)) <= previous) YieldProcessor();
    previous = slot;
    return 0;
}
