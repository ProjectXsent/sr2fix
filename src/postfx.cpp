#include <windows.h>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include "postfx.h"
#include "smaa.h"

// Replaces the hardware gamma ramp (ignored in a window) with a shader pass:
// the ramp goes into a 256x1 lookup texture and GAMMA.CSO maps the picture through it.
namespace {
HINSTANCE g_module;
D3DGAMMARAMP g_ramp;
bool g_hasRamp = false, g_rampDirty = false;

IDirect3DPixelShader9* g_shader;
IDirect3DTexture9 *g_lut, *g_source;
IDirect3DStateBlock9* g_state;
IDirect3DSurface9* g_saved;     // copy of the untouched frame
bool g_failed = false;

template <class T> void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

bool RampChangesPicture() {
    if (!g_hasRamp) return false;
    for (int i = 0; i < 256; ++i)
        for (const WORD v : {g_ramp.red[i], g_ramp.green[i], g_ramp.blue[i]})
            if (std::abs(int(v) - i * 257) > 1) return true;
    return false;
}

bool Create(IDirect3DDevice9* d, const D3DSURFACE_DESC& back) {
    const HRSRC r = FindResourceA(g_module, "GAMMA.CSO", MAKEINTRESOURCEA(10) /* RT_RCDATA */);
    const auto* code = r ? static_cast<const DWORD*>(LockResource(LoadResource(g_module, r))) : nullptr;
    g_rampDirty = true;
    return code && SUCCEEDED(d->CreatePixelShader(code, &g_shader)) &&
           SUCCEEDED(d->CreateTexture(256, 1, 1, 0, D3DFMT_A32B32G32R32F, D3DPOOL_MANAGED, &g_lut, nullptr)) &&
           SUCCEEDED(d->CreateTexture(back.Width, back.Height, 1, D3DUSAGE_RENDERTARGET, back.Format,
                                      D3DPOOL_DEFAULT, &g_source, nullptr)) &&
           SUCCEEDED(d->CreateStateBlock(D3DSBT_ALL, &g_state));
}

void ReleaseGamma() {
    SafeRelease(g_shader);
    SafeRelease(g_lut);
    SafeRelease(g_source);
    SafeRelease(g_state);
}

void UploadRamp() {
    D3DLOCKED_RECT lock;
    if (FAILED(g_lut->LockRect(0, &lock, nullptr, 0))) return;
    float* texel = static_cast<float*>(lock.pBits);
    for (int i = 0; i < 256; ++i, texel += 4) {
        texel[0] = g_ramp.red[i] / 65535.0f;
        texel[1] = g_ramp.green[i] / 65535.0f;
        texel[2] = g_ramp.blue[i] / 65535.0f;
        texel[3] = 1.0f;
    }
    g_lut->UnlockRect(0);
    g_rampDirty = false;
}

void Draw(IDirect3DDevice9* d, IDirect3DSurface9* back, const D3DSURFACE_DESC& desc) {
    IDirect3DSurface9* source = nullptr;
    if (FAILED(g_source->GetSurfaceLevel(0, &source))) return;
    if (SUCCEEDED(d->StretchRect(back, nullptr, source, nullptr, D3DTEXF_NONE))) {
        d->SetRenderTarget(0, back);
        d->SetDepthStencilSurface(nullptr);
        if (SUCCEEDED(d->BeginScene())) {
            const struct { DWORD state, value; } states[] = {
                {D3DRS_ZENABLE, FALSE}, {D3DRS_ZWRITEENABLE, FALSE}, {D3DRS_STENCILENABLE, FALSE},
                {D3DRS_ALPHATESTENABLE, FALSE}, {D3DRS_ALPHABLENDENABLE, FALSE}, {D3DRS_FOGENABLE, FALSE},
                {D3DRS_SCISSORTESTENABLE, FALSE}, {D3DRS_SRGBWRITEENABLE, FALSE},
                {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_COLORWRITEENABLE, 0xF}};
            for (const auto& s : states) d->SetRenderState(static_cast<D3DRENDERSTATETYPE>(s.state), s.value);
            d->SetTexture(0, g_source);
            d->SetTexture(1, g_lut);
            for (DWORD i = 0; i < 2; ++i) {
                d->SetSamplerState(i, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
                d->SetSamplerState(i, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
                d->SetSamplerState(i, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
                d->SetSamplerState(i, D3DSAMP_MINFILTER, D3DTEXF_POINT);
                d->SetSamplerState(i, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
                d->SetSamplerState(i, D3DSAMP_SRGBTEXTURE, FALSE);
            }
            d->SetVertexShader(nullptr);
            d->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
            d->SetPixelShader(g_shader);
            const float w = desc.Width - 0.5f, h = desc.Height - 0.5f;
            const float quad[4][6] = {{-0.5f, -0.5f, 0.5f, 1, 0, 0}, {w, -0.5f, 0.5f, 1, 1, 0},
                                      {-0.5f, h, 0.5f, 1, 0, 1}, {w, h, 0.5f, 1, 1, 1}};
            d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
            d->EndScene();
        }
    }
    source->Release();
}

void ApplyGamma(IDirect3DDevice9* d, IDirect3DSurface9* back, const D3DSURFACE_DESC& desc) {
    if (g_failed || !RampChangesPicture()) return;
    if (!g_shader && !Create(d, desc)) {
        ReleaseGamma();
        g_failed = true;
        OutputDebugStringA("sr2fix: gamma pass could not be initialised\n");
        return;
    }
    if (g_rampDirty) UploadRamp();

    IDirect3DSurface9 *oldTarget = nullptr, *oldDepth = nullptr;
    d->GetRenderTarget(0, &oldTarget);
    d->GetDepthStencilSurface(&oldDepth);
    g_state->Capture();
    Draw(d, back, desc);
    if (oldTarget) d->SetRenderTarget(0, oldTarget);
    d->SetDepthStencilSurface(oldDepth);
    g_state->Apply();
    SafeRelease(oldTarget);
    SafeRelease(oldDepth);
}

// With D3DSWAPEFFECT_COPY (which the game's motion blur uses) the next frame is blended over
// what is left in the back buffer, so the effects must not stay in it.
bool KeepsFrame(IDirect3DDevice9* d) {
    IDirect3DSwapChain9* chain = nullptr;
    if (FAILED(d->GetSwapChain(0, &chain))) return false;
    D3DPRESENT_PARAMETERS params = {};
    const bool copy = SUCCEEDED(chain->GetPresentParameters(&params)) && params.SwapEffect == D3DSWAPEFFECT_COPY;
    chain->Release();
    return copy;
}
}

void GammaInit(HINSTANCE module) { g_module = module; }

bool GammaSetRamp(const D3DGAMMARAMP* ramp) {
    if (!g_module || !ramp) return false;
    g_ramp = *ramp;
    g_hasRamp = g_rampDirty = true;
    return true;
}

bool GammaGetRamp(D3DGAMMARAMP* ramp) {
    if (!g_hasRamp || !ramp) return false;
    *ramp = g_ramp;
    return true;
}

HRESULT PostFxPresent(IDirect3DDevice9* d, const RECT* src, const RECT* dst, HWND window) {
    IDirect3DSurface9* back = nullptr;
    if (!g_module || FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)))
        return d->Present(src, dst, window, nullptr);
    D3DSURFACE_DESC desc;
    back->GetDesc(&desc);

    bool restore = false;
    if (KeepsFrame(d)) {
        if (!g_saved)
            d->CreateRenderTarget(desc.Width, desc.Height, desc.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &g_saved, nullptr);
        restore = g_saved && SUCCEEDED(d->StretchRect(back, nullptr, g_saved, nullptr, D3DTEXF_NONE));
    }
    SmaaApply(d);
    ApplyGamma(d, back, desc);
    const HRESULT hr = d->Present(src, dst, window, nullptr);
    if (restore) d->StretchRect(g_saved, nullptr, back, nullptr, D3DTEXF_NONE);
    back->Release();
    return hr;
}

void PostFxRelease() {
    SmaaRelease();
    ReleaseGamma();
    SafeRelease(g_saved);
    g_failed = false;
}
