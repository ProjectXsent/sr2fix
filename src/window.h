#pragma once
#include "settings.h"
// Replaces the game's window creation (0x479170) and its SetCursorPos import.
bool InstallWindowHooks();
// Once per frame: take the pointer back for the camera when a menu closes.
void UpdateMouse();
// Restyle and resize the window after the display mode was changed from the menus.
void UpdateGameWindow(WindowMode mode, int width, int height);
