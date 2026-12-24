#pragma once
// Replaces the game's movie player at 0x478AC0 (cdecl). Returns 1 if skipped, disabled or missing.
int __cdecl PlayMovie(const char* name);
