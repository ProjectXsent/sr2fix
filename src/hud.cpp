// The HUD is drawn as sprites in 0..1 screen coordinates, sized for a 4:3 picture.
// Narrow them on wider screens and keep them the same relative distance from the
// screen edge (or centre).
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include "hud.h"
#include "memory.h"

namespace {
// (x, y) is the centre of the sprite; the angle is only used by the rotating one.
using Sprite = void(__cdecl*)(float, float, float, float, int, int, int, int, int, int, float);

float* const kSpriteAspect = reinterpret_cast<float*>(0x4E3740);   // 4/3 in the exe

template <uintptr_t Original>
void __cdecl Widescreen(float x, float y, float w, float h, int depth, int texture,
                        int c0, int c1, int c2, int c3, float angle) {
    const int width = *reinterpret_cast<int*>(0x5B1588);
    const int height = *reinterpret_cast<int*>(0x5E230C);
    const float aspect = (width > 0 && height > 0) ? float(width) / float(height) : 4.0f / 3.0f;
    const float k = (4.0f / 3.0f) / aspect;

    const float anchor = x < 1.0f / 3 ? 0.0f : x > 2.0f / 3 ? 1.0f : 0.5f;
    const float saved = *kSpriteAspect;
    // The game multiplies heights by this value: h * k * aspect = h * 4/3, as at 4:3.
    // Scaling both sizes keeps rotated sprites from shearing.
    *kSpriteAspect = aspect;
    reinterpret_cast<Sprite>(Original)(anchor + (x - anchor) * k, y, w * k, h * k,
                                       depth, texture, c0, c1, c2, c3, angle);
    *kSpriteAspect = saved;
}

// Replaces 0x47F700, which stretches a picture over the whole screen (every caller passes
// 0,0,1,1). Fit it instead, with black bars.
struct Image { uint32_t unknown[4]; int32_t width, height; };

void __cdecl DrawFittedPicture(Image* image, float, float, float, float, float depth, int r, int g, int b) {
    reinterpret_cast<void(__cdecl*)(int, int, int)>(0x45CF00)(0, 0, 0);   // clear colour for the bars
    const float screenW = float(*reinterpret_cast<int*>(0x6BC63C));
    const float screenH = float(*reinterpret_cast<int*>(0x6BC640));
    float w = 1.0f, h = 1.0f;
    if (image->width > 0 && image->height > 0 && screenW > 0 && screenH > 0) {
        const float sx = screenW / image->width, sy = screenH / image->height;
        const float scale = sx < sy ? sx : sy;
        w = image->width * scale / screenW;
        h = image->height * scale / screenH;
    }
    const auto draw = reinterpret_cast<void(__cdecl*)(Image*, float, float, float, float, float,
                                                      int, int, int, int)>(0x47F740);
    draw(image, (1.0f - w) / 2, (1.0f - h) / 2, w, h, depth, r, g, b, -1);
}

bool HookPictures() {
    const uint8_t expected[5] = {0x8B, 0x44, 0x24, 0x24, 0x8B};
    uint8_t jump[5] = {0xE9};
    const int32_t rel = int32_t(uintptr_t(&DrawFittedPicture) - (0x47F700 + 5));
    std::memcpy(jump + 1, &rel, 4);
    return WriteMemory(0x47F700, expected, jump, sizeof(jump));
}

constexpr uintptr_t kRotated = 0x4AD490, kUpright = 0x4AD320;

// Menus, text and the health spiral. Added for 16:9.
float NarrowFactor() {
    const int width = *reinterpret_cast<int*>(0x5B1588);
    const int height = *reinterpret_cast<int*>(0x5E230C);
    if (width <= 0 || height <= 0) return 1.0f;
    const float k = (4.0f / 3.0f) * height / width;
    return k < 1.0f ? k : 1.0f;
}

// 0x451780 draws "count" quads of 32-byte vertices; x is the first float, -1..1 across the screen.
struct QuadVertex { float x; uint32_t rest[7]; };

// Fades and menu dimming layers cover the whole screen and must keep doing so.
bool SpansScreen(const QuadVertex* quad) {
    float left = quad[0].x, right = quad[0].x;
    for (int i = 1; i < 4; ++i) {
        if (quad[i].x < left) left = quad[i].x;
        if (quad[i].x > right) right = quad[i].x;
    }
    return left <= -0.99f && right >= 0.99f;
}

template <int Anchor>   // 0 = centre, 1 = right edge
void __cdecl NarrowQuads(int flags, int mode, const QuadVertex* vertices, int count) {
    static QuadVertex copy[4 * 256];   // the render thread is the only caller
    const float k = NarrowFactor();
    if (vertices && count > 0 && count <= 256 && k < 1.0f) {
        std::memcpy(copy, vertices, size_t(count) * 4 * sizeof(QuadVertex));
        for (int q = 0; q < count; ++q) {
            QuadVertex* quad = copy + q * 4;
            if (SpansScreen(quad)) continue;
            for (int i = 0; i < 4; ++i) quad[i].x = Anchor + (quad[i].x - Anchor) * k;
        }
        vertices = copy;
    }
    reinterpret_cast<void(__cdecl*)(int, int, const QuadVertex*, int)>(0x451780)(flags, mode, vertices, count);
}

// Menu pictures (logo, box). x and w are 0..1; full-screen backgrounds are left alone.
void __cdecl CentredPicture(Image* image, float x, float y, float w, float h, float depth,
                            int r, int g, int b, int a) {
    if (w < 0.99f) {
        const float k = NarrowFactor();
        x = 0.5f + (x - 0.5f) * k;
        w *= k;
    }
    reinterpret_cast<void(__cdecl*)(Image*, float, float, float, float, float, int, int, int, int)>(0x47F740)(
        image, x, y, w, h, depth, r, g, b, a);
}

// Menu arrows and icons: the same sprite routine as the HUD, but kept relative to the centre.
void __cdecl CentredSprite(float x, float y, float w, float h, int depth, int texture,
                           int c0, int c1, int c2, int c3, float angle) {
    const float k = w < 0.99f ? NarrowFactor() : 1.0f;   // full-width sprites stay full width
    const float saved = *kSpriteAspect;
    if (k < 1.0f) *kSpriteAspect = (4.0f / 3.0f) / k;
    reinterpret_cast<Sprite>(0x4AD320)(0.5f + (x - 0.5f) * k, y, w * k, h * k,
                                       depth, texture, c0, c1, c2, c3, angle);
    *kSpriteAspect = saved;
}

// The menu cursor lives in the 4:3 layout the menus are written for (so hit tests keep
// working) and is narrowed with them when drawn. To reach the whole screen its x has to run
// past 0..1.
float& CursorX() { return *reinterpret_cast<float*>(0x56E6CC); }
float& CursorY() { return *reinterpret_cast<float*>(0x56E6D0); }

void PlaceCursor(float x, float y) {   // x in the layout
    const float k = NarrowFactor();
    const float left = 0.5f - 0.5f / k, right = 0.5f + 0.48f / k;   // 0..0.98 of the screen
    CursorX() = x < left ? left : x > right ? right : x;
    CursorY() = y < 0.0f ? 0.0f : y > 0.98f ? 0.98f : y;
}

// Replaces 0x47D240 (relative mouse movement), which stopped at the 4:3 edges.
void __cdecl MoveCursor(float dx, float dy) {
    *reinterpret_cast<int*>(0x6BC714) = 1;
    PlaceCursor(CursorX() + dx / NarrowFactor(), CursorY() + dy);
}

DWORD g_menuTick = 0;

// The menu update's call to read the cursor: note that a menu is open.
int __cdecl ReadMenuCursor(float* x, float* y) {
    g_menuTick = GetTickCount();
    return reinterpret_cast<int(__cdecl*)(float*, float*)>(0x47D210)(x, y);
}

bool Redirect(uintptr_t site, uintptr_t original, const void* replacement) {
    uint8_t expected[5] = {0xE8}, patch[5] = {0xE8};
    int32_t rel = int32_t(original - (site + 5));
    std::memcpy(expected + 1, &rel, 4);
    rel = int32_t(uintptr_t(replacement) - (site + 5));
    std::memcpy(patch + 1, &rel, 4);
    return WriteMemory(site, expected, patch, sizeof(patch));
}
}

