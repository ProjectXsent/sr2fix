#pragma once
// Smaller Soul Fixer ports: thread affinity, language search, antialiasing toggle,
// and arrow keys that run at once, with a walk toggle.
bool InstallExtraHooks();
void UpdateWalkToggle(bool focused);   // call once per input update
