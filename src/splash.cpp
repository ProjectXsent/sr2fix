#include <windows.h>
#include "splash.h"
#include "settings.h"

namespace {
template <class F> F Fn(uintptr_t a) { return reinterpret_cast<F>(a); }
struct Image { uint32_t unknown[4]; uint32_t width, height; };

double Seconds() {
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) / double(f.QuadPart);
}

bool ButtonPressed() {
    const auto PadState = Fn<int(__cdecl*)(int, int)>(0x48C480);
    const auto OtherInput = Fn<int(__cdecl*)(int)>(0x47D300);
    return ((*reinterpret_cast<uint32_t*>(0x735E58) | *reinterpret_cast<uint32_t*>(0x735DE8)) & 0x10) ||
           (PadState(0, 0x439) & 0x10) || (PadState(0, 0x401) & 0x10) || OtherInput(0);
}
}

void __cdecl ShowSplash(const SplashEntry* entry, int) {
    static_assert(sizeof(SplashEntry) == 0x40, "layout");
    if (g_extra.skipIntro && (lstrcmpiA(entry->name, "eidos") == 0 || lstrcmpiA(entry->name, "crylogo") == 0)) return;

    const auto SetView   = Fn<void(__cdecl*)(int, int, int, int, int)>(0x45B1D0);
    const auto SetColor  = Fn<void(__cdecl*)(int, int, int)>(0x45B1C0);
    const auto SetClear  = Fn<void(__cdecl*)(int, int, int)>(0x45CF00);
    const auto Begin     = Fn<void(__cdecl*)()>(0x45B200);
    const auto Flush     = Fn<void(__cdecl*)()>(0x4A0B70);
    const auto End       = Fn<void(__cdecl*)()>(0x45B210);
    const auto Pump      = Fn<int(__cdecl*)()>(0x44FD80);
    const auto Update    = Fn<void(__cdecl*)(void*)>(0x479020);
    const auto Load      = Fn<Image*(__cdecl*)(const SplashEntry*)>(0x47F680);
    const auto Free      = Fn<void(__cdecl*)(Image*)>(0x47F620);
    const auto Draw      = Fn<void(__cdecl*)(Image*, float, float, float, float, float, int, int, int, int)>(0x47F740);

    *reinterpret_cast<uint32_t*>(0x702DF4) &= ~1u;
    SetView(0, 0, 0, 0x10000, 0x10000);
    SetColor(0, 0, 0);
    Begin();
    Flush();
    End();
    Pump();
    Image* image = Load(entry);

    // Time is measured over the whole loop, including the frame limiter's wait.
    // The original only timed the drawing, which made the logos crawl once frames were limited.
    float alpha = 0.0f, held = 0.0f;
    bool leaving = false;
    double last = Seconds();
    while (Pump()) {
        const double now = Seconds();
        float ticks = float((now - last) * 30.0);
        if (ticks > 2.0f) ticks = 2.0f;   // don't jump after a stall
        last = now;
        held += ticks * 2.0f;             // the original counts hold time at twice the fade rate
        Update(reinterpret_cast<void*>(0x702C80));

        if (!leaving) {
            if (held >= entry->minTicks && ButtonPressed()) leaving = true;
            if (entry->holdTicks && held >= entry->holdTicks) leaving = true;
        }
        if (leaving) {
            alpha -= ticks * entry->fadeOutPerTick;
            if (alpha <= 0.0f) break;
        } else {
            alpha += ticks * entry->fadeInPerTick;
            if (alpha > 255.0f) alpha = 255.0f;
        }

        // fit the picture to the screen without stretching it
        const float screenW = float(*reinterpret_cast<int*>(0x6BC63C));
        const float screenH = float(*reinterpret_cast<int*>(0x6BC640));
        const float sx = screenW / image->width, sy = screenH / image->height;
        const float scale = sx < sy ? sx : sy;
        const float w = image->width * scale / screenW, h = image->height * scale / screenH;
        const int a = int(alpha);

        SetClear(0, 0, 0);
        Begin();
        Draw(image, (1.0f - w) / 2, (1.0f - h) / 2, w, h, 17.0f, a, a, a, -1);
        Flush();
        End();
    }

    Begin();
    Flush();
    End();
    Free(image);
}