bool InstallHudHooks() {
    DWORD old = 0;
    if (!VirtualProtect(kSpriteAspect, sizeof(float), PAGE_READWRITE, &old)) return false;

    const auto rotated = reinterpret_cast<const void*>(&Widescreen<kRotated>);
    const auto upright = reinterpret_cast<const void*>(&Widescreen<kUpright>);
    bool ok = Redirect(0x4B27DD, kRotated, rotated);   // compass
    ok &= Redirect(0x4B2807, kUpright, upright);       // compass marker
    ok &= Redirect(0x4B2895, kUpright, upright);       // bottom-left element icon
    ok &= Redirect(0x4C4EA6, kRotated, rotated);       // rotating sprite, bottom right
    ok &= HookPictures();

    const auto centred = reinterpret_cast<const void*>(&NarrowQuads<0>);
    const auto right = reinterpret_cast<const void*>(&NarrowQuads<1>);
    for (uintptr_t site : {0x47F1E6u,                                   // text
                           0x48122Au, 0x48127Au, 0x4812D0u, 0x481326u,  // menu box corners
                           0x481DE6u,
                           0x482C75u, 0x482D21u, 0x482DD5u, 0x482E8Eu, 0x482F4Fu,   // menu frame
                           0x483021u, 0x4830DEu, 0x4831A0u, 0x48323Eu,
                           0x4B0716u, 0x4B078Du, 0x4B0804u, 0x4B08D3u})
        ok &= Redirect(site, 0x451780, centred);
    ok &= Redirect(0x4C4DD3, 0x451780, right);   // health spiral
    ok &= Redirect(0x4C5270, 0x451780, right);
    for (uintptr_t site : {0x4813EFu, 0x481933u, 0x481966u, 0x48199Cu, 0x4819F4u, 0x481A7Cu,
                           0x482699u, 0x48252Au, 0x4B069Fu, 0x496BC6u})
        ok &= Redirect(site, 0x47F740, reinterpret_cast<const void*>(&CentredPicture));
    for (uintptr_t site : {0x48111Du, 0x4A1F3Eu, 0x4A1F73u})
        ok &= Redirect(site, 0x4AD320, reinterpret_cast<const void*>(&CentredSprite));
    ok &= Redirect(0x4826CD, 0x47D210, reinterpret_cast<const void*>(&ReadMenuCursor));
    const uint8_t expected[5] = {0xD9, 0x05, 0xCC, 0xE6, 0x56};
    uint8_t jump[5] = {0xE9};
    const int32_t rel = int32_t(uintptr_t(&MoveCursor) - (0x47D240 + 5));
    std::memcpy(jump + 1, &rel, 4);
    ok &= WriteMemory(0x47D240, expected, jump, sizeof(jump));
    return ok;
}

bool MenuOpen() { return g_menuTick != 0 && GetTickCount() - g_menuTick < 250; }

void SetMenuCursor(float screenX, float screenY) {
    *reinterpret_cast<int*>(0x6BC714) = 1;
    PlaceCursor(0.5f + (screenX - 0.5f) / NarrowFactor(), screenY);
}
