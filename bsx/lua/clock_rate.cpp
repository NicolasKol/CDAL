// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "clock_rate.hpp"
#include <cmath>
#include <limits>

namespace bsx::lua::clock {
namespace {
constexpr double two32 = 4294967296.0;
// The virtual value at a real reading: base + delta * factor. delta may be
// negative for a reading taken just before a concurrent rebase.
double line(double virt_base, double delta, double factor) noexcept { return virt_base + delta * factor; }
std::int64_t to_i64(double v) noexcept {
    if (v >= 9.2e18) return (std::numeric_limits<std::int64_t>::max)();
    if (v <= -9.2e18) return (std::numeric_limits<std::int64_t>::min)();
    return static_cast<std::int64_t>(std::floor(v));
}
// 32-bit clocks: the wrapping difference is exact for readings within 2^31 ms
// (about 24 days) of the base; the host rebases far more often than that.
double delta32(std::uint32_t real, std::uint32_t base) noexcept { return static_cast<double>(static_cast<std::int32_t>(real - base)); }
double wrap32(double v) noexcept { v = std::fmod(v, two32); return v < 0 ? v + two32 : v; }
std::uint32_t to_u32(double v) noexcept { return static_cast<std::uint32_t>(static_cast<std::uint64_t>(std::floor(wrap32(v))) & 0xFFFFFFFFu); }
// The later of value and the last 32-bit value handed out, compared by
// wrapping difference.
std::uint32_t keep_rising32(std::atomic<std::uint64_t>& last, std::uint32_t value) noexcept {
    auto seen = last.load(std::memory_order_relaxed);
    for (;;) {
        if (seen >> 32) {
            const auto prev = static_cast<std::uint32_t>(seen);
            if (static_cast<std::int32_t>(value - prev) <= 0) return prev;
        }
        if (last.compare_exchange_weak(seen, (std::uint64_t{1} << 32) | value, std::memory_order_relaxed)) return value;
    }
}
// A 32-bit virtual base raised to the last value handed out, if it is behind.
double floor32(double virt, const std::atomic<std::uint64_t>& last) noexcept {
    const auto seen = last.load(std::memory_order_relaxed);
    if (!(seen >> 32)) return virt;
    const auto prev = static_cast<std::uint32_t>(seen);
    return static_cast<std::int32_t>(prev - to_u32(virt)) > 0 ? static_cast<double>(prev) : virt;
}
template <class T> T keep_rising(std::atomic<T>& last, T value) noexcept {
    T seen = last.load(std::memory_order_relaxed);
    while (value > seen && !last.compare_exchange_weak(seen, value, std::memory_order_relaxed)) {}
    return value > seen ? value : seen;
}
} // namespace

Clock::Snapshot Clock::load() const noexcept {
    for (;;) {
        const auto g = current_.load(std::memory_order_acquire);
        const Slot& s = slots_[g & 3];
        const auto before = s.seq.load(std::memory_order_acquire);
        if (before & 1) continue;  // only after three changes during this read
        Snapshot out;
        out.qpc_real = s.qpc_real.load(std::memory_order_relaxed); out.qpc_virt = s.qpc_virt.load(std::memory_order_relaxed);
        out.ms64_real = s.ms64_real.load(std::memory_order_relaxed); out.ms64_virt = s.ms64_virt.load(std::memory_order_relaxed);
        out.tick_real = s.tick_real.load(std::memory_order_relaxed); out.tick_virt = s.tick_virt.load(std::memory_order_relaxed);
        out.time_real = s.time_real.load(std::memory_order_relaxed); out.time_virt = s.time_virt.load(std::memory_order_relaxed);
        out.factor = s.factor.load(std::memory_order_relaxed);
        out.time_known = s.time_known.load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if (s.seq.load(std::memory_order_relaxed) == before) return out;
    }
}

bool Clock::set(double factor, const Reading& now) noexcept {
    if (!std::isfinite(factor) || factor < min_factor || factor > max_factor) return false;
    const bool was_active = active_.load(std::memory_order_acquire);
    if (!was_active && factor == 1.0) return true;  // nothing to change yet
    Snapshot next;
    if (!was_active) {
        next.qpc_virt = static_cast<double>(now.qpc); next.ms64_virt = static_cast<double>(now.ms64);
        next.tick_virt = now.tick32; next.time_virt = now.time32;
        next.time_known = now.time32_valid;
    } else {
        const auto old = load();
        next.time_known = old.time_known || now.time32_valid;
        next.qpc_virt = line(old.qpc_virt, static_cast<double>(now.qpc - old.qpc_real), old.factor);
        next.ms64_virt = line(old.ms64_virt, static_cast<double>(static_cast<std::int64_t>(now.ms64 - old.ms64_real)), old.factor);
        next.tick_virt = wrap32(line(old.tick_virt, delta32(now.tick32, old.tick_real), old.factor));
        // timeGetTime newly hooked, or never anchored: start it at its reading.
        next.time_virt = now.time32_new || !old.time_known ? now.time32
                                                           : wrap32(line(old.time_virt, delta32(now.time32, old.time_real), old.factor));
    }
    next.tick_virt = floor32(next.tick_virt, last_tick_);
    next.time_virt = floor32(next.time_virt, last_time_);
    // Start the new line at or above every 64-bit value already handed out
    // (unscaled ones before the first change, or ones read on the old line
    // just before this rebase), so those clocks never go backwards or stall.
    const auto qpc_floor = last_qpc_.load(std::memory_order_relaxed);
    if (qpc_floor != INT64_MIN && next.qpc_virt < static_cast<double>(qpc_floor)) next.qpc_virt = static_cast<double>(qpc_floor);
    const auto ms_floor = last_ms64_.load(std::memory_order_relaxed);
    if (next.ms64_virt < static_cast<double>(ms_floor)) next.ms64_virt = static_cast<double>(ms_floor);
    next.qpc_real = now.qpc; next.ms64_real = now.ms64; next.tick_real = now.tick32; next.time_real = now.time32;
    next.factor = factor;
    const auto g = current_.load(std::memory_order_relaxed) + 1;
    Slot& s = slots_[g & 3];
    s.seq.fetch_add(1, std::memory_order_relaxed);  // odd: writing
    std::atomic_thread_fence(std::memory_order_release);
    s.qpc_real.store(next.qpc_real, std::memory_order_relaxed); s.qpc_virt.store(next.qpc_virt, std::memory_order_relaxed);
    s.ms64_real.store(next.ms64_real, std::memory_order_relaxed); s.ms64_virt.store(next.ms64_virt, std::memory_order_relaxed);
    s.tick_real.store(next.tick_real, std::memory_order_relaxed); s.tick_virt.store(next.tick_virt, std::memory_order_relaxed);
    s.time_real.store(next.time_real, std::memory_order_relaxed); s.time_virt.store(next.time_virt, std::memory_order_relaxed);
    s.factor.store(next.factor, std::memory_order_relaxed);
    s.time_known.store(next.time_known, std::memory_order_relaxed);
    s.seq.fetch_add(1, std::memory_order_release);  // even: complete
    current_.store(g, std::memory_order_release);
    active_.store(true, std::memory_order_release);
    return true;
}

double Clock::factor() const noexcept { return active() ? load().factor : 1.0; }

std::int64_t Clock::scale_qpc(std::int64_t real) noexcept {
    const auto s = load();
    return keep_rising(last_qpc_, to_i64(line(s.qpc_virt, static_cast<double>(real - s.qpc_real), s.factor)));
}
std::uint64_t Clock::scale_ms64(std::uint64_t real) noexcept {
    const auto s = load();
    const auto v = to_i64(line(s.ms64_virt, static_cast<double>(static_cast<std::int64_t>(real - s.ms64_real)), s.factor));
    return keep_rising(last_ms64_, v < 0 ? std::uint64_t{0} : static_cast<std::uint64_t>(v));
}
std::uint32_t Clock::scale_tick32(std::uint32_t real) noexcept {
    const auto s = load();
    return keep_rising32(last_tick_, to_u32(line(s.tick_virt, delta32(real, s.tick_real), s.factor)));
}
std::uint32_t Clock::scale_time32(std::uint32_t real) noexcept {
    const auto s = load();
    if (!s.time_known) return keep_rising32(last_time_, real);  // not anchored yet: unscaled
    return keep_rising32(last_time_, to_u32(line(s.time_virt, delta32(real, s.time_real), s.factor)));
}
void Clock::note_qpc(std::int64_t real) noexcept { keep_rising(last_qpc_, real); }
void Clock::note_ms64(std::uint64_t real) noexcept { keep_rising(last_ms64_, real); }
void Clock::note_tick32(std::uint32_t real) noexcept { keep_rising32(last_tick_, real); }
void Clock::note_time32(std::uint32_t real) noexcept { keep_rising32(last_time_, real); }

Clock& process_clock() noexcept { static Clock clock; return clock; }

} // namespace bsx::lua::clock
