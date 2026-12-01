// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <bsx/hotkeys.h>
#include <string_view>

namespace bsx::lua {
struct KeyChord { uint32_t key = 0, modifiers = 0; };
inline bool parse_hotkey(std::string_view text, KeyChord& out) {
    if (text.empty() || text.size() > 64) return false;
    char buffer[65]{};
    for (size_t i = 0; i < text.size(); ++i) {
        const auto c = text[i];
        if (c <= 0 || static_cast<unsigned char>(c) >= 128) return false;
        buffer[i] = c >= 'A' && c <= 'Z' ? char(c + ('a' - 'A')) : c;
    }
    text = {buffer, text.size()};
    KeyChord chord;
    while (!text.empty()) {
        const auto split = text.find('+');
        auto token = text.substr(0, split);
        while (!token.empty() && (token.front() == ' ' || token.front() == '\t')) token.remove_prefix(1);
        while (!token.empty() && (token.back() == ' ' || token.back() == '\t')) token.remove_suffix(1);
        if (token.empty() || chord.key) return false;
        uint32_t modifier = 0;
        if (token == "ctrl" || token == "control") modifier = BSX_KEY_MOD_CTRL;
        else if (token == "alt") modifier = BSX_KEY_MOD_ALT;
        else if (token == "shift") modifier = BSX_KEY_MOD_SHIFT;
        else if (token == "win") modifier = BSX_KEY_MOD_WIN;
        if (modifier) {
            if (chord.modifiers & modifier) return false;
            chord.modifiers |= modifier;
        } else {
            if (token.size() == 1 && token[0] >= 'a' && token[0] <= 'z') chord.key = uint32_t(token[0] - 'a' + 'A');
            else if (token.size() == 1 && token[0] >= '0' && token[0] <= '9') chord.key = uint32_t(token[0]);
            else if (token.size() >= 2 && token.size() <= 3 && token[0] == 'f' && token[1] != '0') {
                uint32_t n = 0;
                for (size_t i = 1; i < token.size(); ++i) {
                    if (token[i] < '0' || token[i] > '9') return false;
                    n = n * 10 + uint32_t(token[i] - '0');
                }
                if (n < 1 || n > 24) return false;
                chord.key = 0x6f + n;
            } else if (token.size() == 7 && token.substr(0, 6) == "numpad" && token[6] >= '0' && token[6] <= '9') {
                chord.key = 0x60 + uint32_t(token[6] - '0');
            } else {
                struct Name { std::string_view name; uint32_t key; };
                constexpr Name names[] = {{"backspace", 0x08}, {"tab", 0x09}, {"enter", 0x0d}, {"return", 0x0d}, {"ret", 0x0d},
                    {"pause", 0x13}, {"capslock", 0x14}, {"escape", 0x1b}, {"esc", 0x1b}, {"space", 0x20},
                    {"pageup", 0x21}, {"pgup", 0x21}, {"pagedown", 0x22}, {"pgdn", 0x22}, {"end", 0x23}, {"home", 0x24},
                    {"left", 0x25}, {"up", 0x26}, {"right", 0x27}, {"down", 0x28},
                    {"printscreen", 0x2c}, {"insert", 0x2d}, {"ins", 0x2d}, {"delete", 0x2e}, {"del", 0x2e},
                    {"num0", 0x60}, {"num1", 0x61}, {"num2", 0x62}, {"num3", 0x63}, {"num4", 0x64},
                    {"num5", 0x65}, {"num6", 0x66}, {"num7", 0x67}, {"num8", 0x68}, {"num9", 0x69},
                    {"multiply", 0x6a}, {"add", 0x6b}, {"subtract", 0x6d}, {"decimal", 0x6e}, {"divide", 0x6f},
                    {"numlock", 0x90}, {"scrolllock", 0x91},
                    // Mouse buttons (middle + side buttons X1/X2)
                    {"mouse3", 0x04}, {"middle", 0x04}, {"mmb", 0x04}, {"mbutton", 0x04},
                    {"mouse4", 0x05}, {"xbutton1", 0x05}, {"mb4", 0x05},
                    {"mouse5", 0x06}, {"xbutton2", 0x06}, {"mb5", 0x06},
                    // US ANSI OEM punctuation keys
                    {"semicolon", 0xba}, {"equal", 0xbb}, {"equals", 0xbb},
                    {"comma", 0xbc}, {"minus", 0xbd}, {"hyphen", 0xbd},
                    {"period", 0xbe}, {"dot", 0xbe}, {"slash", 0xbf},
                    {"grave", 0xc0}, {"tilde", 0xc0}, {"backtick", 0xc0},
                    {"lbracket", 0xdb}, {"leftbracket", 0xdb}, {"backslash", 0xdc},
                    {"rbracket", 0xdd}, {"rightbracket", 0xdd}, {"apostrophe", 0xde}, {"quote", 0xde},
                    {"oem102", 0xe2},
                    // Controller buttons ([BSX] Gamepad=1): Windows VK_GAMEPAD_* codes, no modifiers.
                    {"pad_a", 0xc3}, {"pad_b", 0xc4}, {"pad_x", 0xc5}, {"pad_y", 0xc6},
                    {"pad_rb", 0xc7}, {"pad_lb", 0xc8}, {"pad_lt", 0xc9}, {"pad_rt", 0xca},
                    {"pad_up", 0xcb}, {"pad_down", 0xcc}, {"pad_left", 0xcd}, {"pad_right", 0xce},
                    {"pad_menu", 0xcf}, {"pad_view", 0xd0}, {"pad_ls", 0xd1}, {"pad_rs", 0xd2},
                    {"pad_lstick_up", 0xd3}, {"pad_lstick_down", 0xd4}, {"pad_lstick_right", 0xd5},
                    {"pad_lstick_left", 0xd6}, {"pad_rstick_up", 0xd7}, {"pad_rstick_down", 0xd8},
                    {"pad_rstick_right", 0xd9}, {"pad_rstick_left", 0xda}};
                for (const auto& name : names) if (token == name.name) { chord.key = name.key; break; }
                if (!chord.key) return false;
            }
        }
        if (split == text.npos) break;
        text.remove_prefix(split + 1);
        if (text.empty()) return false;
    }
    if (!chord.key) return false;
    if (chord.key >= 0xc3 && chord.key <= 0xda && chord.modifiers) return false; // pads have no modifiers
    out = chord; return true;
}
}
