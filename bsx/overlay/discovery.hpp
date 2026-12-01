// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <Windows.h>
#include <atomic>
#include <cstdint>
#include <utility>

namespace bsx::overlay {
// Optional overlay work may fail; the next DXGI call is outside every catch.
// Keep the argument pack intact (including caller-owned output/parameter slots).
template<class Work> void observe_noexcept(Work work) noexcept {
    try { work(); } catch (...) {}
}
template<class Next, class Before, class After, class... Args>
HRESULT forward_dxgi(Next next, Before before, After after, Args&&... args) {
    observe_noexcept(before);
    const auto result = next(std::forward<Args>(args)...);
    observe_noexcept([&] { after(result); });
    return result;
}
// A creation callback copies method/address tokens and retains only the supplied
// queue object, never the returned swap chain. The worker waits for a later FRAME
// observed outside creation, and checks for active calls before each inspection.
// This is a discovery milestone, not proof of the game's private initialization.
class CreationBoundary {
    // One atomic lets FRAME advance only if no creation entered between its
    // check and publication. Low 16 bits count active calls, the rest is epoch.
    static constexpr uint64_t frame_step = 1ull << 16, active_mask = frame_step - 1;
    std::atomic<uint64_t> state_{0};
public:
    class Scope {
        CreationBoundary& boundary_;
    public:
        explicit Scope(CreationBoundary& boundary) : boundary_(boundary) { ++boundary_.state_; }
        ~Scope() { --boundary_.state_; }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;
    };
    void frame() {
        auto state = state_.load();
        while (!(state & active_mask) && !state_.compare_exchange_weak(state, state + frame_step)) {}
    }
    uint64_t stamp() const { return state_.load() >> 16; }
    bool may_inspect(uint64_t captured) const {
        const auto state = state_.load();
        return !(state & active_mask) && (state >> 16) > captured;
    }
};

// Native call/faults stay outside our observation boundary. Observation receives
// a copied pointer, never the caller's output slot, and cannot change the HRESULT.
template<class Object, class Next, class Observe> HRESULT forward_creation(
        CreationBoundary& boundary, Object** output, Next next, Observe observe) {
    CreationBoundary::Scope active(boundary);
    const auto result = next();
    if (SUCCEEDED(result)) {
        try { if (output && *output) observe(*output); }
        catch (...) { /* optional discovery must not change the game's result */ }
    }
    return result;
}
}
