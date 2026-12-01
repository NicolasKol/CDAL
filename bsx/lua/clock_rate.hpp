// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
// Native-tier `cdal.clock_rate(factor)`: the game's own clock reads
// (QueryPerformanceCounter, GetTickCount64, GetTickCount, timeGetTime called
// from the game's executable) run `factor` times as fast. This file is the
// portable arithmetic and publication; cdal_adapter.cpp hooks the Windows
// exports and calls Clock::scale_* from each caller's thread.
//
// A rate change rebases every clock at the moment of the change, so the
// scaled clocks never jump. Readers never block on the writer: snapshots are
// published to a ring of four slots, each with its own sequence counter.
#include <atomic>
#include <cstdint>

namespace bsx::lua::clock {

constexpr double min_factor = 0.1, max_factor = 100.0;

// The real readings at one moment (the writer samples them before set()).
struct Reading {
    std::int64_t qpc = 0;      // QueryPerformanceCounter
    std::uint64_t ms64 = 0;    // GetTickCount64
    std::uint32_t tick32 = 0;  // GetTickCount
    std::uint32_t time32 = 0;  // timeGetTime
    bool time32_new = false;   // timeGetTime was not hooked before: anchor it here
    bool time32_valid = true;  // timeGetTime is hooked and time32 is a real reading
};

class Clock {
public:
    // Single writer (the host serializes calls). Returns false for a factor
    // outside min_factor..max_factor or not finite. The first change from 1
    // turns scaling on; it then stays on (at factor 1 the clocks keep their
    // accumulated offset, so they never jump back).
    bool set(double factor, const Reading& now) noexcept;
    double factor() const noexcept;
    bool active() const noexcept { return active_.load(std::memory_order_acquire); }

    // Scaled values for one real reading. Callers check active() first.
    // No clock goes backwards across threads and rate changes (the 32-bit ones
    // compare within half their wrap, about 24 days). timeGetTime passes
    // through unscaled until a change has anchored it (it may be hooked late).
    std::int64_t scale_qpc(std::int64_t real) noexcept;
    std::uint64_t scale_ms64(std::uint64_t real) noexcept;
    std::uint32_t scale_tick32(std::uint32_t real) noexcept;
    std::uint32_t scale_time32(std::uint32_t real) noexcept;
    // Unscaled readings handed to the game before the first change: the first
    // scaled values start at or above them, so no clock goes back. A reading
    // that races a change can make that clock hold still for at most the race
    // window divided by the factor, then it runs on at the new rate.
    void note_qpc(std::int64_t real) noexcept;
    void note_ms64(std::uint64_t real) noexcept;
    void note_tick32(std::uint32_t real) noexcept;
    void note_time32(std::uint32_t real) noexcept;

private:
    struct Slot {
        std::atomic<std::uint64_t> seq{0};  // odd while being written
        // Virtual bases are doubles so repeated rebases keep fractions of a tick.
        std::atomic<std::int64_t> qpc_real{0};
        std::atomic<std::uint64_t> ms64_real{0};
        std::atomic<std::uint32_t> tick_real{0}, time_real{0};
        std::atomic<double> qpc_virt{0}, ms64_virt{0}, tick_virt{0}, time_virt{0};
        std::atomic<double> factor{1.0};
        std::atomic<bool> time_known{false};
    };
    struct Snapshot {
        std::int64_t qpc_real = 0;
        std::uint64_t ms64_real = 0;
        std::uint32_t tick_real = 0, time_real = 0;
        double qpc_virt = 0, ms64_virt = 0, tick_virt = 0, time_virt = 0;  // tick/time: 0 to 2^32
        double factor = 1.0;
        bool time_known = false;  // timeGetTime anchored: scale it
    };
    Snapshot load() const noexcept;
    Slot slots_[4];
    std::atomic<std::uint64_t> current_{0};
    std::atomic<bool> active_{false};
    std::atomic<std::int64_t> last_qpc_{INT64_MIN};
    std::atomic<std::uint64_t> last_ms64_{0};
    // 32-bit floors: bit 32 set once a value was handed out, low half the value.
    std::atomic<std::uint64_t> last_tick_{0}, last_time_{0};
};

// The process-wide clock used by the Windows hooks.
Clock& process_clock() noexcept;

} // namespace bsx::lua::clock
