#include "culling.h"
#include "memory.h"

namespace {
using BuildFrustum = void(__cdecl*)(float*);
BuildFrustum g_original;

void __cdecl WideFrustum(float* view) {
    const int width = *reinterpret_cast<int*>(0x5B1588);
    const int height = *reinterpret_cast<int*>(0x5E230C);
    const float k = (width > 0 && height > 0) ? 0.75f * width / height : 1.0f;   // 1.0 at 4:3
    const float centre = *reinterpret_cast<const float*>(0x4E3474);

    float& left = view[0x2A0 / 4];
    float& right = view[0x2A4 / 4];
    const float savedLeft = left, savedRight = right;
    left = centre + (savedLeft - centre) * k;
    right = centre + (savedRight - centre) * k;
    g_original(view);
    left = savedLeft;
    right = savedRight;
}
}

bool InstallCullingHook() {
    const uint8_t prologue[8] = {0x83, 0xEC, 0x20, 0x56, 0x8B, 0x74, 0x24, 0x28};
    if (std::memcmp(reinterpret_cast<void*>(0x48CE70), prologue, sizeof(prologue)) != 0) return false;

    // trampoline: the 8 overwritten bytes, then jmp 0x48CE78
    auto* t = static_cast<uint8_t*>(VirtualAlloc(nullptr, 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!t) return false;
    std::memcpy(t, prologue, 8);
    t[8] = 0xE9;
    int32_t rel = int32_t(0x48CE78 - uintptr_t(t + 13));
    std::memcpy(t + 9, &rel, 4);
    g_original = reinterpret_cast<BuildFrustum>(t);

    // the exe applies this factor to the vertical planes; neutralise it
    const float one = 1.0f;
    if (!WriteMemory(0x4E3898, nullptr, &one, sizeof(one))) return false;

    uint8_t jump[5] = {0xE9};
    rel = int32_t(uintptr_t(&WideFrustum) - (0x48CE70 + 5));
    std::memcpy(jump + 1, &rel, 4);
    return WriteMemory(0x48CE70, prologue, jump, sizeof(jump));
}
