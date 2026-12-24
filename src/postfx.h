#pragma once
#include <d3d9.h>

// Everything done to the finished picture: SMAA, then the game's gamma setting.
void GammaInit(HINSTANCE module);                        // call only for the supported game
bool GammaSetRamp(const D3DGAMMARAMP* ramp);             // false: not handled, pass it to Direct3D
bool GammaGetRamp(D3DGAMMARAMP* ramp);
HRESULT PostFxPresent(IDirect3DDevice9* device, const RECT* src, const RECT* dst, HWND window);
void PostFxRelease();                                    // must run before IDirect3DDevice9::Reset
