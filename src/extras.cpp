#include <windows.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "extras.h"
#include "memory.h"

namespace {
// 0x470D86: create the thread, then pin it to the highest core the process may use (never core 0).
HANDLE WINAPI CreatePinnedThread(LPSECURITY_ATTRIBUTES attributes, SIZE_T stack, LPTHREAD_START_ROUTINE start,
                                 LPVOID parameter, DWORD flags, LPDWORD id) {
    const HANDLE thread = CreateThread(attributes, stack, start, parameter, flags, id);
    if (!thread) return thread;
    static DWORD_PTR core = 0;
    if (!core) {
        DWORD_PTR process = 0, system = 0;
        if (GetProcessAffinityMask(GetCurrentProcess(), &process, &system))
            for (int bit = 31; bit > 0; --bit)
                if (process & (DWORD_PTR(1) << bit)) { core = DWORD_PTR(1) << bit; break; }
    }
    if (core) SetThreadAffinityMask(thread, core);
    return thread;
}

// 0x4B8C8B: the game always asks for the default language (-1). Pick the folder that exists.
void __cdecl LoadLanguage(int fallback) {
    const auto load = reinterpret_cast<void(__cdecl*)(int)>(0x48AEA0);
    const char* const files[] = {"PCFrench\\locals.bin", "PCGerman\\locals.bin", "PCItalian\\locals.bin",
                                 "PCSpanish\\locals.bin", "PCJapan\\locals.bin"};
    for (int i = 0; i < 5; ++i)
        if (GetFileAttributesA(files[i]) != INVALID_FILE_ATTRIBUTES) { load(i + 1); return; }
    load(fallback);
}

// Optional, in dinput_sdl.ini next to sr2.exe:
//   [Keyboard]
//   WalkKey=0xA4     ; toggles walking; Windows virtual-key code, 0xA4 = Left Alt, 0 = off
//   WalkSpeed=39     ; how far the "stick" is pushed while walking, percent
int g_walkKey = VK_LMENU;   // Left Alt
bool g_walking = false;
float g_walkDeflection = 0.39f;   // even diagonally (x 1.41) below the game's run thresholds

void LoadWalkSettings() {
    char text[16];
    GetPrivateProfileStringA("Keyboard", "WalkKey", "0xA4", text, sizeof(text), ".\\dinput_sdl.ini");
    g_walkKey = int(std::strtol(text, nullptr, 0));
    const UINT percent = GetPrivateProfileIntA("Keyboard", "WalkSpeed", 39, ".\\dinput_sdl.ini");
    if (percent >= 1 && percent <= 100) g_walkDeflection = percent / 100.0f;
}

// Called whenever an arrow key is held: the value the game uses for each pressed direction.
void __cdecl SetKeyDeflection() {
    *reinterpret_cast<float*>(0x6D05F0) = g_walking ? g_walkDeflection : 1.0f;
}

// Writes "call fn" over "size" bytes (padded with NOPs) if they match "expected".
bool Call(uintptr_t address, const uint8_t* expected, size_t size, const void* fn) {
    uint8_t patch[8];
    std::memset(patch, 0x90, sizeof(patch));
    patch[0] = 0xE8;
    const int32_t rel = int32_t(uintptr_t(fn) - (address + 5));
    std::memcpy(patch + 1, &rel, 4);
    return WriteMemory(address, expected, patch, size);
}
}

// Flips on release, so that Alt+Tab (Tab pressed, or focus lost) does not toggle.
void UpdateWalkToggle(bool focused) {
    static bool held = false, combined = false;
    if (!focused || g_walkKey <= 0) { held = false; return; }
    const bool down = (GetAsyncKeyState(g_walkKey) & 0x8000) != 0;
    if (down) {
        if (!held) combined = false;
        if (GetAsyncKeyState(VK_TAB) & 0x8000) combined = true;
    } else if (held && !combined) {
        g_walking = !g_walking;
    }
    held = down;
}

bool InstallExtraHooks() {
    const uint8_t createThread[] = {0xFF, 0x15, 0x98, 0x30, 0x4E, 0x00};
    bool ok = Call(0x470D86, createThread, sizeof(createThread),
                   reinterpret_cast<const void*>(&CreatePinnedThread));

    const uint8_t language[] = {0xE8, 0x10, 0x22, 0xFD, 0xFF};
    ok &= Call(0x4B8C8B, language, sizeof(language), reinterpret_cast<const void*>(&LoadLanguage));

    // The options menu toggles the flag, then rebuilds the device. SMAA reads the flag
    // every frame, so the rebuild (0x47AD1F) can simply go.
    const uint8_t rebuild[] = {0xE8, 0xEC, 0x1C, 0xFE, 0xFF};
    const uint8_t nops[] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    ok &= WriteMemory(0x47AD1F, rebuild, nops, sizeof(rebuild));

    // Arrow keys: the game ramps them from 0 to full deflection, so Raziel walks before he
    // runs. Replace that whole block (0x48BC7C..0x48BCB9) with a call to SetKeyDeflection.
    const uint8_t ramp[] = {
        0xE8, 0xAF, 0x56, 0x02, 0x00, 0x89, 0x44, 0x24, 0x14, 0xDB, 0x44, 0x24,
        0x14, 0xD8, 0x0D, 0x14, 0x34, 0x4E, 0x00, 0xD8, 0x0D, 0x04, 0x19, 0x57,
        0x00, 0xD8, 0x05, 0xF0, 0x05, 0x6D, 0x00, 0xD9, 0x15, 0xF0, 0x05, 0x6D,
        0x00, 0xD8, 0x1D, 0xA0, 0x32, 0x4E, 0x00, 0xDF, 0xE0, 0x25, 0x00, 0x41,
        0x00, 0x00, 0x75, 0x0A, 0xC7, 0x05, 0xF0, 0x05, 0x6D, 0x00, 0x00, 0x00,
        0x80, 0x3F};
    uint8_t call[sizeof(ramp)];
    std::memset(call, 0x90, sizeof(call));
    call[0] = 0xE8;
    const int32_t rel = int32_t(uintptr_t(&SetKeyDeflection) - (0x48BC7C + 5));
    std::memcpy(call + 1, &rel, 4);
    ok &= WriteMemory(0x48BC7C, ramp, call, sizeof(call));
    LoadWalkSettings();

    // First-run mode picking also turns antialiasing off on modes without multisampling.
    const uint8_t noMsaa[] = {0x89, 0x3D, 0x5C, 0xC6, 0x6B, 0x00};
    ok &= WriteMemory(0x450137, noMsaa, nops, sizeof(noMsaa));
    return ok;
}
