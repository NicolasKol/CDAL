// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "gamepad.hpp"
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace bsx {
namespace {
// XInput button bit -> VK_GAMEPAD_* code.
constexpr struct { uint16_t bit; uint32_t vk; } button_map[] = {
    {0x1000, 0xC3}, {0x2000, 0xC4}, {0x4000, 0xC5}, {0x8000, 0xC6},  // A, B, X, Y
    {0x0200, 0xC7}, {0x0100, 0xC8},                                  // right, left shoulder
    {0x0001, 0xCB}, {0x0002, 0xCC}, {0x0004, 0xCD}, {0x0008, 0xCE},  // d-pad up, down, left, right
    {0x0010, 0xCF}, {0x0020, 0xD0},                                  // menu (start), view (back)
    {0x0040, 0xD1}, {0x0080, 0xD2},                                  // left, right thumbstick button
};
constexpr uint32_t bit(uint32_t vk) { return 1u << (vk - GamepadObserver::first_vk); }
}

uint32_t GamepadObserver::mask(const PadState& s) {
    uint32_t m = 0;
    for (const auto& b : button_map) if (s.buttons & b.bit) m |= bit(b.vk);
    if (s.left_trigger > trigger_threshold) m |= bit(0xC9);
    if (s.right_trigger > trigger_threshold) m |= bit(0xCA);
    const auto stick = [&](int16_t x, int16_t y, uint32_t up) {
        if (y >= stick_threshold) m |= bit(up);
        if (y <= -stick_threshold) m |= bit(up + 1);
        if (x >= stick_threshold) m |= bit(up + 2);
        if (x <= -stick_threshold) m |= bit(up + 3);
    };
    stick(s.left_x, s.left_y, 0xD3);   // left stick up, down, right, left
    stick(s.right_x, s.right_y, 0xD7); // right stick up, down, right, left
    return m;
}

size_t GamepadObserver::release(uint32_t pad, Events& out, size_t n) {
    for (uint32_t i = 0; i < buttons && held_[pad]; ++i) if (held_[pad] & (1u << i)) {
        out[n++] = {sizeof(bsx_key_event), first_vk + i, pad, 0, 0, 0, 0, BSX_KEY_GAMEPAD};
        held_[pad] &= ~(1u << i);
    }
    return n;
}

size_t GamepadObserver::poll(bool focused, Events& out) {
    size_t n = 0;
    for (uint32_t pad = 0; pad < pads; ++pad) {
        if (!focused || !source_) { n = release(pad, out, n); continue; }
        if (skip_[pad]) { --skip_[pad]; continue; } // reading a missing controller is slow
        PadState state;
        if (!source_(user_, pad, state)) { n = release(pad, out, n); skip_[pad] = retry_polls; continue; }
        const uint32_t now = mask(state), changed = now ^ held_[pad];
        for (uint32_t i = 0; i < buttons; ++i) if (changed & (1u << i)) {
            const uint32_t down = (now >> i) & 1u;
            out[n++] = {sizeof(bsx_key_event), first_vk + i, pad, down, 0, 0, down, BSX_KEY_GAMEPAD};
        }
        held_[pad] = now;
    }
    return n;
}

#if defined(_WIN32)
namespace {
struct XState { DWORD packet; WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; }; // XINPUT_STATE
using GetState = DWORD(WINAPI*)(DWORD, XState*);
GetState get_state = nullptr;
bool read_xinput(void*, uint32_t index, PadState& out) {
    XState s{};
    if (get_state(index, &s) != ERROR_SUCCESS) return false;
    out = {s.buttons, s.lt, s.rt, s.lx, s.ly, s.rx, s.ry};
    return true;
}
}
PadSource xinput_source(std::string& why) {
    if (get_state) return read_xinput;
    for (const wchar_t* name : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"}) {
        if (HMODULE m = LoadLibraryW(name)) {
            get_state = reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState")));
            if (get_state) return read_xinput;
            FreeLibrary(m);
        }
    }
    why = "no XInput DLL with XInputGetState (xinput1_4, xinput1_3, xinput9_1_0)";
    return nullptr;
}
#else
PadSource xinput_source(std::string& why) { why = "XInput needs Windows"; return nullptr; }
#endif
}
