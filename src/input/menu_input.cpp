#include <windows.h>
#include <SDL3/SDL_gamepad.h>   // button and axis numbers only; no SDL calls here
#include <cstdint>
#include <cstring>
#include <initializer_list>
#ifdef _MSC_VER
#include <intrin.h>
#define CALLER_ADDRESS() reinterpret_cast<uintptr_t>(_ReturnAddress())
#else
#define CALLER_ADDRESS() reinterpret_cast<uintptr_t>(__builtin_return_address(0))
#endif
#include "input.h"
#include "menu_input.h"
#include "menu_logic.h"
#include "sdlpad.h"
#include "../memory.h"
#include "../extras.h"

namespace {
menupad::Repeater g_repeater;
unsigned g_pressed = 0;   // controller keys that count as "just pressed" since the last input update

unsigned HeldKeys() {
    const sdlpad::Snapshot pad = sdlpad::Read();
    if (!pad.connected) return 0;
    const auto button = [&](int b) { return ((pad.buttons >> b) & 1u) != 0; };
    const int x = pad.axes[SDL_GAMEPAD_AXIS_LEFTX], y = pad.axes[SDL_GAMEPAD_AXIS_LEFTY];
    const int tilt = 16000;   // about half way

    unsigned keys = 0;
    if (button(SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -tilt) keys |= menupad::Up;
    if (button(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > tilt) keys |= menupad::Down;
    if (button(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -tilt) keys |= menupad::Left;
    if (button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > tilt) keys |= menupad::Right;
    if (button(SDL_GAMEPAD_BUTTON_SOUTH)) keys |= menupad::Accept;
    if (button(SDL_GAMEPAD_BUTTON_EAST)) keys |= menupad::Back;
    if (button(SDL_GAMEPAD_BUTTON_START)) keys |= menupad::Start;
    return keys;
}

bool GameHasFocus() {
    DWORD process = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

// Replaces the two calls to the game's input update (0x48B7D0). Every loop that reads keys
// (game, menus, movies, logos) goes through one of them first.
void __cdecl UpdateInputWithPad() {
    reinterpret_cast<void(__cdecl*)()>(0x48B7D0)();
    DInputSdlStartPad();   // the menus may run before the game first reads the joystick
    UpdateWalkToggle(GameHasFocus());
    g_pressed = g_repeater.Update(GameHasFocus() ? HeldKeys() : 0, GetTickCount());
}

// Replaces the game's key/button state query at 0x48C480.
unsigned __cdecl QueryInput(int device, unsigned code) {
    const uintptr_t caller = CALLER_ADDRESS();

    // same lookup as the original function
    const auto findDevice = reinterpret_cast<const uint32_t*(__cdecl*)(int)>(0x48C4E0);
    const uint32_t* states = findDevice(device);
    unsigned state = 0;
    if (states) {
        if (code & 0x100) state = states[((code & 0xFF) + 8) * 7];
        else if (code & 0x400) state = states[((code & 0xFF) + 0x88) * 7];
    }

    // keyboard keys are 0x400 + DirectInput scan code
    if (device == 0 && (code & 0x500) == 0x400) {
        unsigned wanted = menupad::KeysForScanCode(code & 0xFF);
        // This Esc check opens the pause menu during play: Start may do that, B may not.
        if (caller == 0x4B1153) wanted &= ~unsigned(menupad::Back);
        if (g_pressed & wanted) state |= 0x14;   // down + just pressed
    }
    return state;
}

// Writes "call/jmp fn" over a 5-byte instruction after checking the current bytes.
bool Redirect(uintptr_t address, uint8_t opcode, const uint8_t (&expected)[5], const void* fn) {
    uint8_t patch[5] = {opcode};
    const int32_t rel = int32_t(uintptr_t(fn) - (address + 5));
    std::memcpy(patch + 1, &rel, 4);
    return WriteMemory(address, expected, patch, sizeof(patch));
}
}

bool InstallMenuHooks() {
    bool ok = true;
    for (uintptr_t site : {0x478FA0u, 0x479024u}) {
        uint8_t expected[5] = {0xE8};
        const int32_t rel = int32_t(0x48B7D0 - (site + 5));
        std::memcpy(expected + 1, &rel, 4);
        ok &= Redirect(site, 0xE8, expected, reinterpret_cast<const void*>(&UpdateInputWithPad));
    }
    const uint8_t queryStart[5] = {0x8B, 0x44, 0x24, 0x04, 0x50};
    ok &= Redirect(0x48C480, 0xE9, queryStart, reinterpret_cast<const void*>(&QueryInput));
    return ok;
}
