#pragma once
#include <cstdint>
#include <format>
#include <string>

// 0.7.63 hotkey (user 2026-11-14): one keyboard key, optionally with Ctrl / Shift / Alt, that opens the menu.
// Pure standard C++ (native tests). Codes are DirectInput scan codes, as Skyrim's keyboard ButtonEvent::GetIDCode
// gives them. Left and right modifiers count the same. Escape cancels capture; the console key and the modifiers
// on their own cannot be the hotkey.
namespace NPCB::Hotkey
{
    enum Modifier : int { kCtrl = 1, kShift = 2, kAlt = 4 };

    inline int ModifierOf(std::uint32_t code)
    {
        switch (code) {
        case 0x1D: case 0x9D: return kCtrl;
        case 0x2A: case 0x36: return kShift;
        case 0x38: case 0xB8: return kAlt;
        default: return 0;
        }
    }

    inline bool Valid(std::uint32_t code) { return code > 1 && code < 0x100 && code != 0x29 && ModifierOf(code) == 0; }

    inline std::string KeyName(std::uint32_t code)
    {
        static constexpr const char* row1 = "1234567890";
        static constexpr const char* qwerty = "QWERTYUIOP";
        static constexpr const char* asdf = "ASDFGHJKL";
        static constexpr const char* zxcv = "ZXCVBNM";
        if (code >= 0x02 && code <= 0x0B) { return std::string(1, row1[code - 0x02]); }
        if (code >= 0x10 && code <= 0x19) { return std::string(1, qwerty[code - 0x10]); }
        if (code >= 0x1E && code <= 0x26) { return std::string(1, asdf[code - 0x1E]); }
        if (code >= 0x2C && code <= 0x32) { return std::string(1, zxcv[code - 0x2C]); }
        if (code >= 0x3B && code <= 0x44) { return "F" + std::to_string(code - 0x3B + 1); }
        switch (code) {
        case 0x0C: return "-"; case 0x0D: return "="; case 0x0E: return "Backspace"; case 0x0F: return "Tab";
        case 0x1A: return "["; case 0x1B: return "]"; case 0x1C: return "Enter"; case 0x27: return ";"; case 0x28: return "'";
        case 0x29: return "`"; case 0x2B: return "\\"; case 0x33: return ","; case 0x34: return "."; case 0x35: return "/";
        case 0x37: return "Num *"; case 0x39: return "Space"; case 0x3A: return "Caps Lock"; case 0x45: return "Num Lock";
        case 0x46: return "Scroll Lock"; case 0x47: return "Num 7"; case 0x48: return "Num 8"; case 0x49: return "Num 9";
        case 0x4A: return "Num -"; case 0x4B: return "Num 4"; case 0x4C: return "Num 5"; case 0x4D: return "Num 6";
        case 0x4E: return "Num +"; case 0x4F: return "Num 1"; case 0x50: return "Num 2"; case 0x51: return "Num 3";
        case 0x52: return "Num 0"; case 0x53: return "Num ."; case 0x57: return "F11"; case 0x58: return "F12";
        case 0x9C: return "Num Enter"; case 0xB5: return "Num /"; case 0xB7: return "Print Screen"; case 0xC5: return "Pause";
        case 0xC7: return "Home"; case 0xC8: return "Up"; case 0xC9: return "Page Up"; case 0xCB: return "Left";
        case 0xCD: return "Right"; case 0xCF: return "End"; case 0xD0: return "Down"; case 0xD1: return "Page Down";
        case 0xD2: return "Insert"; case 0xD3: return "Delete";
        default: return std::format("Key {:02X}", code);
        }
    }

    // "Ctrl + Shift + F7"; "" when no hotkey.
    inline std::string Text(std::uint32_t code, int modifiers)
    {
        if (!Valid(code)) { return {}; }
        std::string text;
        if (modifiers & kCtrl) { text += "Ctrl + "; }
        if (modifiers & kShift) { text += "Shift + "; }
        if (modifiers & kAlt) { text += "Alt + "; }
        return text + KeyName(code);
    }

    // 0.7.79 SKSE Menu Framework page: what the next key pressed while it waits for a hotkey does.
    enum class Capture { Ignore, Cancel, Set };
    inline Capture CaptureStep(std::uint32_t code)
    {
        if (ModifierOf(code)) { return Capture::Ignore; } // Ctrl / Shift / Alt are held with the key
        return code == 1 ? Capture::Cancel : Capture::Set; // Esc cancels; SetHotkey refuses the console key
    }
}
