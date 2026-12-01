// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <imgui.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>

namespace bsx::overlay {
struct ImGuiKeyMapping {
    ImGuiKey key;
    const char* name;
};

template <class IsPressedFn>
inline bool poll_imgui_hotkey_capture(const ImGuiIO& io, IsPressedFn&& is_pressed,
                                      char* out, size_t cap, bool* cancelled, bool* cleared) {
    if (cancelled) *cancelled = false;
    if (cleared) *cleared = false;
    if (out && cap) out[0] = 0;
    if (is_pressed(ImGuiKey_Escape)) {
        if (cancelled) *cancelled = true;
        return false;
    }
    if (is_pressed(ImGuiKey_Backspace)) {
        if (cleared) *cleared = true;
        return false;
    }
    static constexpr ImGuiKeyMapping kKeys[] = {
        {ImGuiKey_F1, "f1"}, {ImGuiKey_F2, "f2"}, {ImGuiKey_F3, "f3"}, {ImGuiKey_F4, "f4"},
        {ImGuiKey_F5, "f5"}, {ImGuiKey_F6, "f6"}, {ImGuiKey_F7, "f7"}, {ImGuiKey_F8, "f8"},
        {ImGuiKey_F9, "f9"}, {ImGuiKey_F10, "f10"}, {ImGuiKey_F11, "f11"}, {ImGuiKey_F12, "f12"},
        {ImGuiKey_F13, "f13"}, {ImGuiKey_F14, "f14"}, {ImGuiKey_F15, "f15"}, {ImGuiKey_F16, "f16"},
        {ImGuiKey_F17, "f17"}, {ImGuiKey_F18, "f18"}, {ImGuiKey_F19, "f19"}, {ImGuiKey_F20, "f20"},
        {ImGuiKey_F21, "f21"}, {ImGuiKey_F22, "f22"}, {ImGuiKey_F23, "f23"}, {ImGuiKey_F24, "f24"},
        {ImGuiKey_Insert, "insert"}, {ImGuiKey_Delete, "delete"},
        {ImGuiKey_Home, "home"}, {ImGuiKey_End, "end"},
        {ImGuiKey_PageUp, "pageup"}, {ImGuiKey_PageDown, "pagedown"},
        {ImGuiKey_Tab, "tab"}, {ImGuiKey_Enter, "enter"}, {ImGuiKey_Space, "space"},
        {ImGuiKey_LeftArrow, "left"}, {ImGuiKey_RightArrow, "right"},
        {ImGuiKey_UpArrow, "up"}, {ImGuiKey_DownArrow, "down"},
        {ImGuiKey_PrintScreen, "printscreen"}, {ImGuiKey_Pause, "pause"},
        {ImGuiKey_CapsLock, "capslock"}, {ImGuiKey_NumLock, "numlock"}, {ImGuiKey_ScrollLock, "scrolllock"},
        {ImGuiKey_0, "0"}, {ImGuiKey_1, "1"}, {ImGuiKey_2, "2"}, {ImGuiKey_3, "3"}, {ImGuiKey_4, "4"},
        {ImGuiKey_5, "5"}, {ImGuiKey_6, "6"}, {ImGuiKey_7, "7"}, {ImGuiKey_8, "8"}, {ImGuiKey_9, "9"},
        {ImGuiKey_A, "a"}, {ImGuiKey_B, "b"}, {ImGuiKey_C, "c"}, {ImGuiKey_D, "d"}, {ImGuiKey_E, "e"},
        {ImGuiKey_F, "f"}, {ImGuiKey_G, "g"}, {ImGuiKey_H, "h"}, {ImGuiKey_I, "i"}, {ImGuiKey_J, "j"},
        {ImGuiKey_K, "k"}, {ImGuiKey_L, "l"}, {ImGuiKey_M, "m"}, {ImGuiKey_N, "n"}, {ImGuiKey_O, "o"},
        {ImGuiKey_P, "p"}, {ImGuiKey_Q, "q"}, {ImGuiKey_R, "r"}, {ImGuiKey_S, "s"}, {ImGuiKey_T, "t"},
        {ImGuiKey_U, "u"}, {ImGuiKey_V, "v"}, {ImGuiKey_W, "w"}, {ImGuiKey_X, "x"}, {ImGuiKey_Y, "y"},
        {ImGuiKey_Z, "z"},
        {ImGuiKey_Keypad0, "numpad0"}, {ImGuiKey_Keypad1, "numpad1"}, {ImGuiKey_Keypad2, "numpad2"},
        {ImGuiKey_Keypad3, "numpad3"}, {ImGuiKey_Keypad4, "numpad4"}, {ImGuiKey_Keypad5, "numpad5"},
        {ImGuiKey_Keypad6, "numpad6"}, {ImGuiKey_Keypad7, "numpad7"}, {ImGuiKey_Keypad8, "numpad8"},
        {ImGuiKey_Keypad9, "numpad9"},
        {ImGuiKey_KeypadMultiply, "multiply"}, {ImGuiKey_KeypadAdd, "add"},
        {ImGuiKey_KeypadSubtract, "subtract"}, {ImGuiKey_KeypadDecimal, "decimal"},
        {ImGuiKey_KeypadDivide, "divide"},
        {ImGuiKey_GraveAccent, "grave"}, {ImGuiKey_Minus, "minus"}, {ImGuiKey_Equal, "equal"},
        {ImGuiKey_LeftBracket, "lbracket"}, {ImGuiKey_RightBracket, "rbracket"},
        {ImGuiKey_Backslash, "backslash"}, {ImGuiKey_Semicolon, "semicolon"},
        {ImGuiKey_Apostrophe, "apostrophe"}, {ImGuiKey_Comma, "comma"},
        {ImGuiKey_Period, "period"}, {ImGuiKey_Slash, "slash"},
        {ImGuiKey_MouseMiddle, "mouse3"}, {ImGuiKey_MouseX1, "mouse4"}, {ImGuiKey_MouseX2, "mouse5"}
    };
    for (const auto& m : kKeys) {
        if (!is_pressed(m.key)) continue;
        std::string chord;
        if (io.KeyCtrl) chord += "ctrl+";
        if (io.KeyAlt) chord += "alt+";
        if (io.KeyShift) chord += "shift+";
        chord += m.name;
        if (out && cap > 0) {
            const size_t n = chord.size() < cap - 1 ? chord.size() : cap - 1;
            if (n) std::memcpy(out, chord.data(), n);
            out[n] = 0;
        }
        return true;
    }
    static constexpr ImGuiKeyMapping kPadKeys[] = {
        {ImGuiKey_GamepadFaceDown, "pad_a"}, {ImGuiKey_GamepadFaceRight, "pad_b"},
        {ImGuiKey_GamepadFaceLeft, "pad_x"}, {ImGuiKey_GamepadFaceUp, "pad_y"},
        {ImGuiKey_GamepadL1, "pad_lb"}, {ImGuiKey_GamepadR1, "pad_rb"},
        {ImGuiKey_GamepadL2, "pad_lt"}, {ImGuiKey_GamepadR2, "pad_rt"},
        {ImGuiKey_GamepadL3, "pad_ls"}, {ImGuiKey_GamepadR3, "pad_rs"},
        {ImGuiKey_GamepadDpadUp, "pad_up"}, {ImGuiKey_GamepadDpadDown, "pad_down"},
        {ImGuiKey_GamepadDpadLeft, "pad_left"}, {ImGuiKey_GamepadDpadRight, "pad_right"},
        {ImGuiKey_GamepadBack, "pad_view"}, {ImGuiKey_GamepadStart, "pad_menu"}
    };
    for (const auto& m : kPadKeys) {
        if (!is_pressed(m.key)) continue;
        if (out && cap > 0) {
            const size_t len = std::strlen(m.name);
            const size_t n = len < cap - 1 ? len : cap - 1;
            if (n) std::memcpy(out, m.name, n);
            out[n] = 0;
        }
        return true;
    }
    return false;
}

inline ImVec4 toast_level_color(uint32_t level) noexcept {
    switch (level) {
    case 1: return ImVec4(0.42f, 0.92f, 0.56f, 1.0f); // BSX_LUA_TOAST_OK
    case 2: return ImVec4(0.98f, 0.78f, 0.30f, 1.0f); // BSX_LUA_TOAST_WARN
    default: return ImVec4(0.74f, 0.90f, 1.00f, 1.0f); // BSX_LUA_TOAST_INFO
    }
}
} // namespace bsx::overlay
