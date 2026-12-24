#include "settings.h"
#include "game.h"
#include <initializer_list>

ExtraSettings g_extra;
int g_msaaChoice = -1;

static void Read(HKEY key, const char* name, DWORD& value) {
    DWORD type = 0, data = 0, size = sizeof(data);
    if (RegQueryValueExA(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&data), &size) == ERROR_SUCCESS)
        value = data;
}
static void Write(HKEY key, const char* name, DWORD value) {
    RegSetValueExA(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

void __stdcall LoadExtraSettings(HKEY key) {
    Read(key, "Windowed", g_extra.windowed);
    Read(key, "Framerate", g_extra.framerate);
    Read(key, "DisableVideos", g_extra.disableVideos);
    Read(key, "SkipIntro", g_extra.skipIntro);
    Read(key, "Borderless", g_extra.borderless);
    if (g_extra.framerate > 2) g_extra.framerate = 1;
}

void __stdcall SaveExtraSettings(HKEY key) {
    Write(key, "Windowed", g_extra.windowed);
    Write(key, "Framerate", g_extra.framerate);
    Write(key, "DisableVideos", g_extra.disableVideos);
    Write(key, "SkipIntro", g_extra.skipIntro);
    Write(key, "Borderless", g_extra.borderless);
}

void ResetSettings() {
    SetFileAttributesA("settings.cfg", FILE_ATTRIBUTE_NORMAL);
    DeleteFileA("settings.cfg");
    for (size_t off : {0x20, 0x3C, 0x4C, 0x50, 0x60, 0x64, 0x70, 0x78, 0x80, 0x84, 0x94, 0x98, 0xA0}) Cfg(off) = 0;
    Cfg(cfg::Width) = 800;
    Cfg(cfg::Height) = 600;
    Cfg(cfg::Format) = 22;   // D3DFMT_X8R8G8B8
    Cfg(cfg::Filtering) = 2;
    Cfg(cfg::VSync) = Cfg(cfg::MotionBlur) = Cfg(cfg::Msaa) = Cfg(0x74) = 1;
    g_extra = ExtraSettings{};
}
