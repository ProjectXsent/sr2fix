#pragma once
#include <windows.h>
#include <cstdint>
#include <cstring>

// Writes "size" bytes if the current bytes equal "expected" (nullptr = no check).
inline bool WriteMemory(uintptr_t address, const void* expected, const void* data, size_t size) {
    void* target = reinterpret_cast<void*>(address);
    if (expected && std::memcmp(target, expected, size) != 0) return false;
    DWORD old = 0;
    if (!VirtualProtect(target, size, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(target, data, size);
    VirtualProtect(target, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), target, size);
    return true;
}
