#include <windows.h>
#include "window.h"
#include "memory.h"
#include "settings.h"
#include "hud.h"

namespace {
HWND& GameWindow() { return *reinterpret_cast<HWND*>(0x6BC628); }

void Quit() {
    PostQuitMessage(0);
    *reinterpret_cast<int*>(0x702C6C) = 1;
    *reinterpret_cast<int*>(0x5935B8) = 1;   // makes the game's message pump report "quit"
}

BOOL WINAPI SetCursorClientPos(int x, int y);

WindowMode g_mode = WindowMode::Fullscreen;
bool g_recentre = false;    // the pointer was free: put it back before using it for the camera
bool g_menuMouse = false;   // the pointer is steering the menu cursor
LPARAM g_pointer = -1;      // where it last was, in client coordinates (-1 = not known yet)

void Recentre() {
    g_recentre = false;
    SetCursorClientPos(*reinterpret_cast<int*>(0x5B1588) / 2, *reinterpret_cast<int*>(0x5E230C) / 2);
    *reinterpret_cast<int*>(0x56D1F0) = 0;   // ignore the move that warp causes
}

LRESULT CALLBACK WindowProc(HWND window, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_SYSKEYDOWN && wParam == VK_F4) {
        Quit();
        return DefWindowProcA(window, msg, wParam, lParam);
    }
    // A lone Alt press opens the window menu, which pauses the game until another key.
    if (msg == WM_SYSCOMMAND && (wParam & 0xFFF0) == SC_KEYMENU) return 0;
    if (msg == WM_CLOSE && g_extra.windowed) {   // title bar close button
        Quit();
        return 0;
    }
    // Hide the pointer only while playing; show it over the game when another window has the focus.
    if (msg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT) {
        SetCursor(GetForegroundWindow() == window ? nullptr : LoadCursorA(nullptr, IDC_ARROW));
        return TRUE;
    }
    // The game treats every mouse move as camera input and warps the cursor back to the
    // middle, even when another window has the focus. Keep those moves from it.
    if (msg == WM_KILLFOCUS) g_recentre = true;
    if (msg == WM_MOUSEMOVE) {
        // Windows also sends this when nothing has moved (the frame limiter's zero-length move
        // does so every frame), which must not take the selection from the keyboard or pad.
        const bool moved = g_pointer != -1 && g_pointer != lParam;
        g_pointer = lParam;
        if (GetForegroundWindow() != window) return DefWindowProcA(window, msg, wParam, lParam);
        // In a window with a menu open, follow the pointer instead of holding it in the
        // middle, so that it can leave for the title bar or another window.
        RECT client;
        if (g_mode != WindowMode::Fullscreen && MenuOpen() && GetClientRect(window, &client) &&
            client.right > 0 && client.bottom > 0) {
            if (moved)
                SetMenuCursor(float(short(LOWORD(lParam))) / client.right,
                              float(short(HIWORD(lParam))) / client.bottom);
            g_recentre = g_menuMouse = true;
            return DefWindowProcA(window, msg, wParam, lParam);
        }
        if (g_recentre) {   // back to the camera: re-centre first, so it doesn't jump
            Recentre();
            return DefWindowProcA(window, msg, wParam, lParam);
        }
    }
    return reinterpret_cast<WNDPROC>(0x479220)(window, msg, wParam, lParam);
}

// What the window was last set up for, so that an Alt+Tab reset leaves a moved window alone.
int g_width = 0, g_height = 0;

DWORD Style(WindowMode mode) {
    return mode == WindowMode::Windowed ? (WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN) : WS_POPUP;
}

// Outer size and centred position that give a client area of width x height.
RECT WindowedPlacement(int width, int height) {
    RECT r = {0, 0, width, height};
    AdjustWindowRectEx(&r, Style(WindowMode::Windowed), FALSE, 0);
    const int w = r.right - r.left, h = r.bottom - r.top;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2, y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    return {x, y, w, h};   // used as x, y, width, height
}

// The whole of the monitor the window is on (the primary one before there is a window).
// Direct3D stretches the picture to fill it.
RECT BorderlessPlacement(HWND window) {
    MONITORINFO info = {};
    info.cbSize = sizeof(info);
    const POINT origin = {0, 0};
    const HMONITOR monitor = window ? MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST)
                                    : MonitorFromPoint(origin, MONITOR_DEFAULTTOPRIMARY);
    if (!GetMonitorInfoA(monitor, &info))
        return {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    const RECT& m = info.rcMonitor;
    return {m.left, m.top, m.right - m.left, m.bottom - m.top};   // x, y, width, height
}

