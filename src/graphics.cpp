#include "graphics.h"
#include "settings.h"
#include "window.h"
#include "game.h"

HRESULT __stdcall CreateOrResetDevice(D3DDEVTYPE type, HWND window, DWORD flags,
                                      D3DPRESENT_PARAMETERS8* params, IDirect3DDevice8** out) {
    IDirect3D8* d3d = *reinterpret_cast<IDirect3D8**>(0x5E22D4);
    const UINT adapter = *reinterpret_cast<UINT*>(0x5B0068);

    // SMAA replaces multisampling
    params->MultiSampleType = D3DMULTISAMPLE_NONE;
    params->Windowed = g_extra.windowed != 0;
    if (params->Windowed) {
        // rules for windowed Direct3D 8: desktop format, default refresh rate and interval
        D3DDISPLAYMODE desktop;
        if (SUCCEEDED(d3d->GetAdapterDisplayMode(adapter, &desktop))) params->BackBufferFormat = desktop.Format;
        params->FullScreen_RefreshRateInHz = 0;
        params->FullScreen_PresentationInterval = 0;
    }

    // The game's motion blur draws the scene into a 1024x1024 (or 512) texture first.
    // Make it the size of the screen.
    if (Cfg(cfg::MotionBlur) && *reinterpret_cast<int*>(0x6B4F98) == 0) {
        *reinterpret_cast<UINT*>(0x64429C) = params->BackBufferWidth;
        *reinterpret_cast<UINT*>(0x5B1544) = params->BackBufferHeight;
    }
    // motion blur needs D3DSWAPEFFECT_COPY, which allows only one back buffer
    if (params->SwapEffect == D3DSWAPEFFECT_COPY) params->BackBufferCount = 1;

    IDirect3DDevice8* device = *reinterpret_cast<IDirect3DDevice8**>(0x5B10D8);
    if (device) {
        const HRESULT hr = device->Reset(params);
        if (SUCCEEDED(hr))
            UpdateGameWindow(CurrentWindowMode(), int(params->BackBufferWidth), int(params->BackBufferHeight));
        return hr;
    }

    // The game's own startup checks run before this point and it saves the settings after it,
    // so put back what was chosen in the dialog.
    if (g_msaaChoice >= 0) Cfg(cfg::Msaa) = uint32_t(g_msaaChoice);
    g_msaaChoice = -1;   // only at startup: later changes come from the options menu

    return d3d->CreateDevice(adapter, type, window, flags, params, out);
}

void __cdecl ScaleProjection(float* m) {
    const int width = *reinterpret_cast<int*>(0x5B1588);
    const int height = *reinterpret_cast<int*>(0x5E230C);
    const float aspect = (width > 0 && height > 0) ? float(width) / float(height) : 4.0f / 3.0f;

    // aspect constant in the game's read-only data
    float* gameAspect = reinterpret_cast<float*>(0x4E3980);
    if (*gameAspect != aspect) {
        DWORD old = 0;
        if (VirtualProtect(gameAspect, sizeof(float), PAGE_READWRITE, &old)) {
            *gameAspect = aspect;
            VirtualProtect(gameAspect, sizeof(float), old, &old);
        }
    }

    // 1.6 at 4:3 (the game's own factor), 1.2 at 16:9. Vertical scale is 1.
    const float scaleX = (2048.0f / 3.0f) / aspect / 320.0f;
    m[0] *= scaleX;
    m[4] *= scaleX;
    m[8] *= scaleX;
}
