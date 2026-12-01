// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <atomic>
#include <chrono>

namespace bsx::overlay {
// A deadline, not a join/cancellation of a driver or third-party call. Once
// cancelled, a late discovery result can never make the overlay ready again.
class Startup {
    enum class State { pending, ready, cancelled };
    std::atomic<State> state_{State::pending};
public:
    using Clock = std::chrono::steady_clock;
    const Clock::time_point began = Clock::now();
    std::atomic<const char*> step{"worker not started"};
    bool pending() const { return state_.load() == State::pending; }
    bool ready() const { return state_.load() == State::ready; }
    bool complete() {
        auto expected = State::pending;
        return state_.compare_exchange_strong(expected, State::ready);
    }
    void cancel() { state_ = State::cancelled; }
    bool expire(Clock::time_point now, std::chrono::milliseconds limit) {
        if (now - began < limit) return false;
        auto expected = State::pending;
        return state_.compare_exchange_strong(expected, State::cancelled);
    }
};
}
