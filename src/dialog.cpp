#include <algorithm>
#include <initializer_list>
#include <vector>
#include "dialog.h"
#include "game.h"
#include "settings.h"
#include "../res/resource.h"

namespace {
HINSTANCE g_module;
std::vector<DisplayMode> g_modes;   // order matches the resolution combo

LRESULT Send(HWND dlg, int id, UINT msg, WPARAM w = 0, LPARAM l = 0) { return SendDlgItemMessageA(dlg, id, msg, w, l); }
void Add(HWND dlg, int id, const char* text) { Send(dlg, id, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text)); }
void Check(HWND dlg, int id, bool on) { CheckDlgButton(dlg, id, on ? BST_CHECKED : BST_UNCHECKED); }
DWORD Checked(HWND dlg, int id) { return IsDlgButtonChecked(dlg, id) == BST_CHECKED; }

void UpdateMsaa(HWND dlg) {
    const LRESULT sel = Send(dlg, IDC_RESOLUTION, CB_GETCURSEL);
    const bool allowed = sel >= 0 && size_t(sel) < g_modes.size() && g_modes[sel].bits > 16;
    EnableWindow(GetDlgItem(dlg, IDC_MSAA), allowed);
    if (!allowed) Check(dlg, IDC_MSAA, false);
}

void FillModes(HWND dlg, int adapter) {
    g_modes.clear();
    Send(dlg, IDC_RESOLUTION, CB_RESETCONTENT);
    if (adapter < 0 || adapter >= AdapterCount()) return;
    g_modes.assign(Modes(adapter), Modes(adapter) + ModeCount(adapter));
    // 32-bit modes first, as in the original
    std::stable_partition(g_modes.begin(), g_modes.end(), [](const DisplayMode& m) { return m.bits == 32; });
    int current = 0;
    for (size_t i = 0; i < g_modes.size(); ++i) {
        const DisplayMode& m = g_modes[i];
        char text[64];
        wsprintfA(text, "%ux%u (%u bits)", m.width, m.height, m.bits);
        Add(dlg, IDC_RESOLUTION, text);
        if (m.width == Cfg(cfg::Width) && m.height == Cfg(cfg::Height) && m.format == Cfg(cfg::Format)) current = int(i);
    }
    Send(dlg, IDC_RESOLUTION, CB_SETCURSEL, current);
}

void Populate(HWND dlg) {
    FillModes(dlg, int(Cfg(cfg::AdapterIndex)));
    Send(dlg, IDC_FRAMERATE, CB_SETCURSEL, g_extra.framerate);
    Send(dlg, IDC_FILTERING, CB_SETCURSEL, Cfg(cfg::Filtering));
    Send(dlg, IDC_ADAPTER, CB_SETCURSEL, Cfg(cfg::AdapterIndex));
    Check(dlg, IDC_VSYNC, Cfg(cfg::VSync) != 0);
    Check(dlg, IDC_MOTIONBLUR, Cfg(cfg::MotionBlur) != 0);
    Check(dlg, IDC_LOWTEXTURES, Cfg(cfg::LowTextures) != 0);
    Check(dlg, IDC_MSAA, Cfg(cfg::Msaa) != 0);
    Check(dlg, IDC_NOVIDEOS, g_extra.disableVideos != 0);
    Check(dlg, IDC_WINDOWED, g_extra.windowed != 0);
    Check(dlg, IDC_SKIPINTRO, g_extra.skipIntro != 0);
    UpdateMsaa(dlg);
}

void Apply(HWND dlg) {
    const LRESULT adapter = Send(dlg, IDC_ADAPTER, CB_GETCURSEL);
    if (adapter >= 0) Cfg(cfg::AdapterIndex) = DWORD(adapter);
    const LRESULT mode = Send(dlg, IDC_RESOLUTION, CB_GETCURSEL);
    if (mode >= 0 && size_t(mode) < g_modes.size()) {
        Cfg(cfg::Width) = Cfg(cfg::Width2) = g_modes[mode].width;
        Cfg(cfg::Height) = Cfg(cfg::Height2) = g_modes[mode].height;
        Cfg(cfg::Format) = g_modes[mode].format;
    }
    g_extra.framerate = DWORD(Send(dlg, IDC_FRAMERATE, CB_GETCURSEL));
    Cfg(cfg::Filtering) = DWORD(Send(dlg, IDC_FILTERING, CB_GETCURSEL));
    Cfg(cfg::VSync) = Checked(dlg, IDC_VSYNC);
    Cfg(cfg::MotionBlur) = Checked(dlg, IDC_MOTIONBLUR);
    Cfg(cfg::LowTextures) = Checked(dlg, IDC_LOWTEXTURES);
    Cfg(cfg::Msaa) = Checked(dlg, IDC_MSAA);
    g_extra.disableVideos = Checked(dlg, IDC_NOVIDEOS);
    g_extra.windowed = Checked(dlg, IDC_WINDOWED);
    g_extra.skipIntro = Checked(dlg, IDC_SKIPINTRO);
}