void __cdecl CreateGameWindow() {
    const HINSTANCE game = GetModuleHandleA(nullptr);
    WNDCLASSA wc = {};
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = game;
    wc.hIcon = LoadIconA(game, MAKEINTRESOURCEA(102));
    wc.hCursor = LoadCursorA(game, MAKEINTRESOURCEA(124));
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = "SOULREAVER";
    RegisterClassA(&wc);

    const WindowMode mode = CurrentWindowMode();
    // Without this, Windows display scaling stretches the window and misreports the monitor size.
    // Set it in every mode: borderless can be picked later, from the menu.
    SetProcessDPIAware();
    const DWORD style = Style(mode);
    const DWORD exStyle = mode == WindowMode::Fullscreen ? WS_EX_TOPMOST : 0;
    int width = *reinterpret_cast<int*>(0x6BC63C), height = *reinterpret_cast<int*>(0x6BC640);
    int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
    g_mode = mode;
    g_width = width;
    g_height = height;
    if (mode != WindowMode::Fullscreen) {
        // windowed: the client area matches the resolution, centred
        const RECT p = mode == WindowMode::Windowed ? WindowedPlacement(width, height) : BorderlessPlacement(nullptr);
        x = p.left;
        y = p.top;
        width = p.right;
        height = p.bottom;
    }
    GameWindow() = CreateWindowExA(exStyle, "SOULREAVER", "Soul Reaver 2", style, x, y, width, height,
                                   nullptr, nullptr, game, nullptr);
    ShowWindow(GameWindow(), mode == WindowMode::Fullscreen ? SW_MAXIMIZE : SW_SHOW);
}

// The game hides the pointer with ShowCursor, which keeps a counter and so leaves it hidden
// over the window even without the focus. WM_SETCURSOR handles visibility instead. The
// return value ends the game's "call until negative / not negative" loops at once.
int WINAPI IgnoreShowCursor(BOOL show) { return show ? 0 : -1; }

// The game passes client coordinates.
BOOL WINAPI SetCursorClientPos(int x, int y) {
    if (GameWindow() && GetForegroundWindow() != GameWindow()) return TRUE;   // not our cursor now
    g_pointer = MAKELPARAM(x, y);   // a warp is not the player moving the mouse
    POINT p = {x, y};
    if (GameWindow()) ClientToScreen(GameWindow(), &p);
    return SetCursorPos(p.x, p.y);
}
}

void UpdateGameWindow(WindowMode mode, int width, int height) {
    const HWND window = GameWindow();
    if (!window || (mode == g_mode && width == g_width && height == g_height)) return;
    g_mode = mode;
    g_width = width;
    g_height = height;
    SetWindowLongA(window, GWL_STYLE, LONG(Style(mode) | WS_VISIBLE));
    if (mode == WindowMode::Fullscreen) {
        SetWindowPos(window, HWND_TOPMOST, 0, 0, width, height, SWP_FRAMECHANGED);
        return;
    }
    const RECT p = mode == WindowMode::Windowed ? WindowedPlacement(width, height) : BorderlessPlacement(window);
    SetWindowPos(window, HWND_NOTOPMOST, p.left, p.top, p.right, p.bottom, SWP_FRAMECHANGED);
}

void UpdateMouse() {
    if (!g_menuMouse || MenuOpen() || GetForegroundWindow() != GameWindow()) return;
    g_menuMouse = false;
    Recentre();
}

bool InstallWindowHooks() {
    const uint8_t prologue[5] = {0x83, 0xEC, 0x28, 0x57, 0xB9};
    uint8_t jump[5] = {0xE9};
    const int32_t rel = int32_t(uintptr_t(&CreateGameWindow) - (0x479170 + 5));
    std::memcpy(jump + 1, &rel, 4);
    if (!WriteMemory(0x479170, prologue, jump, sizeof(jump))) return false;
    const void* cursor = reinterpret_cast<const void*>(&SetCursorClientPos);
    if (!WriteMemory(0x4E3208, nullptr, &cursor, sizeof(cursor))) return false;
    const void* show = reinterpret_cast<const void*>(&IgnoreShowCursor);
    return WriteMemory(0x4E31C8, nullptr, &show, sizeof(show));
}
