#pragma once
#include <cstdint>

// Entry of the game's startup sequence table at 0x576260.
struct SplashEntry {
    char name[0x30];
    int16_t holdTicks;       // 0 = wait for a button
    int16_t minTicks;        // earliest a button can dismiss it
    int16_t isImage;
    int16_t next;
    float fadeInPerTick;     // alpha steps (0..255) per 1/30 s
    float fadeOutPerTick;
};

// Replaces the still-image logo screen at 0x4B89B0.
void __cdecl ShowSplash(const SplashEntry* entry, int next);
