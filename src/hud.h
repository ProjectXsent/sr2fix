#pragma once
bool InstallHudHooks();
// The game's own menu cursor. Positions are fractions of the window's client area.
bool MenuOpen();   // a menu handled input within the last quarter second
void SetMenuCursor(float screenX, float screenY);
