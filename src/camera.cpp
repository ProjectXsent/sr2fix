// The game tilts its camera up and down for the mouse only. For a controller it sets the
// vertical input to zero and clears the tilt every frame.
//
// Optional, in dinput_sdl.ini:
//   [Camera]
//   RightStickY=1    ; 0 leaves the game as it was
//   InvertY=0        ; 1 flips the direction
//   SpeedY=100       ; percent; 100 moves as fast as the left/right camera
#include <windows.h>
#include <SDL3/SDL_gamepad.h>   // axis numbers only
#include <cstdint>
#include <cstring>
#include "camera.h"
#include "memory.h"
#include "input/sdlpad.h"

namespace {
float g_speed = 1.0f;

// The right stick's height as the game's vertical camera input (-1..1), returned as raw bits.
uint32_t __cdecl PadPitch(uint8_t* camera) {
    float value = 0.0f;
    // "Camera Control" in the game's options (registry value CameraControl). The game applies it by
    // zeroing the right stick's axes, which reading the controller here would get around.
    const bool enabled = *reinterpret_cast<const int*>(0x6BC6F0) != 0;
    if (!enabled) *reinterpret_cast<float*>(camera + 0x8CC) = 0.0f;   // level the tilt, as the game did
    const sdlpad::Snapshot pad = sdlpad::Read();
    if (enabled && pad.connected) {
        constexpr float kDeadZone = 0.2f;   // the game uses the same for its own stick axes
        const float raw = pad.axes[SDL_GAMEPAD_AXIS_RIGHTY] / 32767.0f;
        const float size = raw < 0 ? -raw : raw;
        if (size > kDeadZone) {
            value = (size - kDeadZone) / (1.0f - kDeadZone);
            if (value > 1.0f) value = 1.0f;
            if (raw < 0) value = -value;
        }
    }
    // same convention as the mouse, including the game's own option at 0x6BC6D4
    if (*reinterpret_cast<const int*>(0x6BC6D4) == 0) value = -value;
    value *= g_speed;
    uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

void Relative(uint8_t* at, uintptr_t from, uintptr_t to) {
    const int32_t rel = int32_t(to - (from + 5));
    std::memcpy(at + 1, &rel, 4);
}
}

bool InstallCameraHooks() {
    const char* const ini = ".\\dinput_sdl.ini";
    if (!GetPrivateProfileIntA("Camera", "RightStickY", 1, ini)) return true;
    UINT speed = GetPrivateProfileIntA("Camera", "SpeedY", 100, ini);
    if (speed < 10 || speed > 400) speed = 100;
    g_speed = speed / 100.0f;
    if (GetPrivateProfileIntA("Camera", "InvertY", 0, ini)) g_speed = -g_speed;

    // 0x492CDB stores 0 as the controller's vertical input. Jump to a stub that stores ours:
    //   push ecx; push edx; push esi (camera); call PadPitch; add esp,4; pop edx; pop ecx;
    //   mov [esp+10h],eax; jmp 0x492CE3
    uint8_t code[] = {0x51, 0x52, 0x56, 0xE8, 0, 0, 0, 0, 0x83, 0xC4, 0x04, 0x5A, 0x59,
                      0x89, 0x44, 0x24, 0x10, 0xE9, 0, 0, 0, 0};
    auto* stub = static_cast<uint8_t*>(VirtualAlloc(nullptr, sizeof(code), MEM_COMMIT | MEM_RESERVE,
                                                    PAGE_EXECUTE_READWRITE));
    if (!stub) return false;
    Relative(code + 3, uintptr_t(stub) + 3, uintptr_t(&PadPitch));
    Relative(code + 17, uintptr_t(stub) + 17, 0x492CE3);
    std::memcpy(stub, code, sizeof(code));
    FlushInstructionCache(GetCurrentProcess(), stub, sizeof(code));

    const uint8_t zeroInput[] = {0xC7, 0x44, 0x24, 0x10, 0x00, 0x00, 0x00, 0x00};
    uint8_t jump[] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    Relative(jump, 0x492CDB, uintptr_t(stub));
    bool ok = WriteMemory(0x492CDB, zeroInput, jump, sizeof(jump));

    // 0x492C73 cleared the tilt every frame for controllers
    const uint8_t clearTilt[] = {0x89, 0xBE, 0xCC, 0x08, 0x00, 0x00};
    const uint8_t nops[] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    ok &= WriteMemory(0x492C73, clearTilt, nops, sizeof(clearTilt));

    // 0x493112 skipped the up/down limits (400 and -800) unless the mouse was in use
    const uint8_t skipLimits[] = {0x75, 0x3C};
    ok &= WriteMemory(0x493112, skipLimits, nops, sizeof(skipLimits));
    return ok;
}
