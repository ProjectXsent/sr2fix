#include <windows.h>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "extra_menu.h"
#include "memory.h"
#include "postfx.h"
#include "settings.h"

namespace {
// Menu events passed to an item's callback
constexpr int kLeft = 3, kRight = 4, kSelect = 5;

using ItemCallback = int(__cdecl*)(int parameter, int event);
using AddItemFn = void(__cdecl*)(int menu, ItemCallback, const void* parameter, int, int flags,
                                 const char* format, ...);

const auto AddItem = reinterpret_cast<AddItemFn>(0x482AE0);
int Menu() { return *reinterpret_cast<int*>(0x702C84); }
int& Flag(uintptr_t address) { return *reinterpret_cast<int*>(address); }
void RebuildDevice() { reinterpret_cast<void(__cdecl*)()>(0x45CA10)(); }
const char* GameText(int id) { return reinterpret_cast<const char*(__cdecl*)(int)>(0x48AFE0)(id); }
const char* OnOff(int value) { return value ? "on" : "off"; }
const unsigned kRates[] = {30, 60, 120};

int __cdecl WindowedItem(int, int event) {
    if (event != kLeft && event != kRight) return 0;
    // right: fullscreen -> windowed -> borderless; left goes the other way
    const int mode = (int(CurrentWindowMode()) + (event == kRight ? 1 : 2)) % 3;
    g_extra.windowed = mode != int(WindowMode::Fullscreen);
    // left alone for fullscreen, so the setup dialog's windowed box brings back the same kind
    if (g_extra.windowed) g_extra.borderless = mode == int(WindowMode::Borderless);
    RebuildDevice();
    return 1;
}

int __cdecl FramerateItem(int, int event) {
    if (event != kLeft && event != kRight) return 0;
    const DWORD current = g_extra.framerate < 3 ? g_extra.framerate : 1;
    g_extra.framerate = (current + (event == kRight ? 1 : 2)) % 3;   // the limiter reads it every frame
    return 1;
}

int __cdecl VSyncItem(int, int event) {
    if (event != kLeft && event != kRight && event != kSelect) return 0;
    Flag(0x6BC654) ^= 1;
    if (!g_extra.windowed) RebuildDevice();   // windowed mode has no VSync setting
    return 1;
}

int __cdecl MotionBlurItem(int, int event) {
    if (event != kLeft && event != kRight) return 0;
    Flag(0x6BC660) ^= 1;
    RebuildDevice();
    return 1;
}

int __cdecl BuildExtraMenu(int selected) {
    const int menu = Menu();
    AddItem(menu, nullptr, nullptr, 0, 5, "extra options");
    const char* const modes[] = {"<fullscreen>", "<windowed mode>", "<borderless window>"};
    AddItem(menu, WindowedItem, nullptr, 0, 0, modes[int(CurrentWindowMode())]);
    AddItem(menu, FramerateItem, nullptr, 0, 0, "framerate: <%d fps>",
            kRates[g_extra.framerate < 3 ? g_extra.framerate : 1]);
    AddItem(menu, VSyncItem, nullptr, 0, 0, "fullscreen vsync: <%s>", OnOff(Flag(0x6BC654)));
    if (!Flag(0x759780))   // same condition as Soul Fixer
        AddItem(menu, MotionBlurItem, nullptr, 0, 0, "motion blur: <%s>", OnOff(Flag(0x6BC660)));
    // "back" entry, using the game's own callback and text
    AddItem(menu, reinterpret_cast<ItemCallback>(0x47AC10), nullptr, 0, 0x18, GameText(Flag(0x6BC70C) ? 4 : 0x11));
    return selected;
}

int __cdecl OpenExtraMenu(int builder, int event) {
    if (event != kSelect) return 0;
    reinterpret_cast<void(__cdecl*)(int, int)>(0x4829F0)(Menu(), builder);
    return 1;
}

// Replaces the calls that add "back" to the graphics options: add our entry first.
void __cdecl AddBackItem(int menu, ItemCallback callback, const void* parameter, int unused, int flags,
                         const char* text) {
    AddItem(menu, OpenExtraMenu, reinterpret_cast<const void*>(&BuildExtraMenu), 0, 0, "extra options");
    AddItem(menu, callback, parameter, unused, flags, text);
}

// 0x45B3B0 only released Direct3D itself. Release the device first.
void __cdecl ReleaseDirect3D() {
    IUnknown*& device = *reinterpret_cast<IUnknown**>(0x5B10D8);
    IUnknown*& d3d = *reinterpret_cast<IUnknown**>(0x5E22D4);
    if (device) {
        PostFxRelease();   // SMAA and gamma resources hold references to the device
        device->Release();
        device = nullptr;
    }
    if (d3d) {
        d3d->Release();
        d3d = nullptr;
    }
}

bool Branch(uint8_t opcode, uintptr_t site, const uint8_t* expected, const void* target) {
    uint8_t patch[5] = {opcode};
    const int32_t rel = int32_t(uintptr_t(target) - (site + 5));
    std::memcpy(patch + 1, &rel, 4);
    return WriteMemory(site, expected, patch, sizeof(patch));
}
}

bool InstallExtraMenuHooks() {
    // The graphics menu adds "back" in one of two places (0x47B0D7 normally, 0x47B0B1
    // when 0x6BC70C is set, e.g. after a resolution change). Hook both.
    bool ok = true;
    for (uintptr_t site : {uintptr_t(0x47B0B1), uintptr_t(0x47B0D7)}) {
        uint8_t addBack[5] = {0xE8};
        const int32_t rel = int32_t(0x482AE0 - (site + 5));
        std::memcpy(addBack + 1, &rel, 4);
        ok &= Branch(0xE8, site, addBack, reinterpret_cast<const void*>(&AddBackItem));
    }

    const uint8_t release[5] = {0xA1, 0xD4, 0x22, 0x5E, 0x00};
    ok &= Branch(0xE9, 0x45B3B0, release, reinterpret_cast<const void*>(&ReleaseDirect3D));
    return ok;
}
