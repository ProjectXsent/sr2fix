#pragma once
// Turns held controller buttons into one-frame "pressed" keys. No Windows or game dependencies.
namespace menupad {

enum Key : unsigned {
    Up = 1u << 0, Down = 1u << 1, Left = 1u << 2, Right = 1u << 3,
    Accept = 1u << 4,   // A
    Back = 1u << 5,     // B
    Start = 1u << 6,
    Directions = Up | Down | Left | Right,
};

constexpr unsigned kRepeatDelayMs = 400, kRepeatRateMs = 130;

struct Repeater {
    unsigned held = 0, nextRepeat = 0;

    // Returns the keys that count as pressed this update.
    unsigned Update(unsigned now_held, unsigned now_ms) {
        unsigned pressed = now_held & ~held;
        const unsigned direction = now_held & Directions;
        if (pressed & Directions) {
            nextRepeat = now_ms + kRepeatDelayMs;
        } else if (direction && int(now_ms - nextRepeat) >= 0) {
            pressed |= direction;   // only directions auto-repeat
            nextRepeat = now_ms + kRepeatRateMs;
        }
        held = now_held;
        return pressed;
    }
};

// Which controller keys act as this DirectInput keyboard scan code.
inline unsigned KeysForScanCode(unsigned scan) {
    switch (scan) {
        case 0xC8: return Up;
        case 0xD0: return Down;
        case 0xCB: return Left;
        case 0xCD: return Right;
        case 0x1C: return Accept;         // Enter
        case 0x39: return Accept;         // Space (skips movies and logos)
        case 0x01: return Back | Start;   // Esc
        default:   return 0;
    }
}

}
