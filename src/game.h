// Addresses and layouts recovered from sr2.exe / Soul Fixer. Valid only for the supported exe.
#pragma once
#include <windows.h>
#include <cstdint>

struct DisplayMode { uint32_t width, height, format, unk0C, bits, unk14; };

inline uint8_t* Config()                 { return reinterpret_cast<uint8_t*>(0x6BC630); }
inline uint32_t& Cfg(size_t off)         { return *reinterpret_cast<uint32_t*>(Config() + off); }
inline int AdapterCount()                { return *reinterpret_cast<int*>(0x5950E0); }
inline const uint8_t* Adapter(int i)     { return reinterpret_cast<const uint8_t*>(0x593608 + i * 0xD8); }
inline const char* AdapterName(int i)    { return reinterpret_cast<const char*>(Adapter(i)); }
inline int ModeCount(int i)              { return *reinterpret_cast<const int*>(Adapter(i) + 0x8C); }
inline const DisplayMode* Modes(int i)   { return *reinterpret_cast<DisplayMode* const*>(Adapter(i) + 0xAC); }

namespace cfg {
constexpr size_t Width = 0x0C, Height = 0x10, Format = 0x18, VSync = 0x24, Msaa = 0x2C, MotionBlur = 0x30,
                 Width2 = 0x34, Height2 = 0x38, AdapterIndex = 0x3C, Filtering = 0x44, LowTextures = 0x4C;
}
