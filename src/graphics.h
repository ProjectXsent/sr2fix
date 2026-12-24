#pragma once
#include <windows.h>
#include "d3d8.hpp"

// Replaces IDirect3D8::CreateDevice at three call sites: reuses the existing device with Reset().
HRESULT __stdcall CreateOrResetDevice(D3DDEVTYPE type, HWND window, DWORD flags,
                                      D3DPRESENT_PARAMETERS8* params, IDirect3DDevice8** out);
// Replaces the matrix scaling function at 0x47FBE0 with an aspect-correct one.
void __cdecl ScaleProjection(float* m);
