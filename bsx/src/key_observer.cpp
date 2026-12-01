// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "key_observer.hpp"

namespace bsx {
void KeyObserver::reset() noexcept {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock) { lost_ = true; ++generation_; return; }
    pending_.size = 0;
    pending_.reset = true;
    ++generation_;
}
void KeyObserver::observe(uint32_t message, uintptr_t wparam, intptr_t lparam, uint32_t modifiers) noexcept {
    if (message == 0x0008 || message == 0x0082 || (message == 0x001c && !wparam)) { // focus/destroy
        reset(); return;
    }
    uint32_t vk = 0;
    bool down = false;
    uint32_t scan_code = 0, repeat = 0, repeat_count = 0, flags = 0;
    if (message == 0x0100 || message == 0x0104 || message == 0x0101 || message == 0x0105) {
        if (!wparam || wparam > 255) return;
        vk = static_cast<uint32_t>(wparam);
        down = (message == 0x0100 || message == 0x0104);
        const auto bits = static_cast<uintptr_t>(lparam);
        scan_code = static_cast<uint32_t>((bits >> 16) & 255);
        repeat = (down && (bits & (uintptr_t(1) << 30))) ? 1u : 0u;
        repeat_count = static_cast<uint32_t>(bits & 65535);
        flags = (bits & (uintptr_t(1) << 24)) ? BSX_KEY_EXTENDED : 0u;
    } else if (message == 0x0207 || message == 0x0208) { // WM_MBUTTONDOWN / WM_MBUTTONUP
        vk = 0x04u; // VK_MBUTTON
        down = (message == 0x0207);
        repeat_count = 1u;
    } else if (message == 0x020B || message == 0x020C) { // WM_XBUTTONDOWN / WM_XBUTTONUP
        const uint32_t xbtn = static_cast<uint32_t>((wparam >> 16) & 0xFFFFu);
        if (xbtn != 1u && xbtn != 2u) return;
        vk = (xbtn == 1u) ? 0x05u : 0x06u; // VK_XBUTTON1 / VK_XBUTTON2
        down = (message == 0x020B);
        repeat_count = 1u;
    } else {
        return;
    }
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock) { lost_ = true; ++generation_; return; } // a busy FRAME never stalls WndProc
    if (lost_.exchange(false) || pending_.size == capacity) {
        pending_.size = 0; pending_.reset = true; pending_.overflow = true;
        ++generation_;
    }
    pending_.events[pending_.size++] = {sizeof(bsx_key_event), vk, scan_code,
        down ? 1u : 0u, repeat, modifiers & 15u, repeat_count, flags};
}
KeyObserver::Batch KeyObserver::take() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (lost_.exchange(false)) {
        pending_.size = 0; pending_.reset = true; pending_.overflow = true;
    }
    pending_.generation = generation_.load();
    const auto batch = pending_;
    pending_.size = 0; pending_.reset = pending_.overflow = false;
    return batch;
}
}
