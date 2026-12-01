// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <bsx/bsx.h>
#include <array>
#include <atomic>
#include <mutex>

namespace bsx {
// Scalar-only producer. No allocation, logging, host calls or Lua at the window.
// Numeric WM values keep fake-message tests and the loader portable.
class KeyObserver {
public:
    static constexpr size_t capacity = 256;
    struct Batch {
        std::array<bsx_key_event, capacity> events{};
        size_t size = 0;
        bool reset = false, overflow = false;
        uint64_t generation = 0;
    };
    void observe(uint32_t message, uintptr_t wparam, intptr_t lparam, uint32_t modifiers) noexcept;
    void reset() noexcept;
    Batch take();
    uint64_t generation() const { return generation_.load(); }
private:
    std::mutex mutex_;
    Batch pending_;
    std::atomic<bool> lost_{false};
    std::atomic<uint64_t> generation_{1};
};
}
