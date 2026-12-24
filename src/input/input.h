#pragma once
#include <windows.h>

void DInputSdlInit(HINSTANCE module);   // from dinput_sdl3.cpp
void DInputSdlStartPad();               // starts the SDL3 worker once
// Points the game's DirectInputCreateEx import at the SDL3 implementation.
bool InstallInputHook();
