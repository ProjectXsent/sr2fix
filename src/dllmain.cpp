#include <windows.h>
#include "patches.h"
#include "smaa.h"
#include "postfx.h"
#include "input/input.h"
#include "dialog.h"

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        SetDialogModule(instance);
        if (IsSupportedGame()) {
            SmaaInit(instance);
            GammaInit(instance);
            DInputSdlInit(instance);
            InstallHooks();
        }
    }
    return TRUE;
}
