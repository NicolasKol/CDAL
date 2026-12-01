// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "policies.hpp"
#include <windows.h>
#include <cmath>

namespace bsx::lua {
bool valid_precipitation(double rain, double snow) noexcept {
    return std::isfinite(rain) && std::isfinite(snow) &&
        rain >= 0 && rain <= 1 && snow >= 0 && snow <= 1;
}
namespace {
// Bounded SEH-protected token reads. No VirtualQuery/cache or Lua callback on
// the game caller. These reads never acquire native lifetime ownership, and we
// never dereference the getter's context or retain these tokens after returning.
bool pointer(std::uintptr_t at, std::uintptr_t offset, std::uintptr_t& out) noexcept {
    if (!at || at > UINTPTR_MAX - offset || at + offset > UINTPTR_MAX - sizeof out) return false;
    __try { out = *reinterpret_cast<const volatile std::uintptr_t*>(at + offset); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return out != 0;
}
bool active_weather(const WeatherContext& locations, void* context) noexcept {
    std::uintptr_t world = 0, manager = 0, weather = 0;
    if (!context || !pointer(locations.world_slot, 0, world) ||
        !pointer(world, locations.manager_offset, manager) ||
        !pointer(manager, locations.weather_offset, weather) ||
        weather != reinterpret_cast<std::uintptr_t>(context)) return false;
    std::uintptr_t world_after = 0, manager_after = 0, weather_after = 0;
    return pointer(locations.world_slot, 0, world_after) && world_after == world &&
        pointer(world, locations.manager_offset, manager_after) && manager_after == manager &&
        pointer(manager, locations.weather_offset, weather_after) && weather_after == weather;
}
}
float precipitation_result(const PolicySlot<Precipitation>& policy, const WeatherContext& locations,
                           void* context, float original, bool snow) noexcept {
    // The original has already run, exactly once. A reset/replacement while it
    // ran is therefore visible here. An in-flight snapshot can finish after a
    // reset; it contains scalars only, with no reference to the old script.
    const auto value = policy.snapshot();
    if (!value || !std::isfinite(original)) return original;
    const float factor = snow ? value->snow : value->rain;
    if (!valid_precipitation(value->rain, value->snow) || factor == 1 ||
        !active_weather(locations, context)) return original;
    const auto adjusted = original * factor;
    return std::isfinite(adjusted) ? adjusted : original;
}
}
