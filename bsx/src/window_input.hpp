// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include "key_observer.hpp"
#include <string>
#include <memory>

namespace bsx {
// Private bridge for the shipped overlay, not a plugin/Lua input-capture API.
// One process-lifetime handler, called only for its exact HWND. It retains the
// overlay's existing UI message handling; passive observation runs first.
using WindowFilter = bool (*)(uintptr_t, uint32_t, uintptr_t, intptr_t, intptr_t*, void*);
struct WindowInputSnapshot {
    uint32_t struct_size = sizeof(WindowInputSnapshot);
    uintptr_t attached = 0, requested = 0, pending = 0, foreground = 0, focus = 0, foreground_focus = 0;
    uintptr_t keyboard_target = 0;
    uint32_t window_thread = 0, foreground_thread = 0, keyboard_flags = 0, registration_count = 0, registration_error = 0;
    uint32_t focused = 0, last_message = 0, last_key = 0, last_modifiers = 0;
    uint64_t messages = 0, keys_before = 0, keys_forwarded = 0, keys_focus_dropped = 0;
    uint64_t raw = 0, raw_keyboard = 0, focus_changes = 0, consumed = 0;
};
struct WindowInputService {
    uint32_t struct_size, version;
    void* context;
    bool (*set_filter)(void*, uintptr_t window, WindowFilter, void* user);
    // Optional appended private diagnostics, enabled by the first snapshot.
    // Older hosts/consumers retain the set_filter prefix and version 1.
    bool (*snapshot)(void*, WindowInputSnapshot*);
};
constexpr const char* window_input_service = "BSX.WindowInput/1";

// Foreground window source, replaceable by offline tests only.
using ForegroundSource = uintptr_t (*)();
uintptr_t foreground_source();
void set_foreground_source_for_tests(ForegroundSource);
class Loader;
class WindowInput {
public:
    WindowInput(Loader&, KeyObserver&);
    // Host must stop producers/destroy the window first (ASI is process-lifetime).
    ~WindowInput();
    void poll(); // FRAME: schedule installation only, never SendMessage or wait
    bool request_window(uintptr_t); // exact renderer witness / offline test
    WindowInputService* service();
    uintptr_t window() const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
