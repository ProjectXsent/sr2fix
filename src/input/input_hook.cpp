#define DIRECTINPUT_VERSION 0x0700
#include <windows.h>
#include <dinput.h>
#include "input.h"
#include "../memory.h"

bool InstallInputHook() {
    const void* create = reinterpret_cast<const void*>(&DirectInputCreateEx);   // ours, not dinput.dll's
    return WriteMemory(0x4E3024, nullptr, &create, sizeof(create));
}