// The dialog template places the window at the top left: move it to the middle of the desktop.
void CenterOnScreen(HWND dlg) {
    RECT area, window;
    if (!SystemParametersInfoA(SPI_GETWORKAREA, 0, &area, 0) || !GetWindowRect(dlg, &window)) return;
    const int x = area.left + ((area.right - area.left) - (window.right - window.left)) / 2;
    const int y = area.top + ((area.bottom - area.top) - (window.bottom - window.top)) / 2;
    SetWindowPos(dlg, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

INT_PTR CALLBACK Proc(HWND dlg, UINT msg, WPARAM w, LPARAM) {
    switch (msg) {
    case WM_INITDIALOG:
        for (int i = 0; i < AdapterCount(); ++i) {
            char text[260];
            wsprintfA(text, "%d: %.200s", i + 1, AdapterName(i));
            Add(dlg, IDC_ADAPTER, text);
        }
        for (const char* s : {"30 fps", "60 fps", "120 fps"}) Add(dlg, IDC_FRAMERATE, s);
        for (const char* s : {"No filtering", "Bilinear", "Trilinear", "Anisotropic"}) Add(dlg, IDC_FILTERING, s);
        Populate(dlg);
        CenterOnScreen(dlg);
        return TRUE;
    case WM_COMMAND:
        if (HIWORD(w) == CBN_SELCHANGE && LOWORD(w) == IDC_ADAPTER) FillModes(dlg, int(Send(dlg, IDC_ADAPTER, CB_GETCURSEL)));
        if (HIWORD(w) == CBN_SELCHANGE && (LOWORD(w) == IDC_ADAPTER || LOWORD(w) == IDC_RESOLUTION)) UpdateMsaa(dlg);
        if (LOWORD(w) == IDOK) {
            Apply(dlg);
            g_msaaChoice = int(Cfg(cfg::Msaa));
            EndDialog(dlg, 1);
        }
        if (LOWORD(w) == IDCANCEL) EndDialog(dlg, 0);
        if (LOWORD(w) == IDC_RESET && MessageBoxA(dlg, "Reset all settings to defaults?", "Soul Reaver 2",
                                                  MB_YESNO | MB_ICONQUESTION) == IDYES) {
            ResetSettings();
            Populate(dlg);
        }
        return TRUE;
    }
    return FALSE;
}
}

namespace {
// Borrows shell32's manifest (resource 124) to get version 6 common controls.
// Without it the drop-down lists use the tiny height stored in the dialog template.
class VisualStyles {
public:
    VisualStyles() {
        char dir[MAX_PATH];
        const UINT n = GetSystemDirectoryA(dir, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return;
        ACTCTXA ctx = {};
        ctx.cbSize = sizeof(ctx);
        ctx.dwFlags = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
        ctx.lpSource = "shell32.dll";
        ctx.lpAssemblyDirectory = dir;
        ctx.lpResourceName = MAKEINTRESOURCEA(124);
        context_ = CreateActCtxA(&ctx);
        if (context_ != INVALID_HANDLE_VALUE) active_ = ActivateActCtx(context_, &cookie_) != FALSE;
    }
    ~VisualStyles() {
        if (active_) DeactivateActCtx(0, cookie_);
        if (context_ != INVALID_HANDLE_VALUE) ReleaseActCtx(context_);
    }
private:
    HANDLE context_ = INVALID_HANDLE_VALUE;
    ULONG_PTR cookie_ = 0;
    bool active_ = false;
};
}

void SetDialogModule(HINSTANCE module) { g_module = module; }

INT_PTR WINAPI ShowSetupDialog(HINSTANCE, LPCSTR, HWND parent, DLGPROC, LPARAM) {
    VisualStyles styles;
    return DialogBoxParamA(g_module, MAKEINTRESOURCEA(IDD_SETUP), parent, Proc, 0) == 1;
}
