#pragma once
#include <windows.h>
// Same signature as DialogBoxParamA, which it replaces. Returns 1 for OK, 0 for Exit.
INT_PTR WINAPI ShowSetupDialog(HINSTANCE, LPCSTR, HWND, DLGPROC, LPARAM);
void SetDialogModule(HINSTANCE module);
