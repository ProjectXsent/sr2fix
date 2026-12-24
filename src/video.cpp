#include <windows.h>
#include <cstdint>
#include "d3d8.hpp"
#include "video.h"
#include "settings.h"
#include "frame.h"

namespace {
struct Bink { uint32_t width, height, frames, frameNum; };   // start of BINK

template <class T> T& At(uintptr_t a) { return *reinterpret_cast<T*>(a); }
template <class F> F Fn(uintptr_t a) { return reinterpret_cast<F>(a); }
template <class F> F Import(uintptr_t iat) { return reinterpret_cast<F>(At<void*>(iat)); }

struct Vertex { float x, y, z, rhw; DWORD color; float u, v; };
}

int __cdecl PlayMovie(const char* name) {
    // binkw32 functions, taken from the game's import table
    const auto Open      = Import<Bink*(WINAPI*)(const char*, UINT)>(0x4E3264);
    const auto Close     = Import<void(WINAPI*)(Bink*)>(0x4E3258);
    const auto Wait      = Import<int(WINAPI*)(Bink*)>(0x4E3260);
    const auto DoFrame   = Import<int(WINAPI*)(Bink*)>(0x4E3270);
    const auto NextFrame = Import<void(WINAPI*)(Bink*)>(0x4E325C);
    const auto Copy      = Import<int(WINAPI*)(Bink*, void*, int, UINT, UINT, UINT, UINT)>(0x4E3254);
    const auto SoundSys  = Import<int(WINAPI*)(void*, UINT)>(0x4E3274);
    // game functions
    const auto SetClearColor = Fn<void(__cdecl*)(int, int, int)>(0x45CF00);
    const auto BinkFormat    = Fn<UINT(__cdecl*)(UINT)>(0x478E60);
    const auto PollSkip      = Fn<void(__cdecl*)()>(0x478FA0);
    const auto Skipped       = Fn<int(__cdecl*)()>(0x478AB0);

    At<int>(0x6BC508) = 0;   // skip flag
    if (g_extra.disableVideos) return 1;

    SoundSys(At<void*>(0x4E3268) /* BinkOpenDirectSound */, 0);
    char path[260];
    wsprintfA(path, "%s\\%s.dat", reinterpret_cast<const char*>(0x6BC408), name);
    Bink* bink = Open(path, 0);
    if (!bink) return 1;

    // letterbox the movie into the screen
    const int screenW = At<int>(0x6BC63C), screenH = At<int>(0x6BC640);
    const float sx = float(screenW) / bink->width, sy = float(screenH) / bink->height;
    const float scale = sx < sy ? sx : sy;
    const int w = int(bink->width * scale), h = int(bink->height * scale);
    const float x0 = float((screenW - w) / 2) - 0.5f, y0 = float((screenH - h) / 2) - 0.5f;
    const float x1 = x0 + w, y1 = y0 + h;
    const Vertex quad[4] = {
        {x0, y0, 0.5f, 1.f, 0xFFFFFFFF, 0.f, 0.f}, {x1, y0, 0.5f, 1.f, 0xFFFFFFFF, 1.f, 0.f},
        {x0, y1, 0.5f, 1.f, 0xFFFFFFFF, 0.f, 1.f}, {x1, y1, 0.5f, 1.f, 0xFFFFFFFF, 1.f, 1.f}};

    SetClearColor(0, 0, 0);
    IDirect3DDevice8* dev = At<IDirect3DDevice8*>(0x5B10D8);
    const UINT format = At<UINT>(0x5E22D8);

    DWORD oldMag = 0, oldMin = 0;
    dev->GetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(16), &oldMag);
    dev->GetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(17), &oldMin);

    IDirect3DTexture8* tex = nullptr;
    if (FAILED(dev->CreateTexture(bink->width, bink->height, 1, 0, static_cast<D3DFORMAT>(format),
                                  D3DPOOL_MANAGED, &tex))) {
        Close(bink);
        return 1;
    }
    const UINT surface = BinkFormat(format);

    auto state = [dev](int s, DWORD v) { dev->SetRenderState(static_cast<D3DRENDERSTATETYPE>(s), v); };
    auto stage = [dev](int s, DWORD v) { dev->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(s), v); };
    state(22, 1);    // CULLMODE = NONE
    state(7, 0);     // ZENABLE
    state(52, 0);    // STENCILENABLE
    state(136, 0);   // CLIPPING
    state(28, 0);    // FOGENABLE
    state(137, 0);   // LIGHTING
    dev->SetVertexShader(0x144);   // XYZRHW | DIFFUSE | TEX1
    dev->SetPixelShader(0);
    stage(1, 4);     // COLOROP = MODULATE
    stage(2, 2);     // COLORARG1 = TEXTURE
    stage(3, 0);     // COLORARG2 = DIFFUSE
    stage(4, 4);     // ALPHAOP = MODULATE
    dev->SetTexture(0, tex);

    while (PumpMessagesOnly()) {   // not the frame-limited game pump: Bink does the timing
        if (Wait(bink)) { Sleep(1); continue; }
        DoFrame(bink);
        D3DLOCKED_RECT lr{};
        if (SUCCEEDED(tex->LockRect(0, &lr, nullptr, 0))) {
            Copy(bink, lr.pBits, lr.Pitch, bink->height, 0, 0, surface | 0x80000000u);
            tex->UnlockRect(0);
        }
        dev->Clear(0, nullptr, 7, 0xFF000000, 1.0f, 0);
        dev->BeginScene();
        dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(Vertex));
        dev->EndScene();
        dev->Present(nullptr, nullptr, nullptr, nullptr);

        const bool last = bink->frameNum == bink->frames;
        if (!last) NextFrame(bink);
        PollSkip();
        if (Skipped() || last) break;
    }

    tex->Release();
    state(7, 1);
    state(28, 1);
    dev->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(16), oldMag);
    dev->SetTextureStageState(0, static_cast<D3DTEXTURESTAGESTATETYPE>(17), oldMin);
    Close(bink);
    At<int>(0x6BC510) = 0;
    return Skipped();
}
