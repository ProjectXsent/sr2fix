#pragma once
#include <d3d9.h>

void SmaaInit(HINSTANCE module);              // call only for the supported game
void SmaaApply(IDirect3DDevice9* device);     // anti-aliases the back buffer, if enabled
void SmaaRelease();                           // must run before IDirect3DDevice9::Reset
