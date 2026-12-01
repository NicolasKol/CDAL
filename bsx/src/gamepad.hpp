// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <bsx/bsx.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace bsx {
// One controller's state, in XInput's layout but without the Windows headers.
struct PadState {
    uint16_t buttons = 0;      // XINPUT_GAMEPAD_* bits
    uint8_t left_trigger = 0, right_trigger = 0;
    int16_t left_x = 0, left_y = 0, right_x = 0, right_y = 0;
};
// Returns false when no controller is connected at index (0..3). Replaceable by offline tests.
using PadSource = bool (*)(void* user, uint32_t index, PadState& out);

// Polled on the FRAME thread only, after the keyboard batch: turns controller button changes
// into KEY events with Windows VK_GAMEPAD_* codes (0xC3..0xDA) and BSX_KEY_GAMEPAD.
class GamepadObserver {
public:
    static constexpr uint32_t pads = 4;
    static constexpr uint32_t buttons = 24;  // VK_GAMEPAD_A (0xC3) .. RIGHT_THUMBSTICK_LEFT (0xDA)
    static constexpr uint32_t first_vk = 0xC3;
    static constexpr uint32_t retry_polls = 120; // a missing controller is asked again after this many polls
    static constexpr uint8_t trigger_threshold = 30;   // XINPUT_GAMEPAD_TRIGGER_THRESHOLD
    static constexpr int16_t stick_threshold = 16384;  // half deflection counts as a press
    using Events = std::array<bsx_key_event, pads * buttons>;

    void set_source(PadSource source, void* user) { source_ = source; user_ = user; }
    bool has_source() const { return source_ != nullptr; }
    // Appends the changes since the last poll to out and returns how many. When focused is false,
    // every held button is released (up events) and controllers are not read.
    size_t poll(bool focused, Events& out);
    static uint32_t mask(const PadState&); // bit i = VK first_vk + i is pressed
private:
    size_t release(uint32_t pad, Events& out, size_t n);
    PadSource source_ = nullptr;
    void* user_ = nullptr;
    std::array<uint32_t, pads> held_{};
    std::array<uint32_t, pads> skip_{};
};
// The Windows XInput source (xinput1_4.dll, then xinput1_3.dll and xinput9_1_0.dll), loaded on
// first use. Returns nullptr and sets why when none loads, or on other platforms.
PadSource xinput_source(std::string& why);
}
