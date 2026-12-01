// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <type_traits>

namespace bsx::lua {
enum class PolicyId { precipitation };
constexpr const char* precipitation_policy_name = "precipitation";

// A fixed-size immutable value, published in one lock-free operation. Only the
// FRAME owner accesses ownership metadata; detours only call snapshot(). No
// shared_ptr load, allocation, lock, retry loop, Lua state or script pointer on
// a hooked thread. UINT64_MAX is reserved for disabled, never a valid value.
template<class T> class PolicySlot {
    static_assert(sizeof(T) == sizeof(std::uint64_t) && std::is_trivially_copyable_v<T>);
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
public:
    std::optional<T> snapshot() const noexcept {
        const auto bits = bits_.load(std::memory_order_acquire);
        if (bits == UINT64_MAX) return std::nullopt;
        T value;
        std::memcpy(&value, &bits, sizeof value);
        return value;
    }
    std::string conflict(const void* owner) const {
        return owner_ && owner_ != owner ? "owned by " + folder_ : std::string{};
    }
    // Values must pass the typed policy's validator before reaching this method.
    void publish(const void* owner, const std::string& folder, T value) {
        folder_ = folder; owner_ = owner;
        std::uint64_t bits;
        std::memcpy(&bits, &value, sizeof bits);
        saved_bits_ = bits;
        suspended_ = false;
        bits_.store(bits, std::memory_order_release);
    }
    void suspend(const void* owner) noexcept {
        if (owner_ != owner || suspended_) return;
        saved_bits_ = bits_.load(std::memory_order_relaxed);
        suspended_ = true;
        bits_.store(UINT64_MAX, std::memory_order_release);
    }
    void resume(const void* owner) noexcept {
        if (owner_ != owner || !suspended_) return;
        suspended_ = false;
        bits_.store(saved_bits_, std::memory_order_release);
    }
    void release(const void* owner) noexcept { if (owner_ == owner) clear(); }
    void clear() noexcept {
        bits_.store(UINT64_MAX, std::memory_order_release);
        owner_ = nullptr; folder_.clear();
        suspended_ = false;
        saved_bits_ = UINT64_MAX;
    }
private:
    std::atomic<std::uint64_t> bits_{UINT64_MAX};
    const void* owner_ = nullptr;
    std::string folder_;
    bool suspended_ = false;
    std::uint64_t saved_bits_ = UINT64_MAX;
};
struct Precipitation { float rain, snow; };
bool valid_precipitation(double rain, double snow) noexcept;
struct Policies {
    PolicySlot<Precipitation> precipitation;
    void suspend(const void* owner) noexcept { precipitation.suspend(owner); }
    void resume(const void* owner) noexcept { precipitation.resume(owner); }
    void release(const void* owner) noexcept { precipitation.release(owner); }
};

// Immutable resolved locations, never a retained world/manager/weather pointer.
// Initialized before installing either native hook and retained with the hooks.
struct WeatherContext {
    std::uintptr_t world_slot = 0, manager_offset = 0, weather_offset = 0;
};
float precipitation_result(const PolicySlot<Precipitation>&, const WeatherContext&,
                           void* context, float original, bool snow) noexcept;
}
