#pragma once
bool IsSupportedGame();   // true for the unpacked sr2.exe that Soul Fixer accepts
bool InstallHooks();      // installs the rewritten hooks; false if the game bytes differ
