#pragma once
#include <windows.h>

struct ExtraSettings { DWORD windowed = 1, framerate = 1 /* 0=30, 1=60, 2=120 */, disableVideos = 0, skipIntro = 0, borderless = 0; };
extern ExtraSettings g_extra;

// Borderless is a kind of windowed mode: "borderless" only counts while "windowed" is set.
enum class WindowMode { Fullscreen, Windowed, Borderless };
inline WindowMode CurrentWindowMode() {
    if (!g_extra.windowed) return WindowMode::Fullscreen;
    return g_extra.borderless ? WindowMode::Borderless : WindowMode::Windowed;
}

void __stdcall LoadExtraSettings(HKEY key);   // replaces a RegQueryValueExA call in the game
void __stdcall SaveExtraSettings(HKEY key);   // replaces a RegSetValueExA call in the game
void ResetSettings();

// Antialiasing as confirmed in the setup dialog (-1 = dialog not used).
extern int g_msaaChoice;
