#include <windows.h>
#include <cstdint>
#include <cstring>
#include "smaa.h"
#include "../res/resource.h"

namespace {
HINSTANCE g_module;

struct Resources {
    UINT width, height;
    IDirect3DVertexShader9* vs[3];
    IDirect3DPixelShader9* ps[3];
    IDirect3DVertexDeclaration9* declaration;
    IDirect3DTexture9 *color, *edges, *blend, *area, *search;
    IDirect3DSurface9* stencil;
    IDirect3DStateBlock9* state;
    bool ready, failed;
} g;

template <class T> void SafeRelease(T*& p) { if (p) { p->Release(); p = nullptr; } }

const void* LoadData(const char* name, DWORD* size = nullptr) {
    const HRSRC r = FindResourceA(g_module, name, MAKEINTRESOURCEA(10) /* RT_RCDATA */);
    if (!r) return nullptr;
    if (size) *size = SizeofResource(g_module, r);
    return LockResource(LoadResource(g_module, r));
}

bool LookupTexture(IDirect3DDevice9* d, const char* name, UINT w, UINT h, D3DFORMAT format, UINT bytesPerTexel,
                   IDirect3DTexture9** out) {
    DWORD size = 0;
    const auto* data = static_cast<const uint8_t*>(LoadData(name, &size));
    if (!data || size != w * h * bytesPerTexel) return false;
    IDirect3DTexture9 *staging = nullptr;
    D3DLOCKED_RECT lock;
    if (FAILED(d->CreateTexture(w, h, 1, 0, format, D3DPOOL_SYSTEMMEM, &staging, nullptr))) return false;
    bool ok = SUCCEEDED(staging->LockRect(0, &lock, nullptr, 0));
    if (ok) {
        for (UINT y = 0; y < h; ++y)
            std::memcpy(static_cast<uint8_t*>(lock.pBits) + y * lock.Pitch, data + y * w * bytesPerTexel, w * bytesPerTexel);
        staging->UnlockRect(0);
        ok = SUCCEEDED(d->CreateTexture(w, h, 1, 0, format, D3DPOOL_DEFAULT, out, nullptr)) &&
             SUCCEEDED(d->UpdateTexture(staging, *out));
    }
    staging->Release();
    return ok;
}

bool Create(IDirect3DDevice9* d, const D3DSURFACE_DESC& back) {
    g.width = back.Width;
    g.height = back.Height;
    const char* names[3][2] = {{"EDGE.VSO", "EDGE.PSO"}, {"WEIGHTS.VSO", "WEIGHTS.PSO"}, {"NEIGH.VSO", "NEIGH.PSO"}};
    for (int i = 0; i < 3; ++i) {
        const void* vs = LoadData(names[i][0]);
        const void* ps = LoadData(names[i][1]);
        if (!vs || !ps || FAILED(d->CreateVertexShader(static_cast<const DWORD*>(vs), &g.vs[i])) ||
            FAILED(d->CreatePixelShader(static_cast<const DWORD*>(ps), &g.ps[i])))
            return false;
    }
    const D3DVERTEXELEMENT9 elements[] = {
        {0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0},
        {0, 12, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0},
        D3DDECL_END()};
    auto target = [&](D3DFORMAT format, IDirect3DTexture9** out) {
        return SUCCEEDED(d->CreateTexture(g.width, g.height, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT, out, nullptr));
    };
    return SUCCEEDED(d->CreateVertexDeclaration(elements, &g.declaration)) &&
           target(back.Format, &g.color) && target(D3DFMT_A8R8G8B8, &g.edges) && target(D3DFMT_A8R8G8B8, &g.blend) &&
           SUCCEEDED(d->CreateDepthStencilSurface(g.width, g.height, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, TRUE,
                                                  &g.stencil, nullptr)) &&
           LookupTexture(d, "AREA.BIN", 160, 560, D3DFMT_A8L8, 2, &g.area) &&
           LookupTexture(d, "SEARCH.BIN", 64, 16, D3DFMT_L8, 1, &g.search) &&
           SUCCEEDED(d->CreateStateBlock(D3DSBT_ALL, &g.state));
}

void Sampler(IDirect3DDevice9* d, DWORD s, IDirect3DTexture9* texture, DWORD filter, BOOL srgb) {
    d->SetTexture(s, texture);
    d->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    d->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    d->SetSamplerState(s, D3DSAMP_MAGFILTER, filter);
    d->SetSamplerState(s, D3DSAMP_MINFILTER, filter);
    d->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    d->SetSamplerState(s, D3DSAMP_SRGBTEXTURE, srgb);
}

void Draw(IDirect3DDevice9* d, int pass) {
    const float px = 1.0f / g.width, py = 1.0f / g.height;   // half-pixel offset of Direct3D 9
    const float quad[4][5] = {{-1 - px, 1 + py, 0.5f, 0, 0}, {1 - px, 1 + py, 0.5f, 1, 0},
                              {-1 - px, -1 + py, 0.5f, 0, 1}, {1 - px, -1 + py, 0.5f, 1, 1}};
    d->SetVertexShader(g.vs[pass]);
    d->SetPixelShader(g.ps[pass]);
    d->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
}

void Render(IDirect3DDevice9* d, IDirect3DSurface9* back) {
    IDirect3DSurface9 *color = nullptr, *edges = nullptr, *blend = nullptr;
    g.color->GetSurfaceLevel(0, &color);
    g.edges->GetSurfaceLevel(0, &edges);
    g.blend->GetSurfaceLevel(0, &blend);

    if (color && edges && blend && SUCCEEDED(d->StretchRect(back, nullptr, color, nullptr, D3DTEXF_NONE)) &&
        SUCCEEDED(d->BeginScene())) {
        const float metrics[4] = {1.0f / g.width, 1.0f / g.height, float(g.width), float(g.height)};
        d->SetVertexShaderConstantF(0, metrics, 1);
        d->SetPixelShaderConstantF(0, metrics, 1);
        d->SetVertexDeclaration(g.declaration);
        d->SetRenderState(D3DRS_ZENABLE, FALSE);
        d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
        d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        d->SetRenderState(D3DRS_FOGENABLE, FALSE);
        d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
        d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);

        // 1: edge detection, marking edge pixels in the stencil buffer
        d->SetRenderTarget(0, edges);
        d->SetDepthStencilSurface(g.stencil);
        d->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_STENCIL, 0, 1.0f, 0);
        d->SetRenderState(D3DRS_STENCILENABLE, TRUE);
        d->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_ALWAYS);
        d->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_REPLACE);
        d->SetRenderState(D3DRS_STENCILREF, 1);
        d->SetRenderState(D3DRS_STENCILMASK, 0xFFFFFFFF);
        d->SetRenderState(D3DRS_STENCILWRITEMASK, 0xFFFFFFFF);
        Sampler(d, 0, g.color, D3DTEXF_LINEAR, FALSE);
        Draw(d, 0);

        // 2: blending weights, only where edges were found
        d->SetRenderTarget(0, blend);
        d->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
        d->SetRenderState(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
        d->SetRenderState(D3DRS_STENCILFUNC, D3DCMP_EQUAL);
        Sampler(d, 0, g.edges, D3DTEXF_LINEAR, FALSE);
        Sampler(d, 1, g.area, D3DTEXF_LINEAR, FALSE);
        Sampler(d, 2, g.search, D3DTEXF_POINT, FALSE);
        Draw(d, 1);

        // 3: blend the picture back into the back buffer
        d->SetRenderTarget(0, back);
        d->SetRenderState(D3DRS_STENCILENABLE, FALSE);
        d->SetRenderState(D3DRS_SRGBWRITEENABLE, TRUE);
        Sampler(d, 0, g.color, D3DTEXF_LINEAR, TRUE);
        Sampler(d, 1, g.blend, D3DTEXF_LINEAR, FALSE);
        Draw(d, 2);
        d->EndScene();
    }
    SafeRelease(color);
    SafeRelease(edges);
    SafeRelease(blend);
}
}

