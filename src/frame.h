#pragma once
// Replaces the game's per-frame message pump at 0x479430 and adds the frame limiter.
// Returns 1 when WM_QUIT arrives, otherwise 0.
int __cdecl PumpAndLimit();
// Window messages only, no frame limit. Returns false once the game should quit.
bool PumpMessagesOnly();
