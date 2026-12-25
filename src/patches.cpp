#include <windows.h>
#include <cstdint>
#include <cstring>
#include "patches.h"
#include "dialog.h"
#include "settings.h"
#include "video.h"
#include "frame.h"
#include "graphics.h"
#include <initializer_list>
#include "window.h"
#include "camera.h"
#include "culling.h"
#include "extras.h"
#include "extra_menu.h"
#include "hud.h"
#include "memory.h"
#include "splash.h"
#include "input/input.h"
#include "input/menu_input.h"

namespace {
struct Patch {
    uintptr_t address;
    size_t size;
    const char* original;
    const char* patched;    // rel32 values point into ITS image
    uint32_t handlerRva;    // 0 = plain byte patch
    bool ported;            // informational; hooks are listed in InstallHooks()
};

const Patch kPatches[] = {
#include "patch_table.inc"
};

uint32_t Crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; ++i) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}
}

bool IsSupportedGame() {
    MEMORY_BASIC_INFORMATION mbi{};
    const auto* code = reinterpret_cast<const uint8_t*>(0x401000);
    if (!VirtualQuery(code, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
    return Crc32(code, 0x100) == 0x1996DFA2u;
}

namespace {
// Replaces the whole range with [push edx] call/jmp fn, padded with NOPs.
bool HookCall(uintptr_t address, const void* fn, bool pushEdx, uint8_t opcode = 0xE8) {
    for (const Patch& p : kPatches) {
        if (p.address != address) continue;
        auto* target = reinterpret_cast<uint8_t*>(address);
        if (std::memcmp(target, p.original, p.size) != 0) return false;
        DWORD old = 0;
        if (!VirtualProtect(target, p.size, PAGE_EXECUTE_READWRITE, &old)) return false;
        std::memset(target, 0x90, p.size);
        uint8_t* at = target;
        if (pushEdx) *at++ = 0x52;
        *at = opcode;
        const int32_t rel = int32_t(uintptr_t(fn) - uintptr_t(at + 5));
        std::memcpy(at + 1, &rel, sizeof(rel));
        VirtualProtect(target, p.size, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, p.size);
        return true;
    }
    return false;
}
}

namespace {
// The game drops to 640x480 before each movie (0x478A60) and restores afterwards (0x478F70).
// Both already do nothing in windowed mode; make them always return early (mov eax,1 / ret).
bool KeepResolutionForMovies(uintptr_t address) {
    const uint8_t expected[] = {0xA1, 0x30, 0xC6, 0x6B, 0x00, 0x85};   // mov eax,[Windowed] / test
    const uint8_t patch[] = {0xB8, 0x01, 0x00, 0x00, 0x00, 0xC3};
    auto* target = reinterpret_cast<uint8_t*>(address);
    if (std::memcmp(target, expected, sizeof(expected)) != 0) return false;
    DWORD old = 0;
    if (!VirtualProtect(target, sizeof(patch), PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(target, patch, sizeof(patch));
    VirtualProtect(target, sizeof(patch), old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(patch));
    return true;
}
}

namespace {
// Plain byte patch taken straight from the table.
bool ApplyBytes(uintptr_t address) {
    for (const Patch& p : kPatches) {
        if (p.address != address || p.handlerRva != 0) continue;
        void* target = reinterpret_cast<void*>(address);
        if (std::memcmp(target, p.original, p.size) != 0) return false;
        DWORD old = 0;
        if (!VirtualProtect(target, p.size, PAGE_EXECUTE_READWRITE, &old)) return false;
        std::memcpy(target, p.patched, p.size);
        VirtualProtect(target, p.size, old, &old);
        FlushInstructionCache(GetCurrentProcess(), target, p.size);
        return true;
    }
    return false;
}
}

bool InstallHooks() {
    bool ok = HookCall(0x45030E, reinterpret_cast<const void*>(&ShowSetupDialog), false);
    ok &= HookCall(0x4797C2, reinterpret_cast<const void*>(&LoadExtraSettings), true);
    ok &= HookCall(0x479E10, reinterpret_cast<const void*>(&SaveExtraSettings), true);
    ok &= HookCall(0x478AC0, reinterpret_cast<const void*>(&PlayMovie), false, 0xE9);
    ok &= KeepResolutionForMovies(0x478A60);
    ok &= KeepResolutionForMovies(0x478F70);
    ok &= InstallWindowHooks();
    ok &= InstallCullingHook();
    ok &= InstallHudHooks();
    ok &= InstallExtraHooks();
    ok &= InstallExtraMenuHooks();
    ok &= InstallCameraHooks();
    ok &= InstallInputHook();
    ok &= InstallMenuHooks();
    ok &= HookCall(0x4B89B0, reinterpret_cast<const void*>(&ShowSplash), false, 0xE9);
    ok &= HookCall(0x479430, reinterpret_cast<const void*>(&PumpAndLimit), false, 0xE9);
    // motion blur: the game turns it off when antialiasing is on (and the reverse); SMAA allows both
    for (uintptr_t site : {0x450154u, 0x45B52Bu, 0x45B535u}) ok &= ApplyBytes(site);
    // don't turn antialiasing off on modes without multisampling: SMAA doesn't need it
    ok &= ApplyBytes(0x45B57D);
    // keep the Direct3D device across Alt+Tab and reset it instead of recreating it
    ok &= ApplyBytes(0x45CD44);
    for (uintptr_t site : {0x45B74Eu, 0x45B959u, 0x45B998u})
        ok &= HookCall(site, reinterpret_cast<const void*>(&CreateOrResetDevice), false);
    ok &= HookCall(0x47FBE0, reinterpret_cast<const void*>(&ScaleProjection), false, 0xE9);
    return ok;
}