void SmaaInit(HINSTANCE module) { g_module = module; }

void SmaaRelease() {
    for (int i = 0; i < 3; ++i) { SafeRelease(g.vs[i]); SafeRelease(g.ps[i]); }
    SafeRelease(g.declaration);
    SafeRelease(g.color);
    SafeRelease(g.edges);
    SafeRelease(g.blend);
    SafeRelease(g.area);
    SafeRelease(g.search);
    SafeRelease(g.stencil);
    SafeRelease(g.state);
    g.ready = g.failed = false;
}

void SmaaApply(IDirect3DDevice9* d) {
    // the game's "antialiasing" setting
    if (!g_module || *reinterpret_cast<const int*>(0x6BC630 + 0x2C) == 0 || g.failed) return;

    IDirect3DSurface9* back = nullptr;
    if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return;
    D3DSURFACE_DESC desc;
    back->GetDesc(&desc);

    if (!g.ready) {
        g.ready = Create(d, desc);
        if (!g.ready) {
            SmaaRelease();
            g.failed = true;
            OutputDebugStringA("sr2fix: SMAA could not be initialised\n");
        }
    }
    if (g.ready) {
        IDirect3DSurface9 *oldTarget = nullptr, *oldDepth = nullptr;
        d->GetRenderTarget(0, &oldTarget);
        d->GetDepthStencilSurface(&oldDepth);
        g.state->Capture();
        Render(d, back);
        if (oldTarget) d->SetRenderTarget(0, oldTarget);
        d->SetDepthStencilSurface(oldDepth);
        g.state->Apply();
        SafeRelease(oldTarget);
        SafeRelease(oldDepth);
    }
    back->Release();
}
